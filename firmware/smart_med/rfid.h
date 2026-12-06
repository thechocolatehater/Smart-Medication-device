// rfid.h - RC522 reader (Day 5-6 software).
// SWITCH: the reader is OFF while the next line starts with "//".
// Wire the RC522 WITH its voltage dividers (plan section 4.1) first, then
// remove the two slashes to turn the real reader ON. While it is off, nothing
// touches the SPI pins and the Serial 'tag' command still works.
#pragma once
#include <Arduino.h>

#define USE_REAL_RFID

void rfidBegin();                              // call once in setup()
bool rfidPoll(uint8_t* uid, uint8_t& len);     // true when a NEW tag was read (len = 4 or 7)
