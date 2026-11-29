#include "console.h"

#include <math.h>

#include "config.h"

namespace {

const char* boolText(bool value) {
  return value ? "true" : "false";
}

float roundTo(float value, uint8_t decimals) {
  const float scale = powf(10.0f, decimals);
  return roundf(value * scale) / scale;
}

}  // namespace

void SerialConsole::begin() {
  Serial.begin(cfg::SERIAL_BAUD);
  lineBuffer_.reserve(48);
  delay(200);
}

LocalAction SerialConsole::poll() {
  while (Serial.available() > 0) {
    const char ch = static_cast<char>(Serial.read());
    if (ch == '\r') {
      continue;
    }
    if (ch == '\n') {
      const String command = lineBuffer_;
      lineBuffer_ = "";
      if (!command.isEmpty()) {
        return parseCommand(command);
      }
      continue;
    }

    if (lineBuffer_.length() < 47) {
      lineBuffer_ += ch;
    } else {
      lineBuffer_ = "";
      return LocalAction::Invalid;
    }
  }
  return LocalAction::None;
}

LocalAction SerialConsole::parseCommand(String command) {
  command.trim();
  command.toLowerCase();
  if (command == "lock") {
    return LocalAction::Lock;
  }
  if (command == "unlock") {
    return LocalAction::Unlock;
  }
  if (command == "query") {
    return LocalAction::Query;
  }
  if (command == "auto") {
    return LocalAction::Auto;
  }
  if (command == "manual") {
    return LocalAction::Manual;
  }
  if (command == "help") {
    return LocalAction::Help;
  }
  if (command == "net") {
    return LocalAction::Net;
  }
  if (command == "status") {
    return LocalAction::Status;
  }
  if (command == "forget") {
    return LocalAction::Forget;
  }
  return LocalAction::Invalid;
}

void SerialConsole::printStatus(const SensorSnapshot& snapshot,
                                const DetectionResult& detection,
                                SpotState state, bool servoLocked,
                                uint32_t nowMs) {
  Serial.printf(
      "{\"type\":\"status\",\"uptime_ms\":%lu,\"state\":\"%s\","
      "\"candidate\":\"%s\",\"confidence\":%.2f,\"calibrating\":%s,"
      "\"fault\":%s,\"fault_reason\":\"%s\",\"mag_raw\":{\"x\":%d,"
      "\"y\":%d,\"z\":%d},\"mag_gauss\":{\"x\":%.3f,\"y\":%.3f,"
      "\"z\":%.3f},\"mag_delta_pct\":%.2f,\"accel_g\":{\"x\":%.3f,"
      "\"y\":%.3f,\"z\":%.3f},\"gyro_dps\":{\"x\":%.2f,\"y\":%.2f,"
      "\"z\":%.2f},\"tilt_deg\":%.2f,\"distance_cm\":",
      static_cast<unsigned long>(nowMs), toString(state),
      toString(detection.candidate), roundTo(detection.confidence, 2),
      boolText(detection.calibrating), boolText(detection.fault),
      detection.faultReason.c_str(), snapshot.magX, snapshot.magY,
      snapshot.magZ, roundTo(snapshot.magXGauss, 3),
      roundTo(snapshot.magYGauss, 3), roundTo(snapshot.magZGauss, 3),
      roundTo(detection.magneticDeltaPercent, 2),
      roundTo(snapshot.accelXG, 3), roundTo(snapshot.accelYG, 3),
      roundTo(snapshot.accelZG, 3), roundTo(snapshot.gyroXDps, 2),
      roundTo(snapshot.gyroYDps, 2), roundTo(snapshot.gyroZDps, 2),
      roundTo(snapshot.tiltDeg, 2));

  if (snapshot.ultrasonicOk && snapshot.distanceCm >= 0.0f) {
    Serial.printf("%.2f", roundTo(snapshot.distanceCm, 2));
  } else {
    Serial.print("null");
  }

  Serial.printf(
      ",\"ir\":%s,\"pir\":%s,\"ir_raw_high\":%s,\"pir_raw_high\":%s,"
      "\"ir_enabled\":%s,\"pir_enabled\":%s,"
      "\"sensor_ok\":{\"magnetometer\":%s,"
      "\"mpu6500\":%s,\"ultrasonic\":%s},\"magnetometer_type\":\"%s\","
      "\"magnetometer_id\":%u,\"imu_who_am_i\":%u,"
      "\"lock\":\"%s\"}\n",
      boolText(snapshot.infraredDetected), boolText(snapshot.pirDetected),
      boolText(snapshot.infraredRawHigh), boolText(snapshot.pirRawHigh),
      boolText(snapshot.infraredEnabled), boolText(snapshot.pirEnabled),
      boolText(snapshot.magnetometerOk), boolText(snapshot.imuOk),
      boolText(snapshot.ultrasonicOk), toString(snapshot.magnetometerType),
      snapshot.magnetometerChipId, snapshot.imuWhoAmI,
      servoLocked ? "locked" : "unlocked");
}

void SerialConsole::printCommandResponse(const char* action, const char* result,
                                         const char* detail, uint32_t nowMs,
                                         const char* mode) {
  if (mode == nullptr) {
    Serial.printf(
        "{\"type\":\"response\",\"action\":\"%s\",\"result\":\"%s\","
        "\"detail\":\"%s\",\"uptime_ms\":%lu}\n",
        action, result, detail, static_cast<unsigned long>(nowMs));
  } else {
    Serial.printf(
        "{\"type\":\"response\",\"action\":\"%s\",\"result\":\"%s\","
        "\"detail\":\"%s\",\"mode\":\"%s\",\"uptime_ms\":%lu}\n",
        action, result, detail, mode, static_cast<unsigned long>(nowMs));
  }
}

void SerialConsole::printNetworkStatus(bool wifiConfigured,
                                       bool wifiConnected,
                                       bool mqttConfigured,
                                       bool mqttConnected,
                                       const char* ipAddress, int32_t rssi,
                                       bool timeSynced, uint32_t nowMs) {
  Serial.printf(
      "{\"type\":\"network\",\"wifi_configured\":%s,"
      "\"wifi_connected\":%s,\"mqtt_configured\":%s,"
      "\"mqtt_connected\":%s,\"ip\":\"%s\",\"rssi\":%ld,"
      "\"time_synced\":%s,\"uptime_ms\":%lu}\n",
      boolText(wifiConfigured), boolText(wifiConnected),
      boolText(mqttConfigured), boolText(mqttConnected),
      ipAddress == nullptr ? "" : ipAddress, static_cast<long>(rssi),
      boolText(timeSynced), static_cast<unsigned long>(nowMs));
}

void SerialConsole::printHelp() {
  Serial.println(
      "{\"type\":\"help\",\"commands\":[\"lock\",\"unlock\",\"query\","
      "\"auto\",\"manual\",\"status\",\"net\",\"forget\"]}");
}

