#include "outputs.h"

#include <Arduino.h>

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
#include <esp32-hal-ledc.h>
#include <esp32-hal-rgb-led.h>
#endif

#include "config.h"

void OutputController::begin() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  // WS2812 latches its last color across resets. Clear the onboard RGB LED
  // explicitly so an old example color does not remain illuminated.
  rgbLedWrite(cfg::ONBOARD_RGB_PIN, 0, 0, 0);
#endif

  pinMode(cfg::LED_RED_PIN, OUTPUT);
  pinMode(cfg::LED_YELLOW_PIN, OUTPUT);
  pinMode(cfg::LED_GREEN_PIN, OUTPUT);
  pinMode(cfg::BUZZER_PIN, OUTPUT);

  setAllLeds(false, false, false);
  setBuzzer(false);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(cfg::SERVO_PIN, cfg::SERVO_FREQUENCY_HZ,
             cfg::SERVO_RESOLUTION_BITS);
#else
  ledcSetup(cfg::SERVO_CHANNEL, cfg::SERVO_FREQUENCY_HZ,
            cfg::SERVO_RESOLUTION_BITS);
  ledcAttachPin(cfg::SERVO_PIN, cfg::SERVO_CHANNEL);
#endif

  lockServo();
}

void OutputController::setLed(uint8_t pin, bool on) {
  const bool high = cfg::LED_ACTIVE_HIGH ? on : !on;
  digitalWrite(pin, high ? HIGH : LOW);
}

void OutputController::setAllLeds(bool red, bool yellow, bool green) {
  setLed(cfg::LED_RED_PIN, red);
  setLed(cfg::LED_YELLOW_PIN, yellow);
  setLed(cfg::LED_GREEN_PIN, green);
}

void OutputController::setBuzzer(bool on) {
  const bool level = cfg::BUZZER_ACTIVE_LOW ? !on : on;
  digitalWrite(cfg::BUZZER_PIN, level ? HIGH : LOW);
}

void OutputController::beep() {
  setBuzzer(true);
  buzzerOn_ = true;
  buzzerStartedMs_ = millis();
}

void OutputController::handleBuzzer(uint32_t nowMs) {
  if (buzzerOn_ && nowMs - buzzerStartedMs_ >= cfg::BUZZER_BEEP_MS) {
    setBuzzer(false);
    buzzerOn_ = false;
  }
}

void OutputController::setServoPulseUs(uint16_t pulseUs) {
  const uint32_t maxDuty = (1UL << cfg::SERVO_RESOLUTION_BITS) - 1UL;
  const uint32_t duty =
      (static_cast<uint32_t>(pulseUs) * cfg::SERVO_FREQUENCY_HZ * maxDuty) /
      1000000UL;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(cfg::SERVO_PIN, duty);
#else
  ledcWrite(cfg::SERVO_CHANNEL, duty);
#endif
}

void OutputController::lockServo() {
  setServoPulseUs(cfg::SERVO_LOCK_US);
  servoLocked_ = true;
}

void OutputController::unlockServo() {
  setServoPulseUs(cfg::SERVO_UNLOCK_US);
  servoLocked_ = false;
}

void OutputController::update(SpotState state, uint32_t nowMs) {
  handleBuzzer(nowMs);

  if (state != displayedState_) {
    displayedState_ = state;
    stateStartedMs_ = nowMs;
    lastBlinkToggleMs_ = nowMs;
    blinkVisible_ = true;
  }

  const bool shouldBlink =
      state == SpotState::Calibrating || state == SpotState::Detecting ||
      state == SpotState::Leaving || state == SpotState::Fault;

  if (shouldBlink && nowMs - lastBlinkToggleMs_ >= cfg::STATE_LED_BLINK_MS) {
    lastBlinkToggleMs_ = nowMs;
    blinkVisible_ = !blinkVisible_;
  }

  switch (state) {
    case SpotState::Free:
      setAllLeds(servoLocked_, false, !servoLocked_);
      break;
    case SpotState::Occupied:
      setAllLeds(servoLocked_, false, !servoLocked_);
      break;
    case SpotState::Calibrating:
    case SpotState::Detecting:
    case SpotState::Leaving:
    case SpotState::Fault:
      setAllLeds(false, blinkVisible_, false);
      break;
    case SpotState::Boot:
      setAllLeds(false, blinkVisible_, false);
      break;
  }
}

