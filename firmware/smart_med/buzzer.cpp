// buzzer.cpp - millis()-based beeping, so nothing in loop() ever waits.
#include "buzzer.h"
#include "pins.h"

static bool on = false;
static uint8_t beepsLeft = 0;
static uint16_t onTimeMs = 0, offTimeMs = 0;
static unsigned long phaseStartMs = 0;

// true = make noise. Handles both module types.
static void drive(bool sound) {
  digitalWrite(PIN_BUZZER, (sound != BUZZER_ACTIVE_LOW) ? HIGH : LOW);
}

void buzzerBegin() {
  // Write the silent level BEFORE switching to OUTPUT, so an active-LOW
  // module never gets a LOW pulse at power-up (R9).
  digitalWrite(PIN_BUZZER, BUZZER_ACTIVE_LOW ? HIGH : LOW);
  pinMode(PIN_BUZZER, OUTPUT);
  on = false;
  beepsLeft = 0;
}

void buzzerPattern(uint8_t beeps, uint16_t onMs, uint16_t offMs) {
  if (beeps == 0) return;
  beepsLeft = beeps;
  onTimeMs = onMs;
  offTimeMs = offMs;
  drive(true);
  on = true;
  phaseStartMs = millis();
}

void buzzerBeep(uint16_t ms) { buzzerPattern(1, ms, 0); }

void buzzerService() {
  if (beepsLeft == 0) return;
  unsigned long now = millis();
  if (on && now - phaseStartMs >= onTimeMs) {          // end of a beep
    drive(false);
    on = false;
    phaseStartMs = now;
    beepsLeft--;
  } else if (!on && now - phaseStartMs >= offTimeMs) { // end of the gap
    drive(true);
    on = true;
    phaseStartMs = now;
  }
}
