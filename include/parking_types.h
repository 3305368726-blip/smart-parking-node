#pragma once

#include <Arduino.h>

enum class SpotState : uint8_t {
  Boot,
  Calibrating,
  Free,
  Detecting,
  Occupied,
  Leaving,
  Fault,
};

enum class Candidate : uint8_t {
  Free,
  Occupied,
  Unknown,
};

enum class MagnetometerType : uint8_t {
  None,
  Hmc5883l,
  Qmc5883p,
};

struct SensorSnapshot {
  uint32_t sampledAtMs = 0;

  bool magnetometerOk = false;
  MagnetometerType magnetometerType = MagnetometerType::None;
  uint8_t magnetometerChipId = 0;
  uint16_t magnetometerErrorCount = 0;
  int16_t magX = 0;
  int16_t magY = 0;
  int16_t magZ = 0;
  float magXGauss = 0.0f;
  float magYGauss = 0.0f;
  float magZGauss = 0.0f;

  bool imuOk = false;
  uint8_t imuWhoAmI = 0;
  float accelXG = 0.0f;
  float accelYG = 0.0f;
  float accelZG = 0.0f;
  float gyroXDps = 0.0f;
  float gyroYDps = 0.0f;
  float gyroZDps = 0.0f;
  float tiltDeg = 0.0f;

  bool ultrasonicOk = false;
  float distanceCm = -1.0f;

  bool infraredDetected = false;
  bool pirDetected = false;
  bool infraredRawHigh = true;
  bool pirRawHigh = false;
  bool infraredEnabled = false;
  bool pirEnabled = false;
};

struct DetectionResult {
  Candidate candidate = Candidate::Unknown;
  bool calibrating = true;
  bool fault = false;
  float confidence = 0.0f;
  float magneticDeltaPercent = 0.0f;
  bool magneticEvidence = false;
  bool ultrasonicEvidence = false;
  bool infraredEvidence = false;
  bool pirEvidence = false;
  String faultReason;
};

struct StateResult {
  SpotState state = SpotState::Boot;
  bool changed = false;
  uint32_t stateSinceMs = 0;
};

const char* toString(SpotState state);
const char* toString(Candidate candidate);
const char* toString(MagnetometerType type);

