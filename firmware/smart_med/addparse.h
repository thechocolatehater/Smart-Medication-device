// addparse.h - reads the caregiver 'add' command (Day 17 software).
//   add 3 08:00 20:00 until 2026-12-31
// means: container 3, doses at 8:00 AM and 8:00 PM, schedule valid until 31 Dec 2026.
#pragma once
#include <Arduino.h>
#include "records.h"          // MAX_DOSES, MAX_RECORDS

struct AddSpec {
  uint8_t  slot;              // container 1-10
  uint8_t  doseCount;         // 1-4
  uint16_t doseMin[MAX_DOSES];// minutes after midnight, smallest first
  uint8_t  validY, validM, validD;   // validY = year - 2000
};

// args = the text after "add " (already lower case; this function changes it).
// Returns 0 when it is fine, or a short message saying what is wrong.
const __FlashStringHelper* parseAddCommand(char* args, AddSpec& out);
