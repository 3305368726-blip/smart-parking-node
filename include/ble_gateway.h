#pragma once

#include <Arduino.h>
#include <BLECharacteristic.h>

#include "console.h"
#include "settings.h"

class BLEServer;

class BleGateway {
 public:
  void begin(const String& deviceName);
  void updateStatus(const String& statusJson, bool force = false);
  void updatePhoneData(const String& data);
  void flushPhoneData(uint32_t nowMs);

  bool takeProvisioning(DeviceSettings& settings);
  LocalAction takeAction();
  bool clientConnected() const { return clientConnected_; }

  void handleWrite(BLECharacteristic* characteristic);
  void handleConnect();
  void handleDisconnect();

 private:
  LocalAction parseAction(const String& value) const;
  void handlePhoneWrite(const String& value);
  void processPhoneCommand(const String& value);

  BLEServer* server_ = nullptr;
  BLECharacteristic* ssidCharacteristic_ = nullptr;
  BLECharacteristic* passwordCharacteristic_ = nullptr;
  BLECharacteristic* applyCharacteristic_ = nullptr;
  BLECharacteristic* commandCharacteristic_ = nullptr;
  BLECharacteristic* statusCharacteristic_ = nullptr;
  BLECharacteristic* mqttHostCharacteristic_ = nullptr;
  BLECharacteristic* mqttPortCharacteristic_ = nullptr;
  BLECharacteristic* mqttTokenCharacteristic_ = nullptr;
  BLECharacteristic* phoneCharacteristic_ = nullptr;

  String lastStatusJson_;
  String phoneData_;
  String nextPhoneData_;
  String phoneCommandBuffer_;
  size_t phoneDataOffset_ = 0;
  volatile bool clientConnected_ = false;
  portMUX_TYPE mutex_ = portMUX_INITIALIZER_UNLOCKED;

  char pendingSsid_[33] = {0};
  char pendingPassword_[65] = {0};
  char pendingMqttHost_[64] = {0};
  char pendingMqttPort_[8] = {0};
  char pendingMqttToken_[65] = {0};
  bool hasSsid_ = false;
  bool hasPassword_ = false;
  bool hasMqttHost_ = false;
  bool hasMqttPort_ = false;
  bool hasMqttToken_ = false;
  bool applyPending_ = false;
  bool phoneDataPending_ = false;
  bool hasNextPhoneData_ = false;
  uint32_t nextPhoneChunkMs_ = 0;
  volatile uint8_t pendingAction_ = static_cast<uint8_t>(LocalAction::None);
};
