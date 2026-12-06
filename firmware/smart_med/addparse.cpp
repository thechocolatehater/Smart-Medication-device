// addparse.cpp - checks every part of the 'add' command before anything is saved.
#include "addparse.h"
#include "scheduler.h"        // dateValid()

const __FlashStringHelper* parseAddCommand(char* args, AddSpec& out) {
  memset(&out, 0, sizeof(out));

  char* tok = strtok(args, " ");
  if (!tok) return F("Use: add 3 08:00 20:00 until 2026-12-31");
  int slot = atoi(tok);
  if (slot < 1 || slot > MAX_RECORDS) return F("Container number must be 1 to 10");
  out.slot = slot;

  bool haveUntil = false;
  while ((tok = strtok(0, " ")) != 0) {
    if (strcmp(tok, "until") == 0) {
      tok = strtok(0, " ");
      if (!tok) return F("Put a date after until");
      int y = atoi(tok);
      const char* d1 = strchr(tok, '-');
      const char* d2 = d1 ? strchr(d1 + 1, '-') : 0;
      int m = d1 ? atoi(d1 + 1) : 0;
      int d = d2 ? atoi(d2 + 1) : 0;
      if (y < 2000 || y > 2099 || !dateValid(y - 2000, m, d)) return F("Date must be YYYY-MM-DD");
      out.validY = y - 2000;
      out.validM = m;
      out.validD = d;
      haveUntil = true;
      if (strtok(0, " ")) return F("Nothing may come after the date");
      break;
    }
    const char* colon = strchr(tok, ':');
    if (!colon) return F("Dose times look like 08:00");
    int h = atoi(tok);
    int m = atoi(colon + 1);
    if (h < 0 || h > 23 || m < 0 || m > 59) return F("Dose time must be 00:00 to 23:59");
    if (out.doseCount >= MAX_DOSES) return F("At most 4 dose times");
    uint16_t mins = h * 60 + m;
    for (uint8_t i = 0; i < out.doseCount; i++) {
      if (out.doseMin[i] == mins) return F("The same dose time is listed twice");
    }
    out.doseMin[out.doseCount++] = mins;
  }

  if (out.doseCount == 0) return F("Give at least one dose time");
  if (!haveUntil) return F("Add: until YYYY-MM-DD");

  for (uint8_t i = 1; i < out.doseCount; i++) {        // sort the dose times, earliest first
    uint16_t v = out.doseMin[i];
    int8_t j = i - 1;
    while (j >= 0 && out.doseMin[j] > v) { out.doseMin[j + 1] = out.doseMin[j]; j--; }
    out.doseMin[j + 1] = v;
  }
  return 0;
}
