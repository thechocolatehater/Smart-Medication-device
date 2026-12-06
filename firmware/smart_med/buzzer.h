// buzzer.h - non-blocking beeps for the 3-pin active buzzer module on A0 (Day 4).
#pragma once
#include <Arduino.h>

// Risk R9: some modules beep when the I/O pin is LOW, others when it is HIGH.
// Leave this false first. If the buzzer sounds non-stop from power-on, or
// stays silent in the 'buzz' test, change it to true and re-upload.
const bool BUZZER_ACTIVE_LOW = true;

void buzzerBegin();                                            // call once in setup()
void buzzerService();                                          // call every loop(); ends beeps on time
void buzzerPattern(uint8_t beeps, uint16_t onMs, uint16_t offMs);
void buzzerBeep(uint16_t ms);                                  // one beep
