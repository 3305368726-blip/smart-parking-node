#pragma once

#include <Arduino.h>

#include "outputs.h"
#include "settings.h"

struct RpcResult {
  String commandId;
  String result;
  String errorCode;
  bool lockStateUnknown = false;
};

class RpcHandler {
 public:
  void begin(SettingsStore& settingsStore);
  void acceptMessage(const String& topic, const String& payload,
                     uint32_t nowMs);
  void update(uint32_t nowMs, OutputController& outputs,
              bool& automaticLockEnabled);

  bool takeResult(RpcResult& result);
  bool takeEnteredManual();
  void resetDedup();

 private:
  struct Command {
    String commandId;
    bool locked = false;
  };

  void enqueueCommand(const String& commandId, bool locked);
  void queueResult(const String& commandId, const String& result,
                   const String& errorCode, bool lockStateUnknown);
  void storeResult(const String& commandId, const String& result,
                   const String& errorCode);

  SettingsStore* settingsStore_ = nullptr;
  StoredRpcResult lastStored_;

  Command commands_[cfg::RPC_COMMAND_QUEUE_CAPACITY];
  uint8_t commandHead_ = 0;
  uint8_t commandCount_ = 0;

  RpcResult results_[cfg::RPC_RESULT_QUEUE_CAPACITY];
  uint8_t resultHead_ = 0;
  uint8_t resultCount_ = 0;

  bool executing_ = false;
  bool executingLocked_ = false;
  bool simulateFailure_ = false;
  bool enteredManual_ = false;
  uint32_t actionStartedMs_ = 0;
  String executingCommandId_;
};
