# BLE 手机接收与控制说明

本文对应 v0.4.0。手机端使用用户提供的“蓝牙调试器”APK，包名为
`xnj.lazydog.btcontroller`，版本信息为 `1.95`。该 App 是通用 BLE
调试工具，不是本项目的定制手机端。

## 1. App 默认 GATT 配置

APK 反编译确认其默认 UUID 为：

| 项目 | UUID | 属性 |
|---|---|---|
| Service | `0000ffe0-0000-1000-8000-00805f9b34fb` | 自定义串口服务 |
| TX/RX Characteristic | `0000ffe1-0000-1000-8000-00805f9b34fb` | READ / WRITE / WRITE_NR / NOTIFY |

App 的接收和发送默认都指向同一个 `FFE1` 特性。当前固件已经在广播中
携带 `FFE0`，因此正常连接通常**不需要手动填写 UUID**；如果首次连接
弹出标题为“选择BLE透传参数”的窗口，再按以下控件填写：

| App 控件 | 填写的 UUID |
|---|---|
| 透传服务 UUID | `0000ffe0-0000-1000-8000-00805f9b34fb` |
| 透传TX特征的UUID（模块→手机方向） | `0000ffe1-0000-1000-8000-00805f9b34fb` |
| 透传RX特征的UUID（手机→模块方向） | `0000ffe1-0000-1000-8000-00805f9b34fb` |

该 App 通常会在服务发现后自动订阅 `FFE1`，不需要另外寻找 Notify
开关；如果界面显示通知开关，再将其打开。

设备的 BLE 广播名仍为 `Parking-XXXX`。原有自定义配网服务
`4fafc201-1fb5-459e-8fcc-c5c9c331914b` 继续保留，可与“蓝牙调试器”并存。

## 2. 手机接收传感器数据

连接后打开 `FFE1` 的 Notify。设备每秒发送一帧以换行结束的 JSON，
例如：

```json
{"t":"sensor","spotCode":"A-01","occupied":true,"lockState":"locked","status":"occupied","candidate":"occupied","confidence":0.92,"calibrating":false,"fault":false,"fault_reason":"","mag_raw":{"x":123,"y":-456,"z":789},"mag_gauss":{"x":0.113,"y":-0.418,"z":0.724},"mag_delta_pct":32.10,"accel_g":{"x":0.012,"y":-0.008,"z":1.002},"gyro_dps":{"x":0.15,"y":-0.08,"z":0.02},"tilt_deg":0.70,"distance_cm":86.20,"ir":true,"pir":false,"mode":"manual","rssi":-62,"fw":"0.4.0","ts":1760400000,"uptime_ms":42000}
```

为兼容没有主动协商 MTU 的通用 App，固件把 JSON 分成 `20` 字节通知，
间隔约 `100 ms`，最后一片包含 `\n`。100 ms 是给 App 的 UI 线程留出
处理时间，避免通知过快导致同一分片被重复显示。App 的接收区应按原始文本显示；
如果 App 将每次通知分成多行，把同一帧的连续片段合并即可。完整
JSON 也会在状态变化、本地命令和 RPC 完成后尽快刷新。

`distance_cm` 在超声波读取失败时为 JSON `null`。当前没有电池采样，
因此不会发送 `battery`。

## 3. 手机控制舵机

向 `FFE1` 写入以下纯文本命令，不要求以换行结尾：

| 命令 | 作用 | 模式变化 |
|---|---|---|
| `lock` | 舵机转到锁定位 | 进入 `manual` |
| `unlock` | 舵机转到开锁位 | 进入 `manual` |
| `auto` | 恢复自动联动，并按当前车位状态同步舵机 | 进入 `auto` |
| `manual` | 关闭自动联动 | 进入 `manual` |
| `query` | 返回当前锁状态和模式 | 不变 |
| `status` | 刷新传感器状态 | 不变 |
| `net` | 输出网络状态 | 不变 |
| `help` | 输出帮助 | 不变 |
| `forget` | 清空 WiFi/MQTT 配置 | 不变 |

控制命令只由主循环执行，BLE 回调不会直接驱动舵机。手机发出
`lock/unlock` 后，应看到后续 `lockState` 和 `mode` 更新。

为兼容后续手机端升级，`FFE1` 也接受 JSON：

```json
{"method":"setLock","params":{"locked":true,"commandId":"phone-001"}}
```

BLE 直连场景不要求 `commandId`，当前不通过 BLE 发送 ThingsBoard
RPC response。`locked` 必须是布尔值；JSON 会映射到同一套
`lock/unlock` 舵机动作。

## 4. 数据与安全边界

- 手机 BLE 通道只用于本地调试和演示，不替代 ThingsBoard MQTT。
- 当前没有 BLE 绑定、加密和口令保护，附近设备可以尝试连接。
- BLE 与 WiFi 共用 2.4 GHz 射频，手机长连接可能影响 WiFi 实时性。
- BLE 分片是应用层文本协议，不是新的二进制帧协议。
- 舵机没有位置反馈；动作按 1 秒时间窗口判定成功，不能证明机械锁舌已到位。

## 5. 自动化验收

Windows 端脚本：

```powershell
D:\develop\Python\Python313\python.exe tools\test_ble_debugger_app.py
```

脚本会扫描 `Parking-*`，检查 `FFE0/FFE1`，等待传感器 JSON，然后依次
发送 `unlock/lock/auto`。Windows BLE 中心接口偶发出现
`BleakDeviceNotFoundError` 时，优先用手机 App 直接连接验证；该错误
来自 Windows WinRT 设备缓存/连接接口，不等同于 ESP32 GATT 服务缺失。

如果手机显示内容出现重复片段，先确认固件为 v0.4.0 且等待 100 ms
分片发送完成；仍异常时应停止使用该 App 的“聊天/原始字节”模式，
改用文本接收模式或 nRF Connect 做协议验收。

