#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "config.h"

struct DeviceSettings {
  String wifiSsid;
  String wifiPassword;
  String mqttHost;
  uint16_t mqttPort = cfg::DEFAULT_MQTT_PORT;
  String mqttToken;

  bool wifiConfigured() const { return !wifiSsid.isEmpty(); }
  bool mqttConfigured() const {
    return !mqttHost.isEmpty() && !mqttToken.isEmpty();
  }
};

struct StoredRpcResult {
  String commandId;
  String result;
  String errorCode;
};

class SettingsStore {
 public:
  bool begin();
  DeviceSettings load();

  bool saveWifi(const String& ssid, const String& password);
  bool saveMqtt(const String& host, uint16_t port, const String& token);
  StoredRpcResult loadLastRpcResult();
  bool saveLastRpcResult(const String& commandId, const String& result,
                         const String& errorCode);
  bool clear();

 private:
  Preferences preferences_;
  bool ready_ = false;
};
