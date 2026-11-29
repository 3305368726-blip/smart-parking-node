# ThingsBoard 4.2.1.1 RPC 集成说明

适用固件：`v0.4.0`  
平台：ThingsBoard 4.2.1.1、Express 后端、MySQL  
车位节点：`spotCode=A-01`

## 1. 链路

```text
ESP32
→ 2.4GHz WiFi
→ ThingsBoard MQTT 1883
→ Parking Data Processing 规则链
→ Express
→ MySQL
```

控制反向链路：

```text
管理网页
→ Express 生成 commandId
→ ThingsBoard RPC
→ ESP32
→ 舵机
→ ESP32 遥测回报 commandId 和结果
→ Express 更新 user_logs
```

## 2. MQTT 连接

| 参数 | 值 |
|---|---|
| Broker Host | ThingsBoard 所在主机局域网 IP |
| Port | 1883 |
| Username | A-01 设备 Access Token |
| Password | 空 |
| Client ID | `esp32-A-01-<MAC后4位>` |
| Keepalive | 60 秒 |
| MQTT | 3.1.1 |

ESP32 不使用 `localhost`。平台换网络后，需要更新 Broker 局域网 IP。

## 3. Topic

| Topic | 方向 | QoS |
|---|---|---:|
| `v1/devices/me/telemetry` | ESP32 → ThingsBoard | 1 |
| `v1/devices/me/rpc/request/+` | ThingsBoard → ESP32 | 1 |

设备不订阅 response Topic。RPC 结果通过下一条遥测上报。

## 4. 普通遥测

```json
{
  "spotCode": "A-01",
  "occupied": true,
  "lockState": "locked",
  "status": "occupied",
  "candidate": "occupied",
  "confidence": 0.92,
  "calibrating": false,
  "fault": false,
  "fault_reason": "",
  "mag_delta_pct": 32.1,
  "tilt_deg": 0.7,
  "distance_cm": 86.2,
  "ir": true,
  "pir": false,
  "mode": "auto",
  "rssi": -62,
  "fw": "0.4.0",
  "ts": 1760400000,
  "uptime_ms": 42000
}
```

平台必读字段：

| 字段 | 类型 | 说明 |
|---|---|---|
| `spotCode` | string | 固定 `A-01` |
| `occupied` | boolean | 最近确认的占用状态 |
| `lockState` | string | `locked` / `unlocked` / `unknown` |

当前没有电池采样，因此不发送 `battery`。`status`、`fault`、传感器值等字段用于诊断，可被 ThingsBoard 保存或忽略。

手机“蓝牙调试器”的 `FFE0/FFE1` 通道是独立的本地 BLE 数据面，不改变
ThingsBoard MQTT Topic、遥测字段或 RPC 去重语义。手机发送的
`lock/unlock` 同样进入 `manual`，需要发送 `auto` 才恢复自动联动。

`occupied` 只在状态机稳定切换时改变：

- 进入 `occupied` 后变为 `true`。
- `leaving` 期间保持 `true`。
- 确认进入 `free` 后才变为 `false`。
- 标定、检测、故障期间保持最近稳定值。

## 5. RPC 请求

```json
{
  "method": "setLock",
  "params": {
    "locked": true,
    "commandId": "8ce242a3-107a-4020-b500-36a516c039a0"
  }
}
```

处理规则：

1. 只处理 `method=setLock`。
2. `locked` 必须是 boolean。
3. `commandId` 非空，最长 64 字节。
4. 最多排队 2 条 RPC，按到达顺序执行。
5. 每条舵机动作按 1 秒完成时间处理。
6. RPC 会把设备切换到 `manual`，防止占用状态变化覆盖平台指令。
7. 只有本地/BLE 串口 `auto` 才恢复自动联动。

## 6. RPC 成功遥测

```json
{
  "spotCode": "A-01",
  "occupied": true,
  "lockState": "locked",
  "mode": "manual",
  "commandId": "8ce242a3-107a-4020-b500-36a516c039a0",
  "commandResult": "success",
  "fw": "0.4.0",
  "ts": 1760400001
}
```

## 7. RPC 失败遥测

```json
{
  "spotCode": "A-01",
  "occupied": true,
  "lockState": "unknown",
  "mode": "manual",
  "commandId": "8ce242a3-107a-4020-b500-36a516c039a0",
  "commandResult": "failed",
  "errorCode": "SERVO_TIMEOUT",
  "fw": "0.4.0"
}
```

错误码：

| errorCode | 说明 |
|---|---|
| `INVALID_PARAMS` | `locked` 类型错误等参数问题 |
| `SERVO_TIMEOUT` | 动作未在内部超时内完成；失败测试构建也使用此码 |
| `UNKNOWN_ERROR` | 队列满或其他未知错误 |

`SERVO_BLOCKED` 和 `RELAY_FAILED` 目前保留，当前硬件没有舵机位置或电流反馈。

## 8. commandId 去重

- 设备在 NVS 保存最近一次 `commandId`、结果和错误码。
- 相同 `commandId` 再次下发时不重复驱动舵机。
- 设备重新上报上次真实结果，普通状态使用当前 `lockState`。
- 重启后去重仍然有效。
- `forget` 会清除 NVS，同时清除 RPC 去重记录。

## 9. Express/MySQL 字段映射建议

ThingsBoard 规则链或 Express 适配层应至少提取：

| 平台字段 | MySQL 建议 |
|---|---|
| `spotCode` | `spot.code` |
| `occupied` | `spot.current_status` 或 `spot_status_record.status` |
| `lockState` | `command_log.result` / 设备状态字段 |
| `commandId` | `command_log.command_id` |
| `commandResult` | `command_log.result` |
| `errorCode` | `command_log.error` |
| `ts` | `command_log.acked_at` / 时间序列时间 |

`user_logs` 更新时以 `commandId` 为幂等键。

## 10. 本地模拟验收

启动测试 Broker：

```powershell
python tools\mqtt_probe_broker.py
```

Broker 启动后，在终端输入一行 JSON 注入 RPC：

```json
{"topic":"v1/devices/me/rpc/request/1","payload":"{\"method\":\"setLock\",\"params\":{\"locked\":false,\"commandId\":\"test-001\"}}"}
```

Broker 会把消息路由到已订阅设备，并打印设备遥测。

## 11. 验收清单

- [x] 设备启动后发布普通遥测。
- [x] `setLock(true/false)` 执行成功并回传相同 `commandId`。
- [x] RPC 后设备进入 manual。
- [x] 相同 `commandId` 不重复动作并回放真实结果。
- [x] 非法 `locked` 参数返回 `INVALID_PARAMS`。
- [x] 连续两条 RPC 顺序执行。
- [x] 失败测试构建返回 `SERVO_TIMEOUT`。
- [x] MQTT 重连后重新订阅 RPC。
- [x] 重启后 NVS 去重有效。
- [ ] 真实 ThingsBoard 4.2.1.1 平台实收和 Express/MySQL 落库。
