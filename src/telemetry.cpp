#include "telemetry.h"

namespace {

const char* boolText(bool value) {
  return value ? "true" : "false";
}

}  // namespace

String buildTelemetryJson(const SensorSnapshot& snapshot,
                          const DetectionResult& detection, SpotState state,
                          bool occupied, bool servoLocked,
                          bool automaticLockEnabled,
                          const ConnectivityManager& network, uint32_t nowMs,
                          const char* firmwareVersion,
                          const RpcResult* rpcResult) {
  char distance[16] = "null";
  if (snapshot.ultrasonicOk && snapshot.distanceCm > 0.0f) {
    snprintf(distance, sizeof(distance), "%.2f", snapshot.distanceCm);
  }

  const char* lockState =
      (rpcResult != nullptr && rpcResult->lockStateUnknown)
          ? "unknown"
          : (servoLocked ? "locked" : "unlocked");

  char buffer[1024] = {0};
  int length = snprintf(
      buffer, sizeof(buffer),
      "{\"spotCode\":\"%s\",\"occupied\":%s,\"lockState\":\"%s\","
      "\"status\":\"%s\",\"candidate\":\"%s\",\"confidence\":%.2f,"
      "\"calibrating\":%s,\"fault\":%s,\"fault_reason\":\"%s\","
      "\"mag_delta_pct\":%.2f,\"tilt_deg\":%.2f,"
      "\"distance_cm\":%s,\"ir\":%s,\"pir\":%s,"
      "\"mode\":\"%s\",\"rssi\":%ld,\"fw\":\"%s\",\"ts\":%lu,"
      "\"uptime_ms\":%lu}",
      cfg::SPOT_CODE, boolText(occupied), lockState, toString(state),
      toString(detection.candidate), detection.confidence,
      boolText(detection.calibrating), boolText(detection.fault),
      detection.faultReason.c_str(), detection.magneticDeltaPercent,
      snapshot.tiltDeg, distance,
      boolText(snapshot.infraredDetected), boolText(snapshot.pirDetected),
      automaticLockEnabled ? "auto" : "manual",
      static_cast<long>(network.wifiRssi()), firmwareVersion,
      static_cast<unsigned long>(
          network.isTimeSynced() ? network.epochSeconds() : 0),
      static_cast<unsigned long>(nowMs));

  if (rpcResult != nullptr && length > 0 &&
      length < static_cast<int>(sizeof(buffer)) - 1) {
    const int closingBraceIndex = length - 1;
    length = closingBraceIndex;
    length += snprintf(
        buffer + length, sizeof(buffer) - length,
        ",\"commandId\":\"%s\",\"commandResult\":\"%s\"",
        rpcResult->commandId.c_str(), rpcResult->result.c_str());
    if (!rpcResult->errorCode.isEmpty() &&
        length < static_cast<int>(sizeof(buffer)) - 1) {
      length += snprintf(
          buffer + length, sizeof(buffer) - length,
          ",\"errorCode\":\"%s\"", rpcResult->errorCode.c_str());
    }
    if (length < static_cast<int>(sizeof(buffer)) - 1) {
      snprintf(buffer + length, sizeof(buffer) - length, "}");
    }
  }
  return String(buffer);
}

String buildBlePhoneTelemetryJson(
    const SensorSnapshot& snapshot, const DetectionResult& detection,
    SpotState state, bool occupied, bool servoLocked,
    bool automaticLockEnabled, const ConnectivityManager& network,
    uint32_t nowMs, const char* firmwareVersion,
    const RpcResult* rpcResult) {
  char distance[16] = "null";
  if (snapshot.ultrasonicOk && snapshot.distanceCm > 0.0f) {
    snprintf(distance, sizeof(distance), "%.2f", snapshot.distanceCm);
  }

  const char* lockState =
      (rpcResult != nullptr && rpcResult->lockStateUnknown)
          ? "unknown"
          : (servoLocked ? "locked" : "unlocked");

  char buffer[1536] = {0};
  int length = snprintf(
      buffer, sizeof(buffer),
      "{\"t\":\"sensor\",\"spotCode\":\"%s\",\"occupied\":%s,"
      "\"lockState\":\"%s\",\"status\":\"%s\",\"candidate\":\"%s\","
      "\"confidence\":%.2f,\"calibrating\":%s,\"fault\":%s,"
      "\"fault_reason\":\"%s\",\"mag_raw\":{\"x\":%d,\"y\":%d,\"z\":%d},"
      "\"mag_gauss\":{\"x\":%.3f,\"y\":%.3f,\"z\":%.3f},"
      "\"mag_delta_pct\":%.2f,\"accel_g\":{\"x\":%.3f,\"y\":%.3f,"
      "\"z\":%.3f},\"gyro_dps\":{\"x\":%.2f,\"y\":%.2f,\"z\":%.2f},"
      "\"tilt_deg\":%.2f,\"distance_cm\":%s,\"ir\":%s,\"pir\":%s,"
      "\"mode\":\"%s\",\"rssi\":%ld,\"fw\":\"%s\",\"ts\":%lu,"
      "\"uptime_ms\":%lu}",
      cfg::SPOT_CODE, boolText(occupied), lockState, toString(state),
      toString(detection.candidate), detection.confidence,
      boolText(detection.calibrating), boolText(detection.fault),
      detection.faultReason.c_str(), snapshot.magX, snapshot.magY,
      snapshot.magZ, snapshot.magXGauss, snapshot.magYGauss,
      snapshot.magZGauss, detection.magneticDeltaPercent, snapshot.accelXG,
      snapshot.accelYG, snapshot.accelZG, snapshot.gyroXDps,
      snapshot.gyroYDps, snapshot.gyroZDps, snapshot.tiltDeg, distance,
      boolText(snapshot.infraredDetected), boolText(snapshot.pirDetected),
      automaticLockEnabled ? "auto" : "manual",
      static_cast<long>(network.wifiRssi()), firmwareVersion,
      static_cast<unsigned long>(
          network.isTimeSynced() ? network.epochSeconds() : 0),
      static_cast<unsigned long>(nowMs));

  if (rpcResult != nullptr && length > 0 &&
      length < static_cast<int>(sizeof(buffer)) - 1) {
    const int closingBraceIndex = length - 1;
    length = closingBraceIndex;
    length += snprintf(
        buffer + length, sizeof(buffer) - length,
        ",\"commandId\":\"%s\",\"commandResult\":\"%s\"",
        rpcResult->commandId.c_str(), rpcResult->result.c_str());
    if (!rpcResult->errorCode.isEmpty() &&
        length < static_cast<int>(sizeof(buffer)) - 1) {
      length += snprintf(
          buffer + length, sizeof(buffer) - length,
          ",\"errorCode\":\"%s\"", rpcResult->errorCode.c_str());
    }
    if (length < static_cast<int>(sizeof(buffer)) - 1) {
      snprintf(buffer + length, sizeof(buffer) - length, "}");
    }
  }
  return String(buffer) + "\n";
}

String buildBleStatusJson(SpotState state, bool servoLocked,
                          bool automaticLockEnabled,
                          const ConnectivityManager& network, uint32_t nowMs,
                          const char* firmwareVersion) {
  char buffer[192] = {0};
  snprintf(
      buffer, sizeof(buffer),
      "{\"t\":\"s\",\"fw\":\"%s\",\"st\":\"%s\",\"lk\":\"%s\","
      "\"md\":\"%s\",\"wc\":%d,\"wn\":%d,\"mc\":%d,\"mn\":%d,"
      "\"ip\":\"%s\",\"r\":%ld,\"ntp\":%d,\"up\":%lu}",
      firmwareVersion, toString(state), servoLocked ? "locked" : "unlocked",
      automaticLockEnabled ? "auto" : "manual",
      static_cast<int>(network.isWifiConfigured()),
      static_cast<int>(network.isWifiConnected()),
      static_cast<int>(network.isMqttConfigured()),
      static_cast<int>(network.isMqttConnected()), network.ipAddress().c_str(),
      static_cast<long>(network.wifiRssi()),
      static_cast<int>(network.isTimeSynced()),
      static_cast<unsigned long>(nowMs));
  return String(buffer);
}
