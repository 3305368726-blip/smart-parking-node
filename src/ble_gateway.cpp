#include "ble_gateway.h"

#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEServer.h>

#include "config.h"

namespace {

class GatewayServerCallbacks : public BLEServerCallbacks {
 public:
  explicit GatewayServerCallbacks(BleGateway* gateway) : gateway_(gateway) {}

  void onConnect(BLEServer* server) override {
    (void)server;
    gateway_->handleConnect();
  }

  void onDisconnect(BLEServer* server) override {
    (void)server;
    gateway_->handleDisconnect();
    BLEDevice::startAdvertising();
  }

 private:
  BleGateway* gateway_;
};

class GatewayCharacteristicCallbacks : public BLECharacteristicCallbacks {
 public:
  explicit GatewayCharacteristicCallbacks(BleGateway* gateway)
      : gateway_(gateway) {}

  void onWrite(BLECharacteristic* characteristic) override {
    gateway_->handleWrite(characteristic);
  }

 private:
  BleGateway* gateway_;
};

void copyValue(char* destination, size_t destinationSize, const char* value) {
  if (destinationSize == 0) {
    return;
  }
  strlcpy(destination, value == nullptr ? "" : value, destinationSize);
}

}  // namespace

void BleGateway::begin(const String& deviceName) {
  if (!BLEDevice::init(deviceName.c_str())) {
    Serial.println(
        "{\"type\":\"ble_error\",\"reason\":\"init_failed\"}");
    return;
  }
  BLEDevice::setMTU(185);

  server_ = BLEDevice::createServer();
  if (server_ == nullptr) {
    Serial.println(
        "{\"type\":\"ble_error\",\"reason\":\"server_create_failed\"}");
    return;
  }
  server_->setCallbacks(new GatewayServerCallbacks(this));

  BLEService* service = server_->createService(cfg::BLE_SERVICE_UUID);
  BLEService* phoneService =
      server_->createService(cfg::BLE_PHONE_SERVICE_UUID);
  if (service == nullptr || phoneService == nullptr) {
    Serial.println(
        "{\"type\":\"ble_error\",\"reason\":\"service_create_failed\"}");
    return;
  }
  auto* callbacks = new GatewayCharacteristicCallbacks(this);

  ssidCharacteristic_ = service->createCharacteristic(
      cfg::BLE_SSID_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  passwordCharacteristic_ = service->createCharacteristic(
      cfg::BLE_PASSWORD_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  mqttHostCharacteristic_ = service->createCharacteristic(
      cfg::BLE_MQTT_HOST_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  mqttPortCharacteristic_ = service->createCharacteristic(
      cfg::BLE_MQTT_PORT_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  mqttTokenCharacteristic_ = service->createCharacteristic(
      cfg::BLE_MQTT_TOKEN_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  applyCharacteristic_ = service->createCharacteristic(
      cfg::BLE_APPLY_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  commandCharacteristic_ = service->createCharacteristic(
      cfg::BLE_COMMAND_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  statusCharacteristic_ = service->createCharacteristic(
      cfg::BLE_STATUS_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  phoneCharacteristic_ = phoneService->createCharacteristic(
      cfg::BLE_PHONE_CHARACTERISTIC_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE |
          BLECharacteristic::PROPERTY_WRITE_NR |
          BLECharacteristic::PROPERTY_NOTIFY);

  if (ssidCharacteristic_ == nullptr || passwordCharacteristic_ == nullptr ||
      mqttHostCharacteristic_ == nullptr ||
      mqttPortCharacteristic_ == nullptr ||
      mqttTokenCharacteristic_ == nullptr ||
      applyCharacteristic_ == nullptr ||
      commandCharacteristic_ == nullptr ||
      statusCharacteristic_ == nullptr ||
      phoneCharacteristic_ == nullptr) {
    Serial.println(
        "{\"type\":\"ble_error\",\"reason\":\"characteristic_create_failed\"}");
    return;
  }

  ssidCharacteristic_->setCallbacks(callbacks);
  passwordCharacteristic_->setCallbacks(callbacks);
  mqttHostCharacteristic_->setCallbacks(callbacks);
  mqttPortCharacteristic_->setCallbacks(callbacks);
  mqttTokenCharacteristic_->setCallbacks(callbacks);
  applyCharacteristic_->setCallbacks(callbacks);
  commandCharacteristic_->setCallbacks(callbacks);
  phoneCharacteristic_->setCallbacks(callbacks);
  statusCharacteristic_->setValue(
      "{\"t\":\"s\",\"fw\":\"0.4.0\",\"st\":\"boot\",\"lk\":\"locked\","
      "\"md\":\"auto\",\"wc\":0,\"wn\":0,\"mc\":0,\"mn\":0,"
      "\"ip\":\"0.0.0.0\",\"r\":0,\"ntp\":0,\"up\":0}");

  service->start();
  phoneService->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(cfg::BLE_PHONE_SERVICE_UUID);
  advertising->addServiceUUID(cfg::BLE_SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->setName(deviceName);
  BLEDevice::startAdvertising();

  Serial.printf(
      "{\"type\":\"ble_ready\",\"name\":\"%s\",\"service\":\"%s\","
      "\"phone_service\":\"%s\",\"phone_characteristic\":\"%s\"}\n",
      deviceName.c_str(), cfg::BLE_SERVICE_UUID,
      cfg::BLE_PHONE_SERVICE_UUID, cfg::BLE_PHONE_CHARACTERISTIC_UUID);
}

void BleGateway::updateStatus(const String& statusJson, bool force) {
  if (!force && statusJson == lastStatusJson_) {
    return;
  }
  lastStatusJson_ = statusJson;
  if (statusCharacteristic_ == nullptr) {
    return;
  }
  statusCharacteristic_->setValue(statusJson);
  if (clientConnected_) {
    statusCharacteristic_->notify();
  }
}

void BleGateway::updatePhoneData(const String& data) {
  if (data.isEmpty()) {
    return;
  }
  if (!phoneDataPending_) {
    phoneData_ = data;
    phoneDataOffset_ = 0;
    phoneDataPending_ = true;
    nextPhoneChunkMs_ = 0;
  } else {
    nextPhoneData_ = data;
    hasNextPhoneData_ = true;
  }
}

void BleGateway::flushPhoneData(uint32_t nowMs) {
  if (!phoneDataPending_ || !clientConnected_ ||
      phoneCharacteristic_ == nullptr || nowMs < nextPhoneChunkMs_) {
    return;
  }

  const size_t remaining = phoneData_.length() - phoneDataOffset_;
  const size_t chunkLength =
      remaining < cfg::BLE_PHONE_CHUNK_SIZE ? remaining
                                            : cfg::BLE_PHONE_CHUNK_SIZE;
  const String chunk = phoneData_.substring(phoneDataOffset_, chunkLength);
  phoneCharacteristic_->setValue(chunk);
  phoneCharacteristic_->notify();
  phoneDataOffset_ += chunkLength;
  nextPhoneChunkMs_ = nowMs + cfg::BLE_PHONE_CHUNK_INTERVAL_MS;

  if (phoneDataOffset_ >= phoneData_.length()) {
    phoneDataPending_ = false;
    phoneDataOffset_ = 0;
    if (hasNextPhoneData_) {
      phoneData_ = nextPhoneData_;
      nextPhoneData_ = "";
      hasNextPhoneData_ = false;
      phoneDataPending_ = true;
      nextPhoneChunkMs_ = nowMs + cfg::BLE_PHONE_CHUNK_INTERVAL_MS;
    }
  }
}

bool BleGateway::takeProvisioning(DeviceSettings& settings) {
  char ssid[sizeof(pendingSsid_)] = {0};
  char password[sizeof(pendingPassword_)] = {0};
  char mqttHost[sizeof(pendingMqttHost_)] = {0};
  char mqttPort[sizeof(pendingMqttPort_)] = {0};
  char mqttToken[sizeof(pendingMqttToken_)] = {0};
  bool ssidChanged = false;
  bool passwordChanged = false;
  bool mqttHostChanged = false;
  bool mqttPortChanged = false;
  bool mqttTokenChanged = false;
  bool apply = false;

  portENTER_CRITICAL(&mutex_);
  apply = applyPending_;
  if (apply) {
    memcpy(ssid, pendingSsid_, sizeof(ssid));
    memcpy(password, pendingPassword_, sizeof(password));
    memcpy(mqttHost, pendingMqttHost_, sizeof(mqttHost));
    memcpy(mqttPort, pendingMqttPort_, sizeof(mqttPort));
    memcpy(mqttToken, pendingMqttToken_, sizeof(mqttToken));
    ssidChanged = hasSsid_;
    passwordChanged = hasPassword_;
    mqttHostChanged = hasMqttHost_;
    mqttPortChanged = hasMqttPort_;
    mqttTokenChanged = hasMqttToken_;
    hasSsid_ = false;
    hasPassword_ = false;
    hasMqttHost_ = false;
    hasMqttPort_ = false;
    hasMqttToken_ = false;
    applyPending_ = false;
  }
  portEXIT_CRITICAL(&mutex_);

  if (!apply) {
    return false;
  }

  bool changed = false;
  if (ssidChanged) {
    settings.wifiSsid = ssid;
    changed = true;
  }
  if (passwordChanged) {
    settings.wifiPassword = password;
    changed = true;
  }
  if (mqttHostChanged) {
    settings.mqttHost = mqttHost;
    changed = true;
  }
  if (mqttPortChanged) {
    char* end = nullptr;
    const long port = strtol(mqttPort, &end, 10);
    if (end != mqttPort && port > 0 && port <= 65535) {
      settings.mqttPort = static_cast<uint16_t>(port);
      changed = true;
    }
  }
  if (mqttTokenChanged) {
    settings.mqttToken = mqttToken;
    changed = true;
  }
  return changed;
}

LocalAction BleGateway::takeAction() {
  LocalAction action = LocalAction::None;
  portENTER_CRITICAL(&mutex_);
  const uint8_t pending = pendingAction_;
  pendingAction_ = static_cast<uint8_t>(LocalAction::None);
  portEXIT_CRITICAL(&mutex_);
  if (pending != static_cast<uint8_t>(LocalAction::None)) {
    action = static_cast<LocalAction>(pending);
  }
  return action;
}

void BleGateway::handleConnect() {
  clientConnected_ = true;
  nextPhoneChunkMs_ = 0;
  Serial.println(
      "{\"type\":\"ble\",\"event\":\"connected\"}");
}

void BleGateway::handleDisconnect() {
  clientConnected_ = false;
  Serial.println(
      "{\"type\":\"ble\",\"event\":\"disconnected\"}");
}

void BleGateway::handleWrite(BLECharacteristic* characteristic) {
  const String value = characteristic->getValue();

  if (characteristic == ssidCharacteristic_) {
    portENTER_CRITICAL(&mutex_);
    copyValue(pendingSsid_, sizeof(pendingSsid_), value.c_str());
    hasSsid_ = true;
    portEXIT_CRITICAL(&mutex_);
    return;
  }
  if (characteristic == passwordCharacteristic_) {
    portENTER_CRITICAL(&mutex_);
    copyValue(pendingPassword_, sizeof(pendingPassword_), value.c_str());
    hasPassword_ = true;
    portEXIT_CRITICAL(&mutex_);
    return;
  }
  if (characteristic == mqttHostCharacteristic_) {
    portENTER_CRITICAL(&mutex_);
    copyValue(pendingMqttHost_, sizeof(pendingMqttHost_), value.c_str());
    hasMqttHost_ = true;
    portEXIT_CRITICAL(&mutex_);
    return;
  }
  if (characteristic == mqttPortCharacteristic_) {
    portENTER_CRITICAL(&mutex_);
    copyValue(pendingMqttPort_, sizeof(pendingMqttPort_), value.c_str());
    hasMqttPort_ = true;
    portEXIT_CRITICAL(&mutex_);
    return;
  }
  if (characteristic == mqttTokenCharacteristic_) {
    portENTER_CRITICAL(&mutex_);
    copyValue(pendingMqttToken_, sizeof(pendingMqttToken_), value.c_str());
    hasMqttToken_ = true;
    portEXIT_CRITICAL(&mutex_);
    return;
  }
  if (characteristic == applyCharacteristic_) {
    portENTER_CRITICAL(&mutex_);
    applyPending_ = true;
    portEXIT_CRITICAL(&mutex_);
    Serial.println(
        "{\"type\":\"ble\",\"event\":\"apply_requested\"}");
    return;
  }
  if (characteristic == commandCharacteristic_) {
    const LocalAction action = parseAction(value);
    portENTER_CRITICAL(&mutex_);
    pendingAction_ = static_cast<uint8_t>(action);
    portEXIT_CRITICAL(&mutex_);
    return;
  }
  if (characteristic == phoneCharacteristic_) {
    handlePhoneWrite(value);
  }
}

void BleGateway::handlePhoneWrite(const String& value) {
  if (value.isEmpty()) {
    return;
  }

  for (size_t i = 0; i < value.length(); ++i) {
    const char character = value[i];
    if (character == '\r') {
      continue;
    }
    if (character == '\n') {
      processPhoneCommand(phoneCommandBuffer_);
      phoneCommandBuffer_ = "";
      continue;
    }
    if (phoneCommandBuffer_.length() <
        cfg::BLE_PHONE_COMMAND_MAX_LENGTH) {
      phoneCommandBuffer_ += character;
    } else {
      phoneCommandBuffer_ = "";
      Serial.println(
          "{\"type\":\"ble_phone\",\"event\":\"command_too_long\"}");
    }
  }

  String pending = phoneCommandBuffer_;
  pending.trim();
  const LocalAction action = parseAction(pending);
  if (action != LocalAction::Invalid) {
    portENTER_CRITICAL(&mutex_);
    pendingAction_ = static_cast<uint8_t>(action);
    portEXIT_CRITICAL(&mutex_);
    phoneCommandBuffer_ = "";
    return;
  }

  if (pending.startsWith("{") && pending.endsWith("}")) {
    processPhoneCommand(pending);
    phoneCommandBuffer_ = "";
  }
}

void BleGateway::processPhoneCommand(const String& value) {
  String command = value;
  command.trim();
  if (command.isEmpty()) {
    return;
  }

  const LocalAction action = parseAction(command);
  if (action != LocalAction::Invalid) {
    portENTER_CRITICAL(&mutex_);
    pendingAction_ = static_cast<uint8_t>(action);
    portEXIT_CRITICAL(&mutex_);
    return;
  }

  JsonDocument document;
  if (deserializeJson(document, command)) {
    Serial.println(
        "{\"type\":\"ble_phone\",\"event\":\"json_error\"}");
    return;
  }
  const String method = document["method"] | "";
  if (method != "setLock" || !document["params"]["locked"].is<bool>()) {
    Serial.printf(
        "{\"type\":\"ble_phone\",\"event\":\"invalid_command\","
        "\"method\":\"%s\"}\n",
        method.c_str());
    return;
  }

  const bool locked = document["params"]["locked"].as<bool>();
  portENTER_CRITICAL(&mutex_);
  pendingAction_ =
      static_cast<uint8_t>(locked ? LocalAction::Lock : LocalAction::Unlock);
  portEXIT_CRITICAL(&mutex_);
}

LocalAction BleGateway::parseAction(const String& value) const {
  String command = value;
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
  if (command == "status") {
    return LocalAction::Status;
  }
  if (command == "net") {
    return LocalAction::Net;
  }
  if (command == "help") {
    return LocalAction::Help;
  }
  if (command == "forget") {
    return LocalAction::Forget;
  }
  return LocalAction::Invalid;
}
