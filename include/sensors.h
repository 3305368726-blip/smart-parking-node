#pragma once

#include <Arduino.h>

#include "parking_types.h"

class SensorManager {
 public:
  bool begin();
  SensorSnapshot poll(uint32_t nowMs);

  bool magnetometerHealthy() const { return snapshot_.magnetometerOk; }
  MagnetometerType magnetometerType() const {
    return snapshot_.magnetometerType;
  }
  bool imuHealthy() const { return snapshot_.imuOk; }
  bool reinitializeMagnetometer();
  bool reinitializeImu();
  bool restartI2CBus();
  void scanI2CBus();

 private:
  bool beginMagnetometer();
  bool beginHmc();
  bool beginQmc();
  bool beginImu();
  bool readHmc();
  bool readQmc();
  bool readMagnetometer();
  bool readImu();
  bool readUltrasonic();

  bool isDevicePresent(uint8_t address);
  bool writeRegister(uint8_t address, uint8_t reg, uint8_t value);
  bool readRegisters(uint8_t address, uint8_t reg, uint8_t* data, size_t length);

  SensorSnapshot snapshot_;
  uint32_t lastUltrasonicMs_ = 0;
  uint8_t ultrasonicTimeouts_ = 0;
  uint8_t magnetometerReadFailures_ = 0;
  uint8_t imuReadFailures_ = 0;
  uint32_t infraredHoldUntilMs_ = 0;
  bool haveGravityReference_ = false;
  float gravityReference_[3] = {0.0f, 0.0f, 1.0f};
};

