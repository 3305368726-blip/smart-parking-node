#pragma once

#include <Arduino.h>

#include "parking_types.h"

class ParkingDetector {
 public:
  void startCalibration(uint32_t nowMs);
  DetectionResult update(const SensorSnapshot& snapshot, uint32_t nowMs,
                         bool allowBaselineUpdate);

 private:
  float vectorMagnitude(float x, float y, float z) const;

  bool calibrating_ = true;
  uint32_t calibrationStartedMs_ = 0;
  uint32_t calibrationSamples_ = 0;
  double calibrationSumX_ = 0.0;
  double calibrationSumY_ = 0.0;
  double calibrationSumZ_ = 0.0;

  float baselineX_ = 0.0f;
  float baselineY_ = 0.0f;
  float baselineZ_ = 0.0f;
  float filteredDeltaPercent_ = 0.0f;
  bool filteredInitialized_ = false;
  bool ultrasonicLatched_ = false;
};

