#pragma once

// Named "connectivity" to avoid colliding with Arduino's Network.h on
// case-insensitive Windows filesystems.
#include <Arduino.h>
#include <MQTT.h>
#include <WiFi.h>

#include "settings.h"

class ConnectivityManager {
 public:
  void begin(const DeviceSettings& settings);
  void applySettings(const DeviceSettings& settings);
  void update(uint32_t nowMs);

  bool publishTelemetry(const String& payload);
  bool takeRpcMessage(String& topic, String& payload);

  bool isWifiConfigured() const { return settings_.wifiConfigured(); }
  bool isWifiConnected() const { return WiFi.status() == WL_CONNECTED; }
  bool isMqttConfigured() const { return settings_.mqttConfigured(); }
  bool isMqttConnected() const { return mqttConnected_; }
  bool isRpcSubscribed() const { return rpcSubscribed_; }
  bool isTimeSynced() const;
  uint32_t epochSeconds() const;
  String ipAddress() const;
  int32_t wifiRssi() const;
  const DeviceSettings& settings() const { return settings_; }

 private:
  void startWifiAttempt(uint32_t nowMs);
  void connectMqtt(uint32_t nowMs);
  void subscribeRpc(uint32_t nowMs);
  void enqueueRpcMessage(const String& topic, const String& payload);
  String clientId() const;

  DeviceSettings settings_;
  WiFiClient wifiClient_;
  MQTTClient mqttClient_{cfg::MQTT_BUFFER_SIZE};

  uint32_t nextWifiAttemptMs_ = 0;
  uint32_t wifiAttemptStartedMs_ = 0;
  uint32_t nextMqttAttemptMs_ = 0;
  uint32_t mqttBackoffMs_ = cfg::MQTT_RECONNECT_MIN_MS;
  bool wifiAttemptActive_ = false;
  bool ntpConfigured_ = false;
  bool mqttBound_ = false;
  bool mqttConnected_ = false;
  bool rpcSubscribed_ = false;
  uint32_t nextRpcSubscribeMs_ = 0;
  bool lastWifiConnected_ = false;
  bool lastMqttConnected_ = false;
  bool lastTimeSynced_ = false;

  String rpcTopics_[cfg::RPC_RAW_MESSAGE_CAPACITY];
  String rpcPayloads_[cfg::RPC_RAW_MESSAGE_CAPACITY];
  uint8_t rpcHead_ = 0;
  uint8_t rpcCount_ = 0;
};
