#include "rpc_handler.h"

#include <ArduinoJson.h>

#include "config.h"

void RpcHandler::begin(SettingsStore& settingsStore) {
  settingsStore_ = &settingsStore;
  lastStored_ = settingsStore.loadLastRpcResult();
}

void RpcHandler::acceptMessage(const String& topic, const String& payload,
                               uint32_t nowMs) {
  (void)nowMs;
  if (!topic.startsWith(cfg::MQTT_RPC_REQUEST_PREFIX)) {
    return;
  }

  JsonDocument doc;
  const DeserializationError error = deserializeJson(doc, payload);
  if (error) {
    Serial.printf(
        "{\"type\":\"rpc\",\"event\":\"json_error\","
        "\"error\":\"%s\"}\n",
        error.c_str());
    return;
  }

  const String method = doc["method"] | "";
  if (method != "setLock") {
    return;
  }

  const String commandId = doc["params"]["commandId"] | "";
  if (commandId.isEmpty()) {
    Serial.println(
        "{\"type\":\"rpc\",\"event\":\"missing_command_id\"}");
    return;
  }
  if (commandId.length() > cfg::RPC_COMMAND_ID_MAX_LENGTH) {
    Serial.println(
        "{\"type\":\"rpc\",\"event\":\"command_id_too_long\"}");
    return;
  }

  if (commandId == lastStored_.commandId) {
    const String result =
        lastStored_.result.isEmpty() ? "failed" : lastStored_.result;
    const String errorCode =
        lastStored_.result.isEmpty() ? "UNKNOWN_ERROR"
                                     : lastStored_.errorCode;
    queueResult(commandId, result, errorCode,
                errorCode == "SERVO_TIMEOUT");
    Serial.printf(
        "{\"type\":\"rpc\",\"event\":\"duplicate\","
        "\"command_id\":\"%s\",\"result\":\"%s\"}\n",
        commandId.c_str(), result.c_str());
    return;
  }

  if (!doc["params"]["locked"].is<bool>()) {
    queueResult(commandId, "failed", "INVALID_PARAMS", false);
    storeResult(commandId, "failed", "INVALID_PARAMS");
    Serial.printf(
        "{\"type\":\"rpc\",\"event\":\"invalid_params\","
        "\"command_id\":\"%s\"}\n",
        commandId.c_str());
    return;
  }

  const bool locked = doc["params"]["locked"].as<bool>();
  if (commandCount_ >= cfg::RPC_COMMAND_QUEUE_CAPACITY) {
    queueResult(commandId, "failed", "UNKNOWN_ERROR", false);
    storeResult(commandId, "failed", "UNKNOWN_ERROR");
    Serial.printf(
        "{\"type\":\"rpc\",\"event\":\"command_queue_full\","
        "\"command_id\":\"%s\"}\n",
        commandId.c_str());
    return;
  }

  enqueueCommand(commandId, locked);
}

void RpcHandler::enqueueCommand(const String& commandId, bool locked) {
  const uint8_t tail =
      (commandHead_ + commandCount_) % cfg::RPC_COMMAND_QUEUE_CAPACITY;
  commands_[tail].commandId = commandId;
  commands_[tail].locked = locked;
  ++commandCount_;
}

void RpcHandler::update(uint32_t nowMs, OutputController& outputs,
                        bool& automaticLockEnabled) {
  if (executing_) {
    const uint32_t elapsed = nowMs - actionStartedMs_;
    if (elapsed >= cfg::RPC_ACTION_TIMEOUT_MS) {
      queueResult(executingCommandId_, "failed", "SERVO_TIMEOUT", true);
      storeResult(executingCommandId_, "failed", "SERVO_TIMEOUT");
      Serial.printf(
          "{\"type\":\"rpc\",\"event\":\"timeout\","
          "\"command_id\":\"%s\"}\n",
          executingCommandId_.c_str());
      executing_ = false;
      executingCommandId_ = "";
      simulateFailure_ = false;
      return;
    }

    if (elapsed >= cfg::RPC_ACTION_TIME_MS) {
      const bool failed = simulateFailure_;
      const String result = failed ? "failed" : "success";
      const String errorCode = failed ? "SERVO_TIMEOUT" : "";
      queueResult(executingCommandId_, result, errorCode, failed);
      storeResult(executingCommandId_, result, errorCode);
      Serial.printf(
          "{\"type\":\"rpc\",\"event\":\"completed\","
          "\"command_id\":\"%s\",\"result\":\"%s\","
          "\"error_code\":\"%s\"}\n",
          executingCommandId_.c_str(), result.c_str(), errorCode.c_str());
      executing_ = false;
      executingCommandId_ = "";
      simulateFailure_ = false;
    }
    return;
  }

  if (commandCount_ == 0) {
    return;
  }

  const Command command = commands_[commandHead_];
  commands_[commandHead_].commandId = "";
  commandHead_ =
      (commandHead_ + 1) % cfg::RPC_COMMAND_QUEUE_CAPACITY;
  --commandCount_;

  automaticLockEnabled = false;
  enteredManual_ = true;
  executing_ = true;
  executingLocked_ = command.locked;
  executingCommandId_ = command.commandId;
  actionStartedMs_ = nowMs;
  simulateFailure_ = cfg::SIMULATE_RPC_FAILURE;

  if (!simulateFailure_) {
    if (executingLocked_) {
      outputs.lockServo();
    } else {
      outputs.unlockServo();
    }
  }

  Serial.printf(
      "{\"type\":\"rpc\",\"event\":\"executing\","
      "\"command_id\":\"%s\",\"locked\":%s}\n",
      executingCommandId_.c_str(),
      executingLocked_ ? "true" : "false");
}

void RpcHandler::queueResult(const String& commandId, const String& result,
                             const String& errorCode,
                             bool lockStateUnknown) {
  if (resultCount_ >= cfg::RPC_RESULT_QUEUE_CAPACITY) {
    Serial.println(
        "{\"type\":\"rpc\",\"event\":\"result_queue_full\"}");
    return;
  }
  const uint8_t tail =
      (resultHead_ + resultCount_) % cfg::RPC_RESULT_QUEUE_CAPACITY;
  results_[tail].commandId = commandId;
  results_[tail].result = result;
  results_[tail].errorCode = errorCode;
  results_[tail].lockStateUnknown = lockStateUnknown;
  ++resultCount_;
}

void RpcHandler::storeResult(const String& commandId, const String& result,
                             const String& errorCode) {
  lastStored_.commandId = commandId;
  lastStored_.result = result;
  lastStored_.errorCode = errorCode;
  if (settingsStore_ != nullptr) {
    settingsStore_->saveLastRpcResult(commandId, result, errorCode);
  }
}

bool RpcHandler::takeResult(RpcResult& result) {
  if (resultCount_ == 0) {
    return false;
  }
  result = results_[resultHead_];
  results_[resultHead_] = RpcResult{};
  resultHead_ = (resultHead_ + 1) % cfg::RPC_RESULT_QUEUE_CAPACITY;
  --resultCount_;
  return true;
}

bool RpcHandler::takeEnteredManual() {
  const bool entered = enteredManual_;
  enteredManual_ = false;
  return entered;
}

void RpcHandler::resetDedup() {
  lastStored_ = StoredRpcResult{};
}
