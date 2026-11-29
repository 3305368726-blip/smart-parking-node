#include "detector.h"

#include <math.h>

#include "config.h"

void ParkingDetector::startCalibration(uint32_t nowMs) {
  calibrating_ = true;
  calibrationStartedMs_ = nowMs;
  calibrationSamples_ = 0;
  calibrationSumX_ = 0.0;
  calibrationSumY_ = 0.0;
  calibrationSumZ_ = 0.0;
  filteredInitialized_ = false;
  filteredDeltaPercent_ = 0.0f;
  ultrasonicLatched_ = false;
}

float ParkingDetector::vectorMagnitude(float x, float y, float z) const {
  return sqrt(x * x + y * y + z * z);
}

DetectionResult ParkingDetector::update(const SensorSnapshot& snapshot,
                                        uint32_t nowMs,
                                        bool allowBaselineUpdate) {
  DetectionResult result;
  result.calibrating = calibrating_;
  result.fault = !snapshot.magnetometerOk;

  if (!snapshot.magnetometerOk) {
    result.faultReason = "magnetometer_unavailable";
  }
  if (!snapshot.imuOk) {
    if (!result.faultReason.isEmpty()) {
      result.faultReason += ",";
    }
    result.faultReason += "mpu6500_unavailable";
  }
  if (cfg::IMU_TILT_IS_FAULT && snapshot.imuOk &&
      snapshot.tiltDeg > cfg::IMU_TILT_FAULT_DEG) {
    result.fault = true;
    if (!result.faultReason.isEmpty()) {
      result.faultReason += ",";
    }
    result.faultReason += "tilt_out_of_range";
  }

  if (calibrating_ && snapshot.magnetometerOk) {
    calibrationSumX_ += snapshot.magX;
    calibrationSumY_ += snapshot.magY;
    calibrationSumZ_ += snapshot.magZ;
    ++calibrationSamples_;

    if (calibrationSamples_ >= 20 &&
        nowMs - calibrationStartedMs_ >= cfg::CALIBRATION_MS) {
      baselineX_ = static_cast<float>(calibrationSumX_ / calibrationSamples_);
      baselineY_ = static_cast<float>(calibrationSumY_ / calibrationSamples_);
      baselineZ_ = static_cast<float>(calibrationSumZ_ / calibrationSamples_);
      calibrating_ = false;
      result.calibrating = false;
    }
  }

  if (result.fault) {
    result.candidate = Candidate::Unknown;
    return result;
  }

  if (calibrating_) {
    result.candidate = Candidate::Unknown;
    return result;
  }

  const float dx = static_cast<float>(snapshot.magX) - baselineX_;
  const float dy = static_cast<float>(snapshot.magY) - baselineY_;
  const float dz = static_cast<float>(snapshot.magZ) - baselineZ_;
  const float delta = vectorMagnitude(dx, dy, dz);
  const float baselineMagnitude =
      max(1.0f, vectorMagnitude(baselineX_, baselineY_, baselineZ_));
  const float currentDeltaPercent = 100.0f * delta / baselineMagnitude;

  if (!filteredInitialized_) {
    filteredDeltaPercent_ = currentDeltaPercent;
    filteredInitialized_ = true;
  } else {
    filteredDeltaPercent_ +=
        cfg::MAGNETIC_FILTER_ALPHA *
        (currentDeltaPercent - filteredDeltaPercent_);
  }

  result.magneticDeltaPercent = filteredDeltaPercent_;
  result.magneticEvidence =
      filteredDeltaPercent_ >= cfg::MAGNETIC_DELTA_THRESHOLD_PERCENT;

  if (snapshot.ultrasonicOk && snapshot.distanceCm > 0.0f) {
    const float threshold = ultrasonicLatched_
                                ? cfg::ULTRASONIC_FREE_CM
                                : cfg::ULTRASONIC_OCCUPIED_CM;
    ultrasonicLatched_ = snapshot.distanceCm <= threshold;
    result.ultrasonicEvidence = ultrasonicLatched_;
  } else {
    ultrasonicLatched_ = false;
    result.ultrasonicEvidence = false;
  }

  result.infraredEvidence = snapshot.infraredDetected;
  result.pirEvidence = snapshot.pirDetected;

  float confidence = 0.0f;
  if (result.magneticEvidence) {
    confidence += 0.55f;
  }
  if (result.ultrasonicEvidence) {
    confidence += 0.30f;
  }
  if (result.infraredEvidence) {
    confidence += 0.15f;
  }

  // Magnetic change is the primary signal. A close-range ultrasonic plus
  // infrared pair is accepted as a fallback only when no person is present.
  if (result.magneticEvidence &&
      (result.ultrasonicEvidence || result.infraredEvidence)) {
    result.candidate = Candidate::Occupied;
    result.confidence = confidence;
  } else if (result.ultrasonicEvidence && result.infraredEvidence &&
             !result.pirEvidence) {
    result.candidate = Candidate::Occupied;
    result.confidence = confidence;
  } else if (!result.magneticEvidence && !result.ultrasonicEvidence &&
             !result.infraredEvidence) {
    result.candidate = Candidate::Free;
    result.confidence = max(0.5f, 1.0f - confidence);
  } else {
    result.candidate = Candidate::Unknown;
    result.confidence = confidence;
  }

  if (allowBaselineUpdate && !result.magneticEvidence &&
      !result.ultrasonicEvidence && !result.infraredEvidence) {
    baselineX_ +=
        cfg::MAGNETIC_BASELINE_ALPHA * (static_cast<float>(snapshot.magX) - baselineX_);
    baselineY_ +=
        cfg::MAGNETIC_BASELINE_ALPHA * (static_cast<float>(snapshot.magY) - baselineY_);
    baselineZ_ +=
        cfg::MAGNETIC_BASELINE_ALPHA * (static_cast<float>(snapshot.magZ) - baselineZ_);
  }

  return result;
}

