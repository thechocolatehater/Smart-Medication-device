// rfid.cpp - reads the UID of a tag held on the RC522 and hands it to the sketch.
#include "rfid.h"
#include "pins.h"
#include "records.h"      // MAX_UID

#ifdef USE_REAL_RFID

#include <SPI.h>
#include <MFRC522.h>

static MFRC522 reader(PIN_RFID_SS, PIN_RFID_RST);
static const unsigned long POLL_MS = 100;       // look for a tag 10 times a second
static unsigned long lastPollMs = 0;

void rfidBegin() {
  SPI.begin();
  reader.PCD_Init();
  byte v = reader.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.print(F("[RFID] RC522 firmware version 0x"));
  Serial.println(v, HEX);
  // 0x91 / 0x92 are normal. 0x12 or 0x88 are clone chips and usually work (R14).
  if (v == 0x00 || v == 0xFF) {
    Serial.println(F("[WARN] RC522 not answering: check wiring and the 3.3 V supply (R7)"));
  }
}

bool rfidPoll(uint8_t* uid, uint8_t& len) {
  unsigned long now = millis();
  if (now - lastPollMs < POLL_MS) return false;
  lastPollMs = now;

  if (!reader.PICC_IsNewCardPresent()) return false;
  if (!reader.PICC_ReadCardSerial()) return false;

  uint8_t n = reader.uid.size;
  if ((n == 4 || n == 7) && n <= MAX_UID) {
    memcpy(uid, reader.uid.uidByte, n);
    len = n;
    reader.PICC_HaltA();             // so a tag left on the reader is read once
    reader.PCD_StopCrypto1();
    return true;
  }
  reader.PICC_HaltA();               // 10-byte UIDs are not supported
  reader.PCD_StopCrypto1();
  return false;
}

#else  // real reader off: nothing happens, the Serial 'tag' command still works

void rfidBegin() {
  Serial.println(F("[RFID] real reader off (USE_REAL_RFID off): use the tag command"));
}
bool rfidPoll(uint8_t*, uint8_t&) { return false; }

#endif
