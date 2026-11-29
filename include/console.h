#pragma once

#include <Arduino.h>

#include "parking_types.h"

enum class LocalAction : uint8_t {
  None,
  Lock,
  Unlock,
  Query,
  Auto,
  Manual,
  Help,
  Net,
  Status,
  Forget,
  Invalid,
};

class SerialConsole {
 public:
  void begin();
  LocalAction poll();

  void printStatus(const SensorSnapshot& snapshot,
                   const DetectionResult& detection, SpotState state,
                   bool servoLocked, uint32_t nowMs);
  void printCommandResponse(const char* action, const char* result,
                            const char* detail, uint32_t nowMs,
                            const char* mode = nullptr);
  void printNetworkStatus(bool wifiConfigured, bool wifiConnected,
                          bool mqttConfigured, bool mqttConnected,
                          const char* ipAddress, int32_t rssi,
                          bool timeSynced, uint32_t nowMs);
  void printHelp();

 private:
  LocalAction parseCommand(String command);

  String lineBuffer_;
};

