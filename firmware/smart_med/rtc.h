// rtc.h - DS3231 real-time clock (Day 8 software).
// SWITCH: the real clock is OFF while the next line starts with "//".
// With it off, nothing touches the I2C pins and the Serial 'date' and
// 'time' commands work as before.
// Rules: setup() only READS the clock. The time is written only by the
// caregiver 'setclock' command, never automatically.
#pragma once
#include <Arduino.h>

#define USE_REAL_RTC

void rtcBegin();          // call once in setup(): starts I2C and looks for the DS3231 (reads only)
bool rtcPresent();        // true if the DS3231 answered at boot
bool rtcLostPower();      // true if the "oscillator stopped" flag is set (time cannot be trusted)

// Reads the time. y = year - 2000. Returns false if the chip does not answer
// or gives values that cannot be right.
bool rtcRead(uint8_t& y, uint8_t& m, uint8_t& d, uint8_t& hh, uint8_t& mm, uint8_t& ss);

// Writes the time (seconds = 0), clears the lost-power flag, then reads the
// flag back. Returns true only if the chip accepted it and the flag is clear.
bool rtcWrite(uint8_t y, uint8_t m, uint8_t d, uint8_t hh, uint8_t mm);
