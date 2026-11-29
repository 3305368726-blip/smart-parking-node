#include "connectivity.h"

#include <time.h>

#include "config.h"

namespace {

constexpr char TELEMETRY_TOPIC[] = "v1/devices/me/telemetry";

}  // namespace

void ConnectivityManager::begin(const DeviceSettings& settings) {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  wifiClient_.setTimeout(cfg::MQTT_SOCKET_TIMEOUT_MS);
  mqttClient_.onMessage(
      [this](String& topic, String& payload) {
        enqueueRpcMessage(topic, payload);
      });
  applySettings(settings);
}

void ConnectivityManager::applySettings(const DeviceSettings& settings) {
  mqttClient_.disconnect();
  WiFi.disconnect();
  settings_ = settings;

  nextWifiAttemptMs_ = 0;
  wifiAttemptStartedMs_ = 0;
  nextMqttAttemptMs_ = 0;
  mqttBackoffMs_ = cfg::MQTT_RECONNECT_MIN_MS;
  wifiAttemptActive_ = false;
  ntpConfigured_ = false;
  mqttBound_ = false;
  mqttConnected_ = false;
  rpcSubscribed_ = false;
  nextRpcSubscribeMs_ = 0;
  lastWifiConnected_ = false;
  lastMqttConnected_ = false;
  lastTimeSynced_ = false;
}

void ConnectivityManager::startWifiAttempt(uint32_t nowMs) {
  if (!wifiAttemptActive_ && nowMs >= nextWifiAttemptMs_) {
    WiFi.begin(settings_.wifiSsid.c_str(), settings_.wifiPassword.c_str());
    wifiAttemptActive_ = true;
    wifiAttemptStartedMs_ = nowMs;
    Serial.printf(
        "{\"type\":\"network\",\"event\":\"wifi_connecting\","
        "\"ssid\":\"%s\",\"uptime_ms\":%lu}\n",
        settings_.wifiSsid.c_str(), static_cast<unsigned long>(nowMs));
    return;
  }

  if (wifiAttemptActive_ &&
      nowMs - wifiAttemptStartedMs_ >= cfg::WIFI_CONNECT_TIMEOUT_MS) {
    WiFi.disconnect();
    wifiAttemptActive_ = false;
    nextWifiAttemptMs_ = nowMs + cfg::WIFI_RETRY_INTERVAL_MS;
    Serial.printf(
        "{\"type\":\"network\",\"event\":\"wifi_timeout\","
        "\"retry_ms\":%lu}\n",
        static_cast<unsigned long>(cfg::WIFI_RETRY_INTERVAL_MS));
  }
}

void ConnectivityManager::connectMqtt(uint32_t nowMs) {
  if (!mqttBound_) {
    mqttClient_.begin(settings_.mqttHost.c_str(), settings_.mqttPort,
                      wifiClient_);
    mqttClient_.setKeepAlive(cfg::MQTT_KEEPALIVE_SECONDS);
    mqttClient_.setTimeout(cfg::MQTT_SOCKET_TIMEOUT_MS);
    mqttBound_ = true;
  }

  const String id = clientId();
  const bool connected =
      mqttClient_.connect(id.c_str(), settings_.mqttToken.c_str(), "");
  if (connected) {
    mqttConnected_ = true;
    rpcSubscribed_ = false;
    nextRpcSubscribeMs_ = nowMs;
    mqttBackoffMs_ = cfg::MQTT_RECONNECT_MIN_MS;
    nextMqttAttemptMs_ = nowMs;
    Serial.printf(
        "{\"type\":\"network\",\"event\":\"mqtt_connected\","
        "\"host\":\"%s\",\"port\":%u,\"uptime_ms\":%lu}\n",
        settings_.mqttHost.c_str(), settings_.mqttPort,
        static_cast<unsigned long>(nowMs));
    return;
  }

  nextMqttAttemptMs_ = nowMs + mqttBackoffMs_;
  wifiClient_.stop();
  mqttConnected_ = false;
  Serial.printf(
      "{\"type\":\"network\",\"event\":\"mqtt_connect_failed\","
      "\"retry_ms\":%lu,\"uptime_ms\":%lu}\n",
      static_cast<unsigned long>(mqttBackoffMs_),
      static_cast<unsigned long>(nowMs));
  mqttBackoffMs_ *= 2;
  if (mqttBackoffMs_ > cfg::MQTT_RECONNECT_MAX_MS) {
    mqttBackoffMs_ = cfg::MQTT_RECONNECT_MAX_MS;
  }
}

void ConnectivityManager::update(uint32_t nowMs) {
  const bool wifiConnected = isWifiConnected();

  if (wifiConnected) {
    wifiAttemptActive_ = false;
    if (!ntpConfigured_) {
      configTzTime(cfg::TIMEZONE, cfg::NTP_SERVER_PRIMARY,
                   cfg::NTP_SERVER_SECONDARY);
      ntpConfigured_ = true;
      Serial.println(
          "{\"type\":\"network\",\"event\":\"ntp_started\"}");
    }

    if (!mqttClient_.connected() && settings_.mqttConfigured() &&
        nowMs >= nextMqttAttemptMs_) {
      connectMqtt(nowMs);
    }
    if (mqttClient_.connected()) {
      mqttClient_.loop();
      subscribeRpc(nowMs);
    }
  } else if (settings_.wifiConfigured()) {
    startWifiAttempt(nowMs);
  }

  if (wifiConnected != lastWifiConnected_) {
    lastWifiConnected_ = wifiConnected;
    if (wifiConnected) {
      Serial.printf(
          "{\"type\":\"network\",\"event\":\"wifi_connected\","
          "\"ip\":\"%s\",\"rssi\":%ld,\"uptime_ms\":%lu}\n",
          ipAddress().c_str(), static_cast<long>(wifiRssi()),
          static_cast<unsigned long>(nowMs));
    } else {
      mqttClient_.disconnect();
      mqttConnected_ = false;
      mqttBound_ = false;
      rpcSubscribed_ = false;
      Serial.printf(
          "{\"type\":\"network\",\"event\":\"wifi_disconnected\","
          "\"uptime_ms\":%lu}\n",
          static_cast<unsigned long>(nowMs));
    }
  }

  mqttConnected_ = mqttClient_.connected();
  const bool mqttConnected = mqttConnected_;
  if (mqttConnected != lastMqttConnected_) {
    lastMqttConnected_ = mqttConnected;
    if (!mqttConnected) {
      rpcSubscribed_ = false;
      nextMqttAttemptMs_ = nowMs + mqttBackoffMs_;
      Serial.printf(
          "{\"type\":\"network\",\"event\":\"mqtt_disconnected\","
          "\"retry_ms\":%lu,\"uptime_ms\":%lu}\n",
          static_cast<unsigned long>(mqttBackoffMs_),
          static_cast<unsigned long>(nowMs));
    }
  }

  const bool timeSynced = isTimeSynced();
  if (timeSynced != lastTimeSynced_) {
    lastTimeSynced_ = timeSynced;
    if (timeSynced) {
      Serial.printf(
          "{\"type\":\"network\",\"event\":\"ntp_synced\","
          "\"ts\":%lu,\"uptime_ms\":%lu}\n",
          static_cast<unsigned long>(epochSeconds()),
          static_cast<unsigned long>(nowMs));
    }
  }
}

void ConnectivityManager::subscribeRpc(uint32_t nowMs) {
  if (!mqttClient_.connected() || rpcSubscribed_ ||
      nowMs < nextRpcSubscribeMs_) {
    return;
  }

  if (mqttClient_.subscribe(cfg::MQTT_RPC_REQUEST_TOPIC, 1)) {
    rpcSubscribed_ = true;
    Serial.printf(
        "{\"type\":\"network\",\"event\":\"rpc_subscribed\","
        "\"topic\":\"%s\",\"uptime_ms\":%lu}\n",
        cfg::MQTT_RPC_REQUEST_TOPIC,
        static_cast<unsigned long>(nowMs));
  } else {
    nextRpcSubscribeMs_ = nowMs + cfg::RPC_SUBSCRIBE_RETRY_MS;
    Serial.printf(
        "{\"type\":\"network\",\"event\":\"rpc_subscribe_failed\","
        "\"retry_ms\":%lu,\"uptime_ms\":%lu}\n",
        static_cast<unsigned long>(cfg::RPC_SUBSCRIBE_RETRY_MS),
        static_cast<unsigned long>(nowMs));
  }
}

void ConnectivityManager::enqueueRpcMessage(const String& topic,
                                            const String& payload) {
  if (!topic.startsWith(cfg::MQTT_RPC_REQUEST_PREFIX)) {
    return;
  }
  if (payload.length() > cfg::RPC_PAYLOAD_MAX_LENGTH) {
    Serial.println(
        "{\"type\":\"rpc\",\"event\":\"payload_too_large\"}");
    return;
  }
  if (rpcCount_ >= cfg::RPC_RAW_MESSAGE_CAPACITY) {
    Serial.println(
        "{\"type\":\"rpc\",\"event\":\"queue_full\"}");
    return;
  }

  const uint8_t tail =
      (rpcHead_ + rpcCount_) % cfg::RPC_RAW_MESSAGE_CAPACITY;
  rpcTopics_[tail] = topic;
  rpcPayloads_[tail] = payload;
  ++rpcCount_;
}

bool ConnectivityManager::takeRpcMessage(String& topic, String& payload) {
  if (rpcCount_ == 0) {
    return false;
  }
  topic = rpcTopics_[rpcHead_];
  payload = rpcPayloads_[rpcHead_];
  rpcTopics_[rpcHead_] = "";
  rpcPayloads_[rpcHead_] = "";
  rpcHead_ = (rpcHead_ + 1) % cfg::RPC_RAW_MESSAGE_CAPACITY;
  --rpcCount_;
  return true;
}

bool ConnectivityManager::publishTelemetry(const String& payload) {
  if (!mqttClient_.connected()) {
    return false;
  }
  const bool published =
      mqttClient_.publish(TELEMETRY_TOPIC, payload, false, 1);
  if (!published) {
    Serial.println(
        "{\"type\":\"network\",\"event\":\"publish_failed\"}");
  }
  return published;
}

bool ConnectivityManager::isTimeSynced() const {
  return time(nullptr) > 1700000000;
}

uint32_t ConnectivityManager::epochSeconds() const {
  return static_cast<uint32_t>(time(nullptr));
}

String ConnectivityManager::ipAddress() const {
  return isWifiConnected() ? WiFi.localIP().toString() : String("0.0.0.0");
}

int32_t ConnectivityManager::wifiRssi() const {
  return isWifiConnected() ? WiFi.RSSI() : 0;
}

String ConnectivityManager::clientId() const {
  char buffer[28] = {0};
  const uint64_t chipId = ESP.getEfuseMac();
  snprintf(buffer, sizeof(buffer), "esp32-%s-%04X", cfg::SPOT_CODE,
           static_cast<uint16_t>(chipId & 0xFFFFU));
  return String(buffer);
}
