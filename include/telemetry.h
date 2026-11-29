#pragma once

#include <Arduino.h>

#include "connectivity.h"
#include "parking_types.h"
#include "rpc_handler.h"

String buildTelemetryJson(const SensorSnapshot& snapshot,
                          const DetectionResult& detection, SpotState state,
                          bool occupied, bool servoLocked,
                          bool automaticLockEnabled,
                          const ConnectivityManager& network, uint32_t nowMs,
                          const char* firmwareVersion,
                          const RpcResult* rpcResult = nullptr);

String buildBleStatusJson(SpotState state, bool servoLocked,
                          bool automaticLockEnabled,
                          const ConnectivityManager& network, uint32_t nowMs,
                          const char* firmwareVersion);

String buildBlePhoneTelemetryJson(
    const SensorSnapshot& snapshot, const DetectionResult& detection,
    SpotState state, bool occupied, bool servoLocked,
    bool automaticLockEnabled, const ConnectivityManager& network,
    uint32_t nowMs, const char* firmwareVersion,
    const RpcResult* rpcResult = nullptr);
