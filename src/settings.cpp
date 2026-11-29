#include "settings.h"

namespace {

constexpr char NVS_NAMESPACE[] = "parking";
constexpr char KEY_WIFI_SSID[] = "wifi.ssid";
constexpr char KEY_WIFI_PASSWORD[] = "wifi.pass";
constexpr char KEY_MQTT_HOST[] = "mqtt.host";
constexpr char KEY_MQTT_PORT[] = "mqtt.port";
constexpr char KEY_MQTT_TOKEN[] = "mqtt.token";
constexpr char KEY_RPC_LAST_ID[] = "rpc.last.id";
constexpr char KEY_RPC_LAST_RESULT[] = "rpc.last.res";
constexpr char KEY_RPC_LAST_ERROR[] = "rpc.last.err";

String readString(Preferences& preferences, const char* key,
                  const char* fallback) {
  return preferences.isKey(key) ? preferences.getString(key, fallback)
                                : String(fallback);
}

}  // namespace

bool SettingsStore::begin() {
  ready_ = preferences_.begin(NVS_NAMESPACE, false);
  return ready_;
}

DeviceSettings SettingsStore::load() {
  DeviceSettings settings;
  settings.wifiSsid = cfg::DEFAULT_WIFI_SSID;
  settings.wifiPassword = cfg::DEFAULT_WIFI_PASSWORD;
  settings.mqttHost = cfg::DEFAULT_MQTT_HOST;
  settings.mqttPort = cfg::DEFAULT_MQTT_PORT;
  settings.mqttToken = cfg::DEFAULT_MQTT_TOKEN;

  if (!ready_) {
    return settings;
  }

  settings.wifiSsid =
      readString(preferences_, KEY_WIFI_SSID, cfg::DEFAULT_WIFI_SSID);
  settings.wifiPassword =
      readString(preferences_, KEY_WIFI_PASSWORD, cfg::DEFAULT_WIFI_PASSWORD);
  settings.mqttHost =
      readString(preferences_, KEY_MQTT_HOST, cfg::DEFAULT_MQTT_HOST);
  settings.mqttPort =
      preferences_.getUShort(KEY_MQTT_PORT, cfg::DEFAULT_MQTT_PORT);
  if (settings.mqttPort == 0) {
    settings.mqttPort = cfg::DEFAULT_MQTT_PORT;
  }
  settings.mqttToken =
      readString(preferences_, KEY_MQTT_TOKEN, cfg::DEFAULT_MQTT_TOKEN);
  return settings;
}

bool SettingsStore::saveWifi(const String& ssid, const String& password) {
  if (!ready_) {
    return false;
  }
  preferences_.putString(KEY_WIFI_SSID, ssid);
  if (password.isEmpty()) {
    preferences_.remove(KEY_WIFI_PASSWORD);
  } else {
    preferences_.putString(KEY_WIFI_PASSWORD, password);
  }
  return preferences_.isKey(KEY_WIFI_SSID) &&
         (password.isEmpty() || preferences_.isKey(KEY_WIFI_PASSWORD));
}

bool SettingsStore::saveMqtt(const String& host, uint16_t port,
                             const String& token) {
  if (!ready_ || host.isEmpty() || port == 0) {
    return false;
  }
  preferences_.putString(KEY_MQTT_HOST, host);
  preferences_.putUShort(KEY_MQTT_PORT, port);
  if (token.isEmpty()) {
    preferences_.remove(KEY_MQTT_TOKEN);
  } else {
    preferences_.putString(KEY_MQTT_TOKEN, token);
  }
  return preferences_.isKey(KEY_MQTT_HOST) &&
         preferences_.isKey(KEY_MQTT_PORT) &&
         (token.isEmpty() || preferences_.isKey(KEY_MQTT_TOKEN));
}

StoredRpcResult SettingsStore::loadLastRpcResult() {
  StoredRpcResult result;
  if (!ready_) {
    return result;
  }
  result.commandId =
      readString(preferences_, KEY_RPC_LAST_ID, "");
  result.result =
      readString(preferences_, KEY_RPC_LAST_RESULT, "");
  result.errorCode =
      readString(preferences_, KEY_RPC_LAST_ERROR, "");
  return result;
}

bool SettingsStore::saveLastRpcResult(const String& commandId,
                                      const String& result,
                                      const String& errorCode) {
  if (!ready_ || commandId.isEmpty() || result.isEmpty()) {
    return false;
  }
  preferences_.putString(KEY_RPC_LAST_ID, commandId);
  preferences_.putString(KEY_RPC_LAST_RESULT, result);
  if (errorCode.isEmpty()) {
    preferences_.remove(KEY_RPC_LAST_ERROR);
  } else {
    preferences_.putString(KEY_RPC_LAST_ERROR, errorCode);
  }
  return preferences_.isKey(KEY_RPC_LAST_ID) &&
         preferences_.isKey(KEY_RPC_LAST_RESULT) &&
         (errorCode.isEmpty() ||
          preferences_.isKey(KEY_RPC_LAST_ERROR));
}

bool SettingsStore::clear() {
  return ready_ && preferences_.clear();
}
