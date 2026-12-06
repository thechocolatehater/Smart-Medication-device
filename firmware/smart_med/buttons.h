// buttons.h - debounced buttons D5-D8 for the Smart Medication Device (Day 4 software).
// Buttons are wired pin -> button -> GND and use INPUT_PULLUP:
// released reads HIGH, pressed reads LOW.
#pragma once
#include <Arduino.h>

enum ButtonId : uint8_t { BTN_REPEAT, BTN_ACK, BTN_NEXT, BTN_CAREGIVER, BTN_COUNT };
enum ButtonEvent : uint8_t { BTN_EVT_PRESS, BTN_EVT_HOLD };

void buttonsBegin();

// Call this every pass of loop(). Returns true when something happened and
// fills in which button (id) and what happened (ev). Never blocks.
//   REPEAT / ACK / NEXT : BTN_EVT_PRESS the moment the press is confirmed.
//   CAREGIVER           : BTN_EVT_HOLD once, after it has been held 5 s.
bool buttonsPoll(ButtonId& id, ButtonEvent& ev);

// Confirmed presses since boot (for the "20 presses each" test).
uint16_t buttonPressCount(ButtonId id);
void buttonsResetCounts();
