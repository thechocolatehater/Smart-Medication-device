// smart_med.ino - Day 3: medicine records in EEPROM, UID lookup and the
// dose scheduler, still driven by fake inputs typed into the Serial Monitor.
// Speech, buzzer and log are printed as [SAY], [BUZZ] and [LOG] lines.
// Serial Monitor: 9600 baud, "Newline".

#include "pins.h"
#include "records.h"
#include "scheduler.h"
#include "selftest.h"
#include "buttons.h"
#include "addparse.h"
#include "buzzer.h"
#include "rfid.h"
#include "rtc.h"

// ---------------- States ----------------
enum State : uint8_t { IDLE, SCAN_RESULT, REMINDING, CAREGIVER };
const char* const STATE_NAMES[] = { "IDLE", "SCAN_RESULT", "REMINDING", "CAREGIVER" };

State state = IDLE;
unsigned long stateStartMs = 0;   // when we entered the current state

// ---------------- Timings (all millis based, no delay()) ----------------
const unsigned long SCAN_SHOW_MS     = 3000UL;    // stay in SCAN_RESULT for 3 s
const unsigned long DUP_GUARD_MS     = 2000UL;    // same tag within 2 s is ignored
const unsigned long REMIND_REPEAT_MS = 300000UL;  // repeat a reminder every 5 min (use 20000UL while testing)
const uint8_t       REMIND_MAX       = 3;         // after 3 announcements with no Ack -> missed
const unsigned long CARE_TIMEOUT_MS  = 60000UL;   // leave caregiver mode after 60 s of no commands

// ---------------- Scan memory ----------------
uint8_t lastUid[MAX_UID];
uint8_t lastUidLen = 0;
unsigned long lastScanMs = 0;
int8_t lastResultIdx = -2;        // -1 = unknown tag, -2 = nothing scanned yet
MedRecord lastRec;                // copy of the record that was scanned

// ---------------- Fake clock and calendar (the DS3231 replaces these on Day 8) ----------------
bool timeSet = false;
bool dateSet = false;
uint16_t clockMin = 0;            // minutes after midnight
uint8_t dateY = 0, dateM = 0, dateD = 0;   // dateY = year - 2000
unsigned long lastMinuteMs = 0;
uint16_t lastCheckedMin = 0xFFFF;
bool rtcActive = false;           // true when the time comes from the real DS3231
unsigned long lastRtcPollMs = 0;

// ---------------- Reminder ----------------
DueDose cur;                      // the dose being announced
uint8_t remindCount = 0;          // announcements so far
unsigned long lastRemindMs = 0;

// ---------------- Serial line buffer ----------------
char lineBuf[64];               // longest command: add 3 08:00 12:00 16:00 20:00 until 2026-12-31 (47 characters)
uint8_t lineLen = 0;
bool lineTooLong = false;

// =====================================================================
// Small helpers
// =====================================================================
bool clockReady() { return timeSet && dateSet; }      // reminders need both
uint16_t today() { return dateKey(dateY, dateM, dateD); }

// Names spoken/printed for containers 1-5 (demo labels). Stored in flash.
// The saved records are not touched: only the [SAY] and [LOG] text changes.
const char MED_NAME_1[] PROGMEM = "Paracetamol";
const char MED_NAME_2[] PROGMEM = "Aspirin";
const char MED_NAME_3[] PROGMEM = "Vitamin C";
const char MED_NAME_4[] PROGMEM = "Calcium";
const char MED_NAME_5[] PROGMEM = "Antacid";
const char* const MED_NAMES[] PROGMEM = { MED_NAME_1, MED_NAME_2, MED_NAME_3, MED_NAME_4, MED_NAME_5 };

void printContainerName(uint8_t slot) {           // slot = container number 1-10
  if (slot >= 1 && slot <= 5) {
    Serial.print((const __FlashStringHelper*)pgm_read_word(&MED_NAMES[slot - 1]));
  } else {
    Serial.print(F("Container "));
    Serial.print(slot);
  }
}

// ---------------- Registering a tag (caregiver mode only) ----------------
enum RegStage : uint8_t { REG_NONE, REG_WAIT_TAG, REG_WAIT_ACK };
RegStage regStage = REG_NONE;
AddSpec regSpec;
uint8_t regUid[MAX_UID];
uint8_t regLen = 0;

void changeState(State next) {
  Serial.print(F("[STATE] "));
  Serial.print(STATE_NAMES[state]);
  Serial.print(F(" -> "));
  Serial.println(STATE_NAMES[next]);
  state = next;
  stateStartMs = millis();
  if (next != CAREGIVER) regStage = REG_NONE;   // leaving caregiver mode drops an unfinished add
  if (next == IDLE) {             // LEDs off whenever we are back to waiting
    digitalWrite(PIN_LED_GREEN, LOW);
    digitalWrite(PIN_LED_RED, LOW);
  }
}

void logWrite(const DueDose& d, bool acked) {   // EEPROM log comes later; print for now
  MedRecord r;
  Serial.print(F("[LOG] "));
  printContainerName(d.rec + 1);
  if (recordRead(d.rec, r) == REC_OK) {
    Serial.print(F(", "));
    printTime(r.doseMin[d.dose]);
    Serial.print(F(" dose"));
  }
  Serial.print(acked ? F(": acknowledged (button pressed)") : F(": MISSED"));
  if (clockReady()) { Serial.print(F(" at ")); printTime(clockMin); }
  Serial.println();
}

// =====================================================================
// Scanning
// =====================================================================
void sayScanResult() {
  if (lastResultIdx >= 0) {
    bool expired = dateSet && recordExpired(lastRec, today());
    digitalWrite(expired ? PIN_LED_RED : PIN_LED_GREEN, HIGH);
    Serial.print(F("[SAY] (track "));
    Serial.print(lastRec.track);
    Serial.print(F(") "));
    printContainerName(lastRec.slot);
    Serial.println(F(". Please check the label."));
    if (expired) Serial.println(F("[SAY] Schedule expired. Ask a caregiver."));
  } else {
    digitalWrite(PIN_LED_RED, HIGH);
    Serial.println(F("[BUZZ] unknown-tag tone"));
    buzzerPattern(2, 150, 150);     // two short beeps
    Serial.println(F("[SAY] Unregistered container."));
  }
}

// Caregiver has typed 'add ...' and now scanned the tag: play the name back, then wait for Acknowledge.
void registerTag(const uint8_t* uid, uint8_t len) {
  stateStartMs = millis();                         // keeps caregiver mode alive
  int8_t idx = recordFind(uid, len, 0);
  if (idx >= 0 && idx != (int8_t)(regSpec.slot - 1)) {
    Serial.print(F("[SAY] Already registered as container "));
    Serial.print(idx + 1);
    Serial.println(F(". Scan a different tag."));
    buzzerPattern(2, 150, 150);
    return;
  }
  memcpy(regUid, uid, len);
  regLen = len;
  regStage = REG_WAIT_ACK;
  Serial.print(F("[INFO] Tag "));
  printUid(uid, len);
  Serial.println();
  Serial.print(F("[SAY] (track "));
  Serial.print(regSpec.slot);
  Serial.print(F(") "));
  printContainerName(regSpec.slot);
  Serial.println(F(". Please check the label."));
  Serial.println(F("[INFO] Press Acknowledge (or type ack) to save, or type cancel"));
}

void finishRegistration() {
  MedRecord r;
  memset(&r, 0, sizeof(r));
  r.uidLen = regLen;
  memcpy(r.uid, regUid, regLen);
  r.track = regSpec.slot;
  r.doseCount = regSpec.doseCount;
  memcpy(r.doseMin, regSpec.doseMin, regSpec.doseCount * sizeof(uint16_t));
  r.validY = regSpec.validY;
  r.validM = regSpec.validM;
  r.validD = regSpec.validD;
  if (recordSave(regSpec.slot - 1, r)) {
    Serial.println(F("[SAY] Saved."));
    afterRecordsChanged();
  } else {
    Serial.println(F("[ERR] Not saved: that tag is already used, or the record is not valid"));
  }
  regStage = REG_NONE;
}

void onTag(const uint8_t* uid, uint8_t len) {
  if (state == CAREGIVER && regStage == REG_WAIT_TAG) { registerTag(uid, len); return; }
  if (state == REMINDING || state == CAREGIVER) {
    Serial.println(F("[INFO] Tag ignored in this state"));
    return;
  }
  unsigned long now = millis();
  bool sameTag = (len == lastUidLen) && memcmp(uid, lastUid, len) == 0;
  if (sameTag && now - lastScanMs < DUP_GUARD_MS) {
    lastScanMs = now;             // tag still held: keep ignoring it
    Serial.println(F("[INFO] Same tag within 2 s: ignored"));
    return;
  }
  memcpy(lastUid, uid, len);
  lastUidLen = len;
  lastScanMs = now;

  lastResultIdx = recordFind(uid, len, &lastRec);   // looks through the EEPROM records
  sayScanResult();
  changeState(SCAN_RESULT);
}

// =====================================================================
// Clock and reminders
// =====================================================================
void announceReminder() {
  MedRecord r;
  Serial.println(F("[BUZZ] reminder beep"));
  buzzerPattern(3, 300, 200);       // three longer beeps
  Serial.print(F("[SAY] Reminder: please check your medicine schedule. "));
  printContainerName(cur.rec + 1);
  if (recordRead(cur.rec, r) == REC_OK) {
    Serial.print(F(", "));
    printTime(r.doseMin[cur.dose]);
    Serial.print(F(" dose"));
  }
  Serial.print(F(".  (announcement "));
  Serial.print(remindCount);
  Serial.print(F(" of "));
  Serial.print(REMIND_MAX);
  Serial.println(F(")"));
}

void startReminder(const DueDose& d) {
  cur = d;
  remindCount = 1;
  lastRemindMs = millis();
  changeState(REMINDING);
  announceReminder();
}

// Once a minute: ask the scheduler what is due and put it in the waiting queue.
void checkDoses() {
  if (!clockReady()) return;                 // "time not set": no reminders at all
  if (clockMin == lastCheckedMin) return;    // each minute is checked once
  lastCheckedMin = clockMin;
  DueDose due[QUEUE_SIZE];
  uint8_t n = schedCollectDue(today(), clockMin, due, QUEUE_SIZE - queueCount());
  for (uint8_t k = 0; k < n; k++) {
    queuePush(due[k]);
    Serial.print(F("[INFO] Due: container "));
    Serial.print(due[k].rec + 1);
    Serial.print(F("  ("));
    Serial.print(queueCount());
    Serial.println(F(" waiting)"));
  }
}

// Copy the DS3231 time into the sketch's clock. This only READS the chip.
void syncFromRtc(bool first) {
  uint8_t y, m, d, hh, mi, ss;
  if (!rtcRead(y, m, d, hh, mi, ss)) return;       // keep the last good values
  bool newDay = (y != dateY || m != dateM || d != dateD);
  dateY = y; dateM = m; dateD = d;
  dateSet = true;
  clockMin = hh * 60 + mi;
  timeSet = true;
  if (first) {
    schedClockSet(clockMin);                       // earlier doses today don't fire
    lastCheckedMin = 0xFFFF;
  } else if (newDay) {
    schedNewDay();
    Serial.print(F("[INFO] New day: "));
    printDate(dateY, dateM, dateD);
    Serial.println();
  }
}

void clockUpdate() {
  if (rtcActive) {                                 // real clock: read it once a second
    if (millis() - lastRtcPollMs >= 1000UL) {
      lastRtcPollMs = millis();
      syncFromRtc(false);
    }
    return;
  }
  if (!timeSet) return;
  if (millis() - lastMinuteMs >= 60000UL) {
    lastMinuteMs += 60000UL;
    clockMin++;
    if (clockMin >= 1440) {                  // midnight
      clockMin = 0;
      schedNewDay();
      if (dateSet) {
        nextDay(dateY, dateM, dateD);
        Serial.print(F("[INFO] New day: "));
        printDate(dateY, dateM, dateD);
        Serial.println();
      }
    }
  }
}

void sayTimeAndNext() {
  if (!clockReady()) {
    Serial.println(F("[SAY] Time not set. Ask a caregiver."));
    return;
  }
  Serial.print(F("[SAY] The time is "));
  printTime(clockMin);
  Serial.println('.');

  int8_t bestRec = -1;
  uint16_t bestMin = 0, bestDiff = 0;
  MedRecord r;
  for (uint8_t i = 0; i < MAX_RECORDS; i++) {
    if (recordRead(i, r) != REC_OK || recordExpired(r, today())) continue;
    for (uint8_t d = 0; d < r.doseCount; d++) {
      uint16_t diff = (r.doseMin[d] + 1440 - clockMin) % 1440;
      if (diff == 0) diff = 1440;            // due now counts as tomorrow's
      if (bestRec < 0 || diff < bestDiff) { bestRec = i; bestMin = r.doseMin[d]; bestDiff = diff; }
    }
  }
  if (bestRec >= 0) {
    Serial.print(F("[SAY] Next: "));
    printContainerName(bestRec + 1);
    Serial.print(F(" at "));
    printTime(bestMin);
    Serial.println('.');
  } else {
    Serial.println(F("[SAY] No medicine is scheduled."));
  }
}

// =====================================================================
// Serial commands (fake tag, fake date and time, fake buttons)
// =====================================================================
int8_t hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// "04 a1 b2 c3" or "04a1b2c3" or "04:A1:..." -> bytes; returns 4 or 7, else 0
uint8_t parseUid(const char* s, uint8_t* out) {
  uint8_t n = 0;
  while (*s) {
    if (*s == ' ' || *s == ':') { s++; continue; }
    int8_t hi = hexVal(s[0]);
    if (hi < 0) return 0;
    int8_t lo = hexVal(s[1]);
    if (lo < 0) return 0;
    if (n >= MAX_UID) return 0;
    out[n++] = (hi << 4) | lo;
    s += 2;
  }
  return (n == 4 || n == 7) ? n : 0;
}

void printHelp() {
  Serial.println(F("Commands:"));
  Serial.println(F("  tag 04a1b2c3       fake scan (4 or 7 bytes in hex)"));
  Serial.println(F("  date 2026-11-27    set the fake date"));
  Serial.println(F("  setclock 2026-12-06 10:05   caregiver: set the real clock (DS3231)"));
  Serial.println(F("  time 19:05         set the fake clock (24-hour)"));
  Serial.println(F("  ack / repeat / next   fake buttons D6 / D5 / D7"));
  Serial.println(F("  care / exit        enter / leave caregiver mode (D8 hold)"));
  Serial.println(F("  add 3 08:00 20:00 until 2026-12-31   caregiver: register container 3, then scan its tag"));
  Serial.println(F("  del 3 / cancel     caregiver: clear container 3 / abandon an add"));
  Serial.println(F("  btn / btn reset    show / clear real button press counts"));
  Serial.println(F("  buzz               test the buzzer (2 beeps)"));
  Serial.println(F("  list / state / help"));
  Serial.println(F("Caregiver mode only: seed (3 demo records), wipe, corrupt N, test"));
  Serial.println(F("Demo tags: 04a1b2c3 (container 1)  04112233445566 (container 2)  deadbeef (container 3, expired)"));
}

// After the records change, start the day's bookkeeping again.
void afterRecordsChanged() {
  queueClear();
  if (timeSet) schedClockSet(clockMin);
  lastCheckedMin = 0xFFFF;
  lastResultIdx = -2;
}

void handleCommand(char* cmd) {
  for (char* p = cmd; *p; p++) *p = tolower(*p);   // accept capitals too
  if (state == CAREGIVER) stateStartMs = millis();  // any command keeps caregiver mode alive

  if (strncmp(cmd, "tag ", 4) == 0) {
    uint8_t uid[MAX_UID];
    uint8_t len = parseUid(cmd + 4, uid);
    if (len == 0) { Serial.println(F("[ERR] UID must be 4 or 7 hex bytes")); return; }
    onTag(uid, len);

  } else if (strncmp(cmd, "setclock ", 9) == 0) {
    if (state != CAREGIVER) { Serial.println(F("[ERR] Caregiver mode only: type care first")); return; }
    if (!rtcPresent()) { Serial.println(F("[ERR] No DS3231 found: use date and time instead")); return; }
    const char* a = cmd + 9;
    int y = atoi(a);
    const char* d1 = strchr(a, '-');
    const char* d2 = d1 ? strchr(d1 + 1, '-') : 0;
    int mo = d1 ? atoi(d1 + 1) : 0;
    int dd = d2 ? atoi(d2 + 1) : 0;
    const char* sp = strchr(a, ' ');
    const char* colon = sp ? strchr(sp, ':') : 0;
    int h = sp ? atoi(sp + 1) : -1;
    int mi = colon ? atoi(colon + 1) : -1;
    if (y < 2000 || y > 2099 || !dateValid(y - 2000, mo, dd) || h < 0 || h > 23 || mi < 0 || mi > 59) {
      Serial.println(F("[ERR] Use setclock YYYY-MM-DD HH:MM, e.g. setclock 2026-12-06 10:05"));
      return;
    }
    if (!rtcWrite(y - 2000, mo, dd, h, mi)) {
      Serial.println(F("[ERR] The clock did not accept the time. Check the cell and the wiring"));
      return;
    }
    rtcActive = true;
    queueClear();
    syncFromRtc(true);
    Serial.print(F("[INFO] Clock set to "));
    printDate(dateY, dateM, dateD);
    Serial.print(' ');
    printTime(clockMin);
    Serial.println();

  } else if (strncmp(cmd, "time ", 5) == 0) {
    if (rtcActive) { Serial.println(F("[ERR] Real clock in use: use setclock in caregiver mode")); return; }
    int h = atoi(cmd + 5);
    const char* colon = strchr(cmd + 5, ':');
    int m = colon ? atoi(colon + 1) : -1;
    if (h < 0 || h > 23 || m < 0 || m > 59) { Serial.println(F("[ERR] Use time HH:MM, e.g. time 19:05")); return; }
    clockMin = h * 60 + m;
    timeSet = true;
    lastMinuteMs = millis();
    schedClockSet(clockMin);                         // earlier doses today don't fire
    lastCheckedMin = 0xFFFF;                         // check this minute again
    Serial.print(F("[INFO] Clock set to "));
    printTime(clockMin);
    Serial.println();
    if (!dateSet) Serial.println(F("[INFO] Set the date too: date YYYY-MM-DD"));

  } else if (strncmp(cmd, "date ", 5) == 0) {
    if (rtcActive) { Serial.println(F("[ERR] Real clock in use: use setclock in caregiver mode")); return; }
    int y = atoi(cmd + 5);
    const char* d1 = strchr(cmd + 5, '-');
    const char* d2 = d1 ? strchr(d1 + 1, '-') : 0;
    int m = d1 ? atoi(d1 + 1) : 0;
    int d = d2 ? atoi(d2 + 1) : 0;
    if (y < 2000 || y > 2099 || !dateValid(y - 2000, m, d)) {
      Serial.println(F("[ERR] Use date YYYY-MM-DD, e.g. date 2026-11-27"));
      return;
    }
    dateY = y - 2000; dateM = m; dateD = d;
    dateSet = true;
    if (timeSet) schedClockSet(clockMin);
    lastCheckedMin = 0xFFFF;
    Serial.print(F("[INFO] Date set to "));
    printDate(dateY, dateM, dateD);
    Serial.println();
    if (!timeSet) Serial.println(F("[INFO] Set the time too: time HH:MM"));

  } else if (strcmp(cmd, "ack") == 0) {
    if (state == REMINDING) {
      logWrite(cur, true);
      Serial.println(F("[SAY] Reminder acknowledged."));
      changeState(IDLE);
    } else if (state == CAREGIVER && regStage == REG_WAIT_ACK) {
      finishRegistration();
    } else {
      Serial.println(F("[INFO] Nothing to acknowledge"));
    }

  } else if (strcmp(cmd, "repeat") == 0) {
    if (state == REMINDING) {
      announceReminder();                            // a repeat does not count towards missed
    } else if (state == SCAN_RESULT || (state == IDLE && lastResultIdx != -2)) {
      sayScanResult();
      changeState(SCAN_RESULT);
    } else {
      Serial.println(F("[INFO] Nothing to repeat"));
    }

  } else if (strcmp(cmd, "next") == 0) {
    sayTimeAndNext();

  } else if (strcmp(cmd, "care") == 0) {
    if (state == IDLE) {
      Serial.println(F("[SAY] Caregiver mode."));
      changeState(CAREGIVER);
    } else {
      Serial.println(F("[INFO] Caregiver mode only from IDLE"));
    }

  } else if (strcmp(cmd, "exit") == 0) {
    if (state == CAREGIVER) changeState(IDLE);

  } else if (strncmp(cmd, "add ", 4) == 0) {
    if (state != CAREGIVER) { Serial.println(F("[ERR] Caregiver mode only: type care first")); return; }
    const __FlashStringHelper* e = parseAddCommand(cmd + 4, regSpec);
    if (e) { Serial.print(F("[ERR] ")); Serial.println(e); return; }
    MedRecord old;
    if (recordRead(regSpec.slot - 1, old) == REC_OK) {
      Serial.println(F("[INFO] That container already has a record; saving will replace it"));
    }
    regStage = REG_WAIT_TAG;
    Serial.print(F("[SAY] Scan the tag for container "));
    Serial.print(regSpec.slot);
    Serial.println(F(" now."));

  } else if (strncmp(cmd, "del ", 4) == 0) {
    if (state != CAREGIVER) { Serial.println(F("[ERR] Caregiver mode only: type care first")); return; }
    int n = atoi(cmd + 4);
    if (n < 1 || n > MAX_RECORDS) { Serial.println(F("[ERR] Use del 1 to del 10")); return; }
    recordErase(n - 1);
    afterRecordsChanged();
    Serial.print(F("[INFO] Container "));
    Serial.print(n);
    Serial.println(F(" cleared"));

  } else if (strcmp(cmd, "cancel") == 0) {
    regStage = REG_NONE;
    Serial.println(F("[INFO] Cancelled"));

  } else if (strcmp(cmd, "list") == 0) {
    recordsList();

  } else if (strcmp(cmd, "seed") == 0 || strcmp(cmd, "wipe") == 0 ||
             strncmp(cmd, "corrupt ", 8) == 0 || strcmp(cmd, "test") == 0) {
    if (state != CAREGIVER) { Serial.println(F("[ERR] Caregiver mode only: type care first")); return; }
    if (cmd[0] == 's') {
      recordsFormat();
      recordsSeedDemo();
      Serial.println(F("[INFO] 3 demo records loaded"));
    } else if (cmd[0] == 'w') {
      recordsFormat();
      Serial.println(F("[INFO] All records erased"));
    } else if (cmd[0] == 'c') {
      int n = atoi(cmd + 8);
      if (n < 1 || n > MAX_RECORDS) { Serial.println(F("[ERR] Use corrupt 1 to corrupt 10")); return; }
      recordCorrupt(n - 1);
      Serial.print(F("[INFO] Container "));
      Serial.print(n);
      Serial.println(F(" damaged on purpose. Type seed to repair."));
    } else {
      runSelfTest();
    }
    afterRecordsChanged();

  } else if (strcmp(cmd, "btn") == 0 || strcmp(cmd, "btn reset") == 0) {
    if (cmd[3] != '\0') {
      buttonsResetCounts();
      Serial.println(F("[INFO] Button counts cleared"));
    } else {
      Serial.print(F("[INFO] Presses  D5: ")); Serial.print(buttonPressCount(BTN_REPEAT));
      Serial.print(F("  D6: ")); Serial.print(buttonPressCount(BTN_ACK));
      Serial.print(F("  D7: ")); Serial.print(buttonPressCount(BTN_NEXT));
      Serial.print(F("  D8: ")); Serial.println(buttonPressCount(BTN_CAREGIVER));
    }

  } else if (strcmp(cmd, "buzz") == 0) {
    Serial.println(F("[INFO] Test beeps: 2 short beeps"));
    buzzerPattern(2, 150, 150);

  } else if (strcmp(cmd, "state") == 0) {
    Serial.print(F("[INFO] State: "));
    Serial.print(STATE_NAMES[state]);
    Serial.print(F("   Date: "));
    if (dateSet) printDate(dateY, dateM, dateD); else Serial.print(F("not set"));
    Serial.print(F("   Time: "));
    if (timeSet) printTime(clockMin); else Serial.print(F("not set"));
    Serial.print(F("   Waiting: "));
    Serial.println(queueCount());

  } else if (strcmp(cmd, "help") == 0) {
    printHelp();

  } else {
    Serial.println(F("[ERR] Unknown command. Type help"));
  }
}

// Real buttons -> the same commands you can type, so there is one code path.
void buttonsService() {
  ButtonId id;
  ButtonEvent ev;
  if (!buttonsPoll(id, ev)) return;
  char cmd[8];
  if (ev == BTN_EVT_HOLD) {                 // D8 held 5 s: toggle caregiver mode
    if (state == CAREGIVER) strcpy(cmd, "exit");
    else strcpy(cmd, "care");
    Serial.println(F("[BTN] D8 held 5 s"));
  } else if (id == BTN_REPEAT) {
    strcpy(cmd, "repeat");
    Serial.println(F("[BTN] D5 Repeat"));
  } else if (id == BTN_ACK) {
    strcpy(cmd, "ack");
    Serial.println(F("[BTN] D6 Acknowledge"));
  } else {
    strcpy(cmd, "next");
    Serial.println(F("[BTN] D7 Next"));
  }
  handleCommand(cmd);
}

// A newly read tag goes through the same onTag() as the typed 'tag' command.
void rfidService() {
  uint8_t uid[MAX_UID];
  uint8_t len;
  if (!rfidPoll(uid, len)) return;
  Serial.print(F("[RFID] "));
  printUid(uid, len);
  Serial.println();
  onTag(uid, len);
}

void serialPoll() {               // reads characters without blocking
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      if (lineTooLong) {
        Serial.println(F("[ERR] Line too long (63 characters at most), nothing was run"));
      } else if (lineLen > 0) {
        handleCommand(lineBuf);
      }
      lineLen = 0;
      lineTooLong = false;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    } else {
      lineTooLong = true;           // never run a half-received command
    }
  }
}

// =====================================================================
// setup() and loop()
// =====================================================================
void setup() {
  Serial.begin(9600);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  buttonsBegin();                 // sets the 4 button pins to INPUT_PULLUP
  buzzerBegin();                  // silent level first, then OUTPUT (R9)
  // Buzzer pin left alone until we know if the module beeps on HIGH or LOW (R9).

  stateStartMs = millis();
  Serial.println(F("Smart Medication Device - v0.8 (+ medicine names)"));
  recordsBegin();
  rfidBegin();
  rtcBegin();                     // only READS the clock, never sets it
  if (rtcPresent() && !rtcLostPower()) {
    rtcActive = true;
    syncFromRtc(true);
    Serial.print(F("[INFO] Clock from DS3231: "));
    printDate(dateY, dateM, dateD);
    Serial.print(' ');
    printTime(clockMin);
    Serial.println();
  }
  printHelp();
  if (!timeSet) Serial.println(F("[SAY] Time not set. Ask a caregiver."));
}

void loop() {
  serialPoll();
  buttonsService();
  rfidService();
  buzzerService();
  clockUpdate();
  checkDoses();

  switch (state) {
    case IDLE:
    case SCAN_RESULT: {
      DueDose d;
      if (queuePop(d)) { startReminder(d); break; }   // a waiting dose comes first
      if (state == SCAN_RESULT && millis() - stateStartMs >= SCAN_SHOW_MS) changeState(IDLE);
      break;
    }

    case REMINDING:
      if (millis() - lastRemindMs >= REMIND_REPEAT_MS) {
        if (remindCount >= REMIND_MAX) {
          logWrite(cur, false);
          changeState(IDLE);
        } else {
          remindCount++;
          lastRemindMs = millis();
          announceReminder();
        }
      }
      break;

    case CAREGIVER:
      if (millis() - stateStartMs >= CARE_TIMEOUT_MS) {
        Serial.println(F("[INFO] Caregiver mode timed out"));
        changeState(IDLE);
      }
      break;
  }
}
