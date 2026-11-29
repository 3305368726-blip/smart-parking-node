#include <Arduino.h>

#include "ble_gateway.h"
#include "config.h"
#include "console.h"
#include "detector.h"
#include "connectivity.h"
#include "outputs.h"
#include "parking_types.h"
#include "rpc_handler.h"
#include "sensors.h"
#include "settings.h"
#include "state_machine.h"
#include "telemetry.h"

namespace {

constexpr char FIRMWARE_VERSION[] = "0.4.0";

SensorManager sensors;
ParkingDetector detector;
ParkingStateMachine stateMachine;
OutputController outputs;
SerialConsole console;
SettingsStore settingsStore;
DeviceSettings settings;
ConnectivityManager network;
BleGateway bleGateway;
RpcHandler rpcHandler;

SensorSnapshot snapshot;
DetectionResult detection;

uint32_t lastSampleMs = 0;
uint32_t lastJsonMs = 0;
uint32_t lastI2cRecoveryMs = 0;
uint32_t lastTelemetryMs = 0;
uint32_t lastBleStatusMs = 0;
uint32_t sensorSettleUntilMs = 0;
SpotState lastPrintedState = SpotState::Boot;
bool automaticLockEnabled = true;
bool lastMqttConnected = false;
bool confirmedOccupied = false;
bool hasPendingRpcResult = false;
RpcResult pendingRpcResult;
uint32_t nextRpcResultRetryMs = 0;

const char* boolText(bool value) {
  return value ? "true" : "false";
}

void syncLockToState(SpotState state, uint32_t nowMs);
bool publishTelemetry(uint32_t nowMs, const RpcResult* rpcResult = nullptr);
void refreshBleStatus(uint32_t nowMs, bool force,
                      const RpcResult* rpcResult = nullptr);
void applyProvisionedSettings(uint32_t nowMs);

String bleDeviceName() {
  char suffix[8] = {0};
  const uint64_t chipId = ESP.getEfuseMac();
  snprintf(suffix, sizeof(suffix), "%04X",
           static_cast<uint16_t>(chipId & 0xFFFFU));
  return String(cfg::BLE_DEVICE_PREFIX) + suffix;
}

void printBootBanner() {
  Serial.printf(
      "{\"type\":\"boot\",\"firmware\":\"%s\",\"board\":\"ESP32-S3-N16R8\","
      "\"mode\":\"M2-network\",\"serial_baud\":%lu,"
      "\"calibration_ms\":%lu,\"wifi_configured\":%s,"
      "\"mqtt_configured\":%s,\"ble\":true}\n",
      FIRMWARE_VERSION, static_cast<unsigned long>(cfg::SERIAL_BAUD),
      static_cast<unsigned long>(cfg::CALIBRATION_MS),
      boolText(settings.wifiConfigured()),
      boolText(settings.mqttConfigured()));
  Serial.println("{\"type\":\"notice\",\"message\":\"Keep the parking space empty during calibration\"}");
}

bool publishTelemetry(uint32_t nowMs, const RpcResult* rpcResult) {
  if (!network.isMqttConnected()) {
    return false;
  }
  if (rpcResult == nullptr && hasPendingRpcResult) {
    return false;
  }
  const String payload = buildTelemetryJson(
      snapshot, detection, stateMachine.state(), confirmedOccupied,
      outputs.servoLocked(), automaticLockEnabled, network, nowMs,
      FIRMWARE_VERSION, rpcResult);
  const bool published = network.publishTelemetry(payload);
  if (published) {
    lastTelemetryMs = nowMs;
  }
  return published;
}

void refreshBleStatus(uint32_t nowMs, bool force,
                      const RpcResult* rpcResult) {
  const String status = buildBleStatusJson(
      stateMachine.state(), outputs.servoLocked(), automaticLockEnabled,
      network, nowMs, FIRMWARE_VERSION);
  bleGateway.updateStatus(status, force);
  bleGateway.updatePhoneData(buildBlePhoneTelemetryJson(
      snapshot, detection, stateMachine.state(), confirmedOccupied,
      outputs.servoLocked(), automaticLockEnabled, network, nowMs,
      FIRMWARE_VERSION, rpcResult));
}

void processRpc(uint32_t nowMs) {
  if (!hasPendingRpcResult) {
    rpcHandler.update(nowMs, outputs, automaticLockEnabled);
    if (rpcHandler.takeEnteredManual()) {
      refreshBleStatus(nowMs, true);
    }
  }

  String topic;
  String payload;
  while (network.takeRpcMessage(topic, payload)) {
    rpcHandler.acceptMessage(topic, payload, nowMs);
  }

  if (!hasPendingRpcResult) {
    RpcResult result;
    if (rpcHandler.takeResult(result)) {
      pendingRpcResult = result;
      hasPendingRpcResult = true;
      nextRpcResultRetryMs = 0;
      refreshBleStatus(nowMs, true, &pendingRpcResult);
    }
  }

  if (hasPendingRpcResult && network.isMqttConnected() &&
      (nextRpcResultRetryMs == 0 || nowMs >= nextRpcResultRetryMs)) {
    if (publishTelemetry(nowMs, &pendingRpcResult)) {
      pendingRpcResult = RpcResult{};
      hasPendingRpcResult = false;
      nextRpcResultRetryMs = 0;
    } else {
      nextRpcResultRetryMs = nowMs + 5000;
    }
  }
}

void handleLocalAction(LocalAction action) {
  const uint32_t nowMs = millis();
  switch (action) {
    case LocalAction::Lock:
      automaticLockEnabled = false;
      outputs.lockServo();
      console.printCommandResponse("lock", "ok", "locked", nowMs, "manual");
      lastTelemetryMs = nowMs;
      publishTelemetry(nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Unlock:
      automaticLockEnabled = false;
      outputs.unlockServo();
      console.printCommandResponse("unlock", "ok", "unlocked", nowMs,
                                   "manual");
      lastTelemetryMs = nowMs;
      publishTelemetry(nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Query:
      console.printCommandResponse("query", "ok",
                                   outputs.servoLocked() ? "locked"
                                                        : "unlocked",
                                   nowMs,
                                   automaticLockEnabled ? "auto" : "manual");
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Auto:
      automaticLockEnabled = true;
      console.printCommandResponse("auto", "ok", "enabled", nowMs, "auto");
      syncLockToState(stateMachine.state(), nowMs);
      lastTelemetryMs = nowMs;
      publishTelemetry(nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Manual:
      automaticLockEnabled = false;
      console.printCommandResponse("manual", "ok", "disabled", nowMs,
                                   "manual");
      lastTelemetryMs = nowMs;
      publishTelemetry(nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Help:
      console.printHelp();
      break;
    case LocalAction::Net:
      console.printNetworkStatus(
          network.isWifiConfigured(), network.isWifiConnected(),
          network.isMqttConfigured(), network.isMqttConnected(),
          network.ipAddress().c_str(), network.wifiRssi(),
          network.isTimeSynced(), nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Status:
      console.printStatus(snapshot, detection, stateMachine.state(),
                          outputs.servoLocked(), nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Forget:
      settingsStore.clear();
      settings = settingsStore.load();
      rpcHandler.resetDedup();
      network.applySettings(settings);
      lastMqttConnected = false;
      lastTelemetryMs = nowMs;
      console.printCommandResponse("forget", "ok", "credentials_cleared",
                                   nowMs);
      refreshBleStatus(nowMs, true);
      break;
    case LocalAction::Invalid:
      console.printCommandResponse("unknown", "fail", "invalid_command",
                                   nowMs);
      console.printHelp();
      break;
    case LocalAction::None:
      break;
  }
}

void syncLockToState(SpotState state, uint32_t nowMs) {
  if (!automaticLockEnabled) {
    return;
  }
  if (state == SpotState::Occupied && !outputs.servoLocked()) {
    outputs.lockServo();
    Serial.printf(
        "{\"type\":\"event\",\"event\":\"auto_lock\",\"state\":\"%s\","
        "\"lock\":\"locked\",\"uptime_ms\":%lu}\n",
        toString(state), static_cast<unsigned long>(nowMs));
  } else if (state == SpotState::Free && outputs.servoLocked()) {
    outputs.unlockServo();
    Serial.printf(
        "{\"type\":\"event\",\"event\":\"auto_unlock\",\"state\":\"%s\","
        "\"lock\":\"unlocked\",\"uptime_ms\":%lu}\n",
        toString(state), static_cast<unsigned long>(nowMs));
  }
}

void recoverI2cDevices(uint32_t nowMs) {
  if (sensorSettleUntilMs != 0) {
    return;
  }
  if ((sensors.magnetometerHealthy() && sensors.imuHealthy()) ||
      nowMs - lastI2cRecoveryMs < cfg::SENSOR_RECOVERY_INTERVAL_MS) {
    return;
  }

  lastI2cRecoveryMs = nowMs;
  sensors.restartI2CBus();
  sensors.scanI2CBus();

  const bool magnetometerRecovered = sensors.reinitializeMagnetometer();
  const bool imuRecovered = sensors.reinitializeImu();

  if (magnetometerRecovered) {
    detector.startCalibration(nowMs);
    outputs.beep();
    Serial.println(
        "{\"type\":\"event\",\"event\":\"magnetometer_recovered\","
        "\"action\":\"restart_calibration\"}");
  }
  if (imuRecovered) {
    outputs.beep();
    Serial.println(
        "{\"type\":\"event\",\"event\":\"mpu6500_recovered\"}");
  }
  if (magnetometerRecovered || imuRecovered) {
    sensorSettleUntilMs = nowMs + cfg::SENSOR_SETTLE_MS;
    lastSampleMs = nowMs;
  }
}

void applyProvisionedSettings(uint32_t nowMs) {
  DeviceSettings updated = settings;
  if (!bleGateway.takeProvisioning(updated)) {
    return;
  }

  if (updated.wifiSsid.isEmpty()) {
    Serial.println(
        "{\"type\":\"ble\",\"event\":\"apply_rejected\","
        "\"reason\":\"wifi_ssid_missing\"}");
    refreshBleStatus(nowMs, true);
    return;
  }

  settings = updated;
  const bool wifiSaved =
      settingsStore.saveWifi(settings.wifiSsid, settings.wifiPassword);
  bool mqttSaved = true;
  if (!settings.mqttHost.isEmpty()) {
    mqttSaved = settingsStore.saveMqtt(settings.mqttHost, settings.mqttPort,
                                       settings.mqttToken);
  }

  network.applySettings(settings);
  lastMqttConnected = false;
  lastTelemetryMs = nowMs;
  Serial.printf(
      "{\"type\":\"ble\",\"event\":\"provisioning_applied\","
      "\"wifi_saved\":%s,\"mqtt_saved\":%s,"
      "\"wifi_configured\":%s,\"mqtt_configured\":%s}\n",
      boolText(wifiSaved), boolText(mqttSaved),
      boolText(settings.wifiConfigured()),
      boolText(settings.mqttConfigured()));
  refreshBleStatus(nowMs, true);
}

}  // namespace

void setup() {
  console.begin();
  outputs.begin();

  settingsStore.begin();
  settings = settingsStore.load();
  rpcHandler.begin(settingsStore);

  const bool sensorsReady = sensors.begin();
  const uint32_t nowMs = millis();
  stateMachine.begin(nowMs);
  detector.startCalibration(nowMs);
  lastSampleMs = nowMs;
  lastJsonMs = nowMs;
  lastI2cRecoveryMs = nowMs;
  lastTelemetryMs = nowMs;
  lastBleStatusMs = nowMs;
  sensorSettleUntilMs = nowMs + cfg::SENSOR_SETTLE_MS;

  printBootBanner();
  Serial.printf(
      "{\"type\":\"sensor_init\",\"ready\":%s,\"magnetometer\":%s,"
      "\"magnetometer_type\":\"%s\",\"mpu6500\":%s}\n",
      sensorsReady ? "true" : "false",
      sensors.magnetometerHealthy() ? "true" : "false",
      toString(sensors.magnetometerType()),
      sensors.imuHealthy() ? "true" : "false");

  if (cfg::RADIO_ENABLED) {
    bleGateway.begin(bleDeviceName());
    network.begin(settings);
    refreshBleStatus(nowMs, true);
  }
}

void loop() {
  const uint32_t nowMs = millis();

  handleLocalAction(console.poll());
  handleLocalAction(bleGateway.takeAction());
  applyProvisionedSettings(nowMs);
  network.update(nowMs);
  bleGateway.flushPhoneData(nowMs);
  processRpc(nowMs);

  if (sensorSettleUntilMs != 0) {
    if (nowMs >= sensorSettleUntilMs) {
      sensors.scanI2CBus();
      sensorSettleUntilMs = 0;
      lastSampleMs = nowMs;
    }
  }

  if (sensorSettleUntilMs == 0 &&
      nowMs - lastSampleMs >= cfg::SAMPLE_INTERVAL_MS) {
    lastSampleMs = nowMs;
    snapshot = sensors.poll(nowMs);

    const bool allowBaselineUpdate = stateMachine.state() == SpotState::Free;
    detection = detector.update(snapshot, nowMs, allowBaselineUpdate);
    const StateResult stateResult = stateMachine.update(detection, nowMs);

    if (stateResult.changed) {
      if (stateResult.state == SpotState::Occupied) {
        confirmedOccupied = true;
      } else if (stateResult.state == SpotState::Free) {
        confirmedOccupied = false;
      }
      syncLockToState(stateResult.state, nowMs);
      outputs.beep();
      Serial.printf(
          "{\"type\":\"event\",\"event\":\"state_changed\",\"state\":\"%s\","
          "\"uptime_ms\":%lu}\n",
          toString(stateResult.state), static_cast<unsigned long>(nowMs));
      lastTelemetryMs = nowMs;
      publishTelemetry(nowMs);
      refreshBleStatus(nowMs, true);
    }
  }

  recoverI2cDevices(nowMs);
  outputs.update(stateMachine.state(), nowMs);

  const bool mqttConnected = network.isMqttConnected();
  if (mqttConnected && !lastMqttConnected) {
    lastTelemetryMs = nowMs;
    publishTelemetry(nowMs);
  }
  lastMqttConnected = mqttConnected;

  if (nowMs - lastTelemetryMs >= cfg::MQTT_TELEMETRY_INTERVAL_MS) {
    lastTelemetryMs = nowMs;
    publishTelemetry(nowMs);
  }

  const bool stateChangedForOutput = stateMachine.state() != lastPrintedState;
  if (stateChangedForOutput || nowMs - lastJsonMs >= cfg::JSON_INTERVAL_MS) {
    console.printStatus(snapshot, detection, stateMachine.state(),
                        outputs.servoLocked(), nowMs);
    lastPrintedState = stateMachine.state();
    lastJsonMs = nowMs;
    refreshBleStatus(nowMs, stateChangedForOutput);
  }

  if (nowMs - lastBleStatusMs >= cfg::BLE_STATUS_INTERVAL_MS) {
    lastBleStatusMs = nowMs;
    refreshBleStatus(nowMs, false);
  }
}
