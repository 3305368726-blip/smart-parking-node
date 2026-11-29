#pragma once

#include <Arduino.h>

#include "parking_types.h"

class OutputController {
 public:
  void begin();
  void update(SpotState state, uint32_t nowMs);
  void beep();

  void lockServo();
  void unlockServo();
  bool servoLocked() const { return servoLocked_; }

 private:
  void setLed(uint8_t pin, bool on);
  void setAllLeds(bool red, bool yellow, bool green);
  void setBuzzer(bool on);
  void setServoPulseUs(uint16_t pulseUs);
  void handleBuzzer(uint32_t nowMs);

  SpotState displayedState_ = SpotState::Boot;
  uint32_t stateStartedMs_ = 0;
  uint32_t lastBlinkToggleMs_ = 0;
  bool blinkVisible_ = false;

  bool servoLocked_ = true;
  uint32_t buzzerStartedMs_ = 0;
  bool buzzerOn_ = false;
};

