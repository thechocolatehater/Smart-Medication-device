// rtc.cpp - DS3231 over I2C (SDA A4, SCL A5), no library, same register reads
// as the I2C test you ran on real hardware.
#include "rtc.h"
#include "pins.h"
#include "scheduler.h"      // dateValid()

#ifdef USE_REAL_RTC

#include <Wire.h>

static bool present = false;

static uint8_t toBcd(uint8_t v)   { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static uint8_t fromBcd(uint8_t b) { return (uint8_t)((b >> 4) * 10 + (b & 0x0F)); }

static bool readRegs(uint8_t start, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(I2C_ADDR_RTC);
  Wire.write(start);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(I2C_ADDR_RTC, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

void rtcBegin() {
  Wire.begin();
  uint8_t st;
  present = readRegs(0x0F, &st, 1);      // status register
  if (present) {
    Serial.print(F("[RTC] DS3231 found, lost-power flag: "));
    Serial.println((st & 0x80) ? F("YES (time not trusted)") : F("no"));
  } else {
    Serial.println(F("[WARN] DS3231 not answering: check SDA A4, SCL A5, 5V, GND"));
  }
}

bool rtcPresent() { return present; }

bool rtcLostPower() {
  uint8_t st;
  if (!readRegs(0x0F, &st, 1)) return true;   // cannot read: do not trust it
  return (st & 0x80) != 0;
}

bool rtcRead(uint8_t& y, uint8_t& m, uint8_t& d, uint8_t& hh, uint8_t& mm, uint8_t& ss) {
  uint8_t r[7];
  if (!readRegs(0x00, r, 7)) return false;
  if (r[2] & 0x40) return false;              // 12-hour mode: we only ever write 24-hour
  ss = fromBcd(r[0] & 0x7F);
  mm = fromBcd(r[1] & 0x7F);
  hh = fromBcd(r[2] & 0x3F);
  d  = fromBcd(r[4] & 0x3F);
  m  = fromBcd(r[5] & 0x1F);
  y  = fromBcd(r[6]);
  if (ss > 59 || mm > 59 || hh > 23) return false;
  if (!dateValid(y, m, d)) return false;
  return true;
}

bool rtcWrite(uint8_t y, uint8_t m, uint8_t d, uint8_t hh, uint8_t mm) {
  if (!present || !dateValid(y, m, d) || hh > 23 || mm > 59) return false;
  Wire.beginTransmission(I2C_ADDR_RTC);
  Wire.write((uint8_t)0x00);
  Wire.write(toBcd(0));       // seconds
  Wire.write(toBcd(mm));      // minutes
  Wire.write(toBcd(hh));      // hours, bit 6 = 0 means 24-hour mode
  Wire.write(toBcd(1));       // day of week: not used, but must be 1-7
  Wire.write(toBcd(d));
  Wire.write(toBcd(m));
  Wire.write(toBcd(y));
  if (Wire.endTransmission() != 0) return false;

  uint8_t st;
  if (!readRegs(0x0F, &st, 1)) return false;
  st &= (uint8_t)~0x80;                       // clear the lost-power flag
  Wire.beginTransmission(I2C_ADDR_RTC);
  Wire.write((uint8_t)0x0F);
  Wire.write(st);
  if (Wire.endTransmission() != 0) return false;

  return !rtcLostPower();                     // read it back: the flag must now be clear
}

#else  // real clock off: nothing touches the I2C pins

void rtcBegin() { Serial.println(F("[RTC] real clock off (USE_REAL_RTC off): use date and time")); }
bool rtcPresent() { return false; }
bool rtcLostPower() { return true; }
bool rtcRead(uint8_t&, uint8_t&, uint8_t&, uint8_t&, uint8_t&, uint8_t&) { return false; }
bool rtcWrite(uint8_t, uint8_t, uint8_t, uint8_t, uint8_t) { return false; }

#endif
