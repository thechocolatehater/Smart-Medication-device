// buttons.cpp - debounce and 5 s hold detection. Uses millis() only, no delay().
#include "buttons.h"
#include "pins.h"

static const uint8_t BTN_PINS[BTN_COUNT] = {
  PIN_BTN_REPEAT, PIN_BTN_ACK, PIN_BTN_NEXT, PIN_BTN_CAREGIVER
};

static const unsigned long DEBOUNCE_MS = 30;     // a reading must stay the same this long
static const unsigned long HOLD_MS     = 5000UL; // caregiver button hold time

static bool rawLast[BTN_COUNT];            // last raw reading (true = pressed)
static bool stable[BTN_COUNT];             // confirmed state (true = pressed)
static unsigned long changedAt[BTN_COUNT]; // when the raw reading last changed
static unsigned long pressedAt[BTN_COUNT]; // when the confirmed press began
static bool holdSent[BTN_COUNT];           // hold already reported for this press
static uint16_t counts[BTN_COUNT];

void buttonsBegin() {
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    pinMode(BTN_PINS[i], INPUT_PULLUP);
    rawLast[i] = false;
    stable[i] = false;
    holdSent[i] = false;
    changedAt[i] = 0;
    pressedAt[i] = 0;
    counts[i] = 0;
  }
}

bool buttonsPoll(ButtonId& id, ButtonEvent& ev) {
  unsigned long now = millis();
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    bool raw = (digitalRead(BTN_PINS[i]) == LOW);

    if (raw != rawLast[i]) {               // reading flipped: restart the debounce timer
      rawLast[i] = raw;
      changedAt[i] = now;
    }

    // Accept a new state only after the reading has been steady for DEBOUNCE_MS.
    if (raw != stable[i] && now - changedAt[i] >= DEBOUNCE_MS) {
      stable[i] = raw;
      if (raw) {                           // confirmed press-down
        pressedAt[i] = now;
        holdSent[i] = false;
        if (counts[i] < 65535) counts[i]++;
        if (i != BTN_CAREGIVER) {          // D5-D7 act immediately
          id = (ButtonId)i;
          ev = BTN_EVT_PRESS;
          return true;
        }
      }
    }

    // Caregiver button: report one HOLD after 5 s, while it is still pressed.
    if (i == BTN_CAREGIVER && stable[i] && !holdSent[i] && now - pressedAt[i] >= HOLD_MS) {
      holdSent[i] = true;
      id = BTN_CAREGIVER;
      ev = BTN_EVT_HOLD;
      return true;
    }
  }
  return false;
}

uint16_t buttonPressCount(ButtonId id) { return counts[id]; }

void buttonsResetCounts() {
  for (uint8_t i = 0; i < BTN_COUNT; i++) counts[i] = 0;
}
