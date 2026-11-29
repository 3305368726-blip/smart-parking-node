# M2 联网与 BLE 配网说明

本文说明 v0.4.0 固件的 WiFi、BLE 配网、手机 BLE 数据转发、MQTT 遥测、ThingsBoard RPC 和串口调试方法。完整 RPC 字段、去重规则和 Express/MySQL 对接见 [ThingsBoard-RPC集成说明.md](ThingsBoard-RPC集成说明.md)，手机端详细操作见 [BLE手机接收与控制说明.md](BLE手机接收与控制说明.md)。

## 1. 手机工具

使用任意通用 BLE 调试 App，例如：

- Android：nRF Connect
- iOS：nRF Connect、LightBlue

设备广播名称为 `Parking-XXXX`，其中 `XXXX` 来自芯片 ID。

Windows 电脑侧联调使用：

- Python：`D:\develop\Python\Python313\python.exe`（已在 PATH）
- BLE 库：`bleak 3.1.0`，安装在该 Python 的 site-packages
- Windows 热点测试：`winrt-Windows.Networking.NetworkOperators` 与 `winrt-Windows.Networking.Connectivity`

## 2. GATT 服务

服务 UUID：

```text
4fafc201-1fb5-459e-8fcc-c5c9c331914b
```

| 特性 | UUID | 属性 | 写入内容 |
|---|---|---|---|
| SSID | `4fafc201-1fb5-459e-8fcc-c5c9c331c202` | WRITE / WRITE_NR | 2.4 GHz WiFi 名称，最长 32 字节 |
| PASSWORD | `4fafc201-1fb5-459e-8fcc-c5c9c331c203` | WRITE / WRITE_NR | WiFi 密码，最长 64 字节 |
| APPLY | `4fafc201-1fb5-459e-8fcc-c5c9c331c204` | WRITE / WRITE_NR | 任意内容，例如 `CONNECT`，用于保存并应用以上配置 |
| COMMAND | `4fafc201-1fb5-459e-8fcc-c5c9c331c205` | WRITE / WRITE_NR | `lock`、`unlock`、`query`、`auto`、`manual`、`status`、`net`、`forget`、`help` |
| STATUS | `4fafc201-1fb5-459e-8fcc-c5c9c331c206` | READ / NOTIFY | 只读 JSON 状态 |
| MQTT_HOST | `4fafc201-1fb5-459e-8fcc-c5c9c331c207` | WRITE / WRITE_NR | ThingsBoard 主机名或 IP，最长 63 字节 |
| MQTT_PORT | `4fafc201-1fb5-459e-8fcc-c5c9c331c208` | WRITE / WRITE_NR | 端口文本，默认 `1883` |
| MQTT_TOKEN | `4fafc201-1fb5-459e-8fcc-c5c9c331c209` | WRITE / WRITE_NR | ThingsBoard 设备访问令牌，最长 64 字节 |

STATUS 通知使用紧凑字段，以保证在常见 BLE MTU 下单包传输：

```json
{"t":"s","fw":"0.4.0","st":"free","lk":"unlocked","md":"auto","wc":1,"wn":1,"mc":1,"mn":1,"ip":"192.168.1.23","r":-62,"ntp":1,"up":42000}
```

| 字段 | 含义 |
|---|---|
| `t` | 固定为 `s`，表示 status |
| `st` / `lk` / `md` | 车位状态 / 锁状态 / auto-manual 模式 |
| `wc` / `wn` | WiFi 已配置 / WiFi 已连接 |
| `mc` / `mn` | MQTT 已配置 / MQTT 已连接 |
| `ip` / `r` | IP 地址 / WiFi RSSI |
| `ntp` / `up` | NTP 是否校时 / uptime 毫秒 |

完整的传感器状态通过串口 `status` 命令或手机 `FFE1` 的 `sensor` JSON
查看；网络详情通过 `net` 命令查看。

### 2.1 “蓝牙调试器”手机通道

用户提供的“蓝牙调试器”1.95 默认使用通用串口 GATT：

| 项目 | UUID | 属性 |
|---|---|---|
| Service | `0000ffe0-0000-1000-8000-00805f9b34fb` | 串口服务 |
| TX/RX | `0000ffe1-0000-1000-8000-00805f9b34fb` | READ / WRITE / WRITE_NR / NOTIFY |

当前固件已在广播中包含 `FFE0`，正常情况下 App 会自动使用默认的
`FFE0/FFE1`，不需要手动寻找 UUID 设置。只有打开“选择BLE透传参数”
窗口时，才确认 Service 为 `FFE0`、TX/RX 都为 `FFE1`；App 通常会自动
订阅 Notify。设备每秒发送一帧传感器 JSON，并按 20 字节、约 100 ms 间隔
分片以兼容默认 MTU 23，避免通用 App UI 队列重复显示分片。手机可向 `FFE1` 写入 `lock`、`unlock`、`auto`、`manual`、
`query`、`status`、`net`、`forget` 或 JSON `setLock`；
`lock/unlock` 会进入 `manual`，`auto` 恢复自动联动。

该通道与 ThingsBoard MQTT 并行工作。WiFi/MQTT 断开时，手机 BLE 仍可
读取传感器并控制舵机。

## 3. nRF Connect 配网步骤

1. 扫描并连接 `Parking-XXXX`。
2. 展开服务 `4fafc201-1fb5-459e-8fcc-c5c9c331914b`。
3. 向 SSID 特性写入 WiFi 名称。
4. 向 PASSWORD 特性写入 WiFi 密码；开放网络可写空值。
5. 向 MQTT_HOST 写入 ThingsBoard 地址。
6. 向 MQTT_PORT 写入 `1883`。
7. 向 MQTT_TOKEN 写入 ThingsBoard 设备访问令牌。
8. 向 APPLY 特性写入 `CONNECT`。
9. 给 STATUS 特性打开 Notify，观察 `wn`（WiFi）、`mn`（MQTT）、`ip`、`r`（RSSI）和 `ntp` 字段。

串口同时会输出 `ble`、`network`、`wifi_connected`、`mqtt_connected` 和 `ntp_synced` JSON 事件。密码和 Token 不会出现在串口日志中。

## 4. BLE 本地调试

向 COMMAND 特性写入以下纯文本命令：

| 命令 | 作用 |
|---|---|
| `lock` | 上锁并进入手动模式 |
| `unlock` | 开锁并进入手动模式 |
| `query` | 查询锁状态和模式 |
| `auto` | 恢复自动联动 |
| `manual` | 关闭自动联动 |
| `status` | 刷新 STATUS JSON |
| `net` | 刷新网络状态并输出串口 JSON |
| `forget` | 清空 NVS 中的 WiFi/MQTT 配置，恢复未配网状态 |
| `help` | 在串口输出命令帮助 |

命令执行结果会体现在 STATUS 通知以及串口 JSON 回执中。

## 5. ThingsBoard 对接

当前固件使用 ThingsBoard MQTT 设备 API：

```text
Host:       BLE 中配置的 MQTT_HOST
Port:       1883（内网演示）
Username:   MQTT_TOKEN
Password:   空
Topic:      v1/devices/me/telemetry
QoS:        1
```

遥测示例：

```json
{
  "spotCode": "A-01",
  "occupied": false,
  "lockState": "unlocked",
  "status": "free",
  "candidate": "free",
  "confidence": 0.95,
  "calibrating": false,
  "fault": false,
  "fault_reason": "",
  "mag_delta_pct": 2.35,
  "tilt_deg": 0.74,
  "distance_cm": 215.4,
  "ir": false,
  "pir": false,
  "lock": "unlocked",
  "mode": "auto",
  "rssi": -62,
  "fw": "0.4.0",
  "ts": 1760400000,
  "uptime_ms": 42000
}
```

上报时机：

- 车位状态变化时立即上报。
- 每 30 秒发送一次心跳遥测。
- MQTT 首次连接成功后立即补发一条当前状态。
- NTP 尚未校时时 `ts` 为 `0`。

ThingsBoard 侧创建 MQTT 设备并复制访问令牌。ESP32 会订阅 `v1/devices/me/rpc/request/+`，只处理 `setLock`；RPC 完成后通过遥测回传 `commandId` 和结果。

## 6. 无 ThingsBoard 时的验证

没有 ThingsBoard 时仍可验证：

- BLE 配网和本地控制。
- WiFi 连接、IP 获取、NTP 校时。
- MQTT 连接失败后的自动重试，不影响 BLE、串口、传感器和舵机。
- 使用临时 Mosquitto 订阅 `v1/devices/me/telemetry` 检查 JSON 载荷；临时工具不要提交到仓库。

## 7. 安全与限制

- 当前 BLE 配网没有绑定、加密和口令保护，仅适合内网演示。
- WiFi 密码、MQTT Token 以明文形式存放在 ESP32 NVS 中。
- 1883 是明文 MQTT；生产环境应启用 TLS 8883 和证书校验。
- ESP32-S3 只支持 2.4 GHz WiFi，不支持 5 GHz。
- BLE 与 WiFi 共用 2.4 GHz 射频，BLE 长连接和 WiFi 高负载可能互相影响；本工程使用低占空比遥测。
- BLE 安全绑定和 MQTT TLS 属于后续阶段；RPC 已实现单向 `setLock`。

## 8. 2026-11-15 实测结果

- COM7 烧录、校验、硬复位成功。
- BLE 名 `Parking-DADC`，广播服务 UUID 正确，RSSI 约 -32 dBm。
- GATT 读取、Notify、COMMAND 写入、`unlock/lock/auto` 均通过。
- SSID/密码/MQTT 参数写入、APPLY、`forget` 和 NVS 重启恢复均通过。
- 错误 WiFi 下 20 秒超时、10 秒重试正常。
- 临时 2.4GHz WPA2 热点连接成功，设备 IP `192.168.137.206`，RSSI -20。
- NTP 校时成功。
- 本地 MQTT Broker 收到 `v1/devices/me/telemetry`，QoS1 PUBLISH/PUBACK 正常。
- 30 秒心跳和 BLE `lock/auto` 后的即时遥测正常。

本地 Broker 测试脚本：

```powershell
python tools\mqtt_probe_broker.py
```

脚本仅用于协议冒烟测试，不支持认证、TLS 或生产消息路由。

## 9. 2026-11-17 v0.4.0 手机 BLE 改造

- 已从 APK 确认“蓝牙调试器”1.95 默认服务为 `FFE0`、TX/RX 为 `FFE1`。
- 固件新增 `FFE0/FFE1` 串口通道，原有自定义配网服务保留。
- `FFE1` 每秒发送完整传感器 JSON，按 20 字节、约 100 ms 间隔分片，最后一片带换行。
- `FFE1` 支持 `lock/unlock/auto/manual/query/status/net/forget/help`
  和 JSON `setLock`。
- 正式构建与 `-Wall -Wextra` 构建通过；v0.4.0 已烧录 COM7。
- Windows 中心端扫描能发现 `Parking-DADC`，但 WinRT 连接接口曾返回
  `BleakDeviceNotFoundError`；需要用手机 App 实连做最终 GATT 验收。
- 当前 QMC5883P 仍出现 `0x2C → 0x0C` 掉线，手机通道验收可在
  `fault` 状态下完成，真实占用检测仍受硬件问题影响。
