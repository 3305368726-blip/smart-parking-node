# 智能停车单节点固件

项目主页：<https://github.com/3305368726-blip/smart-parking-node>

本工程实现智能停车系统的单节点原型。节点使用一块 ESP32-S3 N16R8，根据地磁变化，结合 HC-SR04 超声波和红外避障结果判断车位空闲或占用，并用红黄绿 LED、有源低电平蜂鸣器和 SG90 舵机提供本地反馈。磁力计支持 HMC5883L 和 QMC5883P 自动识别，现场模块实测为 QMC5883P。

v0.4.0 在 v0.3.0 RPC 基础上增加手机 BLE 数据通道：兼容“蓝牙调试器”默认的 `FFE0/FFE1` 通用串口服务，每秒转发传感器 JSON，并接受手机 `lock/unlock/auto/manual/query/status` 控制。原有 JSON 配网服务和 ThingsBoard RPC 保持可用。新增 Windows MQTT 上位机，可连接本地 Broker 并通过“开锁/关锁”按钮发送 `setLock`。

## 项目目标

- 自动识别并采集 HMC5883L 或 QMC5883P 三轴磁场，建立空闲基线。
- 采集 MPU6500 加速度、角速度和相对倾角。
- 采集 HC-SR04 距离、红外避障和 HC-SR501 人体红外状态。
- 使用地磁为主、超声波和红外辅助的多传感器表决。
- 实现 `free → detecting → occupied → leaving → free` 状态机。
- 每次状态变化在串口输出 JSON，并以 1 秒周期输出完整状态。
- 默认自动联动：`occupied` 上锁、`free` 开锁。
- 通过串口 `lock`、`unlock`、`manual`、`auto`、`query` 控制或切换 SG90 模式。
- 通过 BLE 自定义 GATT 服务配置 WiFi 和 ThingsBoard 参数。
- 通过 BLE 查询状态并执行 `lock/unlock/query/auto/manual`。
- 通过手机“蓝牙调试器”`FFE0/FFE1` 接收完整传感器 JSON 并控制舵机。
- 通过 Windows MQTT 上位机连接本地 Broker，点击“开锁/关锁”发送 `setLock`，并订阅遥测显示结果。
- WiFi 连接成功后使用 NTP 校时，并把状态与遥测发布到 ThingsBoard MQTT。
- 接收 ThingsBoard `setLock` RPC，控制舵机并回报 `commandId`、`commandResult` 和错误码。
- 使用 NVS 保存最近 `commandId`，网络重试或设备重启后不重复执行同一指令。
- WiFi 或 MQTT 异常时继续保留 BLE、串口、传感器、LED 和舵机本地功能。

## 硬件

| 器件 | 型号/规格 | 数量 | 接口 |
|---|---|---:|---|
| 主控 | ESP32-S3 N16R8，16 MB Flash，8 MB PSRAM | 1 | USB/UART |
| 地磁传感器 | GY-273 HMC5883L 模块；当前实物芯片响应 QMC5883P | 1 | I2C |
| 六轴传感器 | MPU6500，`WHO_AM_I=0x70` | 1 | I2C；AD0 接 GND |
| 超声波模块 | HC-SR04 | 1 | GPIO + 5V Echo 分压 |
| 红外避障模块 | YL-62 / LM393 | 1 | GPIO；OUT 低电平有效 |
| 人体红外模块 | HC-SR501 | 1，可选 | GPIO |
| 车位锁 | SG90 舵机 | 1 | 50 Hz PWM |
| 蜂鸣器 | 有源、低电平触发 | 1 | GPIO |
| 指示灯 | 红、黄、绿 LED 模块 | 1 | 3 路 GPIO |
| 供电 | USB/MB102 为控制部分供电 | 1 | 5V/3.3V |
| 舵机电源 | 独立 5V/2A，建议独立适配器 | 1 | 与主控共地 |

接线细节见 [docs/wiring.md](docs/wiring.md)。

HMC5883L 的完整寄存器表和当前实物差异见 [docs/HMC5883L-registers.md](docs/HMC5883L-registers.md)。

当前 M1 的完整功能和运行流程见 [docs/M1功能与运行逻辑.md](docs/M1功能与运行逻辑.md)。

现场演示步骤和串口回执见 [docs/现场演示串口调试说明.md](docs/现场演示串口调试说明.md)。

M2 的 BLE GATT、nRF Connect 配网步骤和 ThingsBoard 遥测格式见 [docs/M2联网与BLE配网说明.md](docs/M2联网与BLE配网说明.md)。

ThingsBoard 4.2.1.1 RPC、字段映射和 Express/MySQL 对接见 [docs/ThingsBoard-RPC集成说明.md](docs/ThingsBoard-RPC集成说明.md)。

“蓝牙调试器”手机端 UUID、传感器 JSON、控制命令和分片规则见 [docs/BLE手机接收与控制说明.md](docs/BLE手机接收与控制说明.md)。

## 引脚分配

| GPIO | 功能 | 说明 |
|---|---|---|
| GPIO8 | I2C SDA | 磁力计和 MPU6500 共用 |
| GPIO9 | I2C SCL | 50 kHz |
| GPIO4 | HC-SR04 Trig | 3.3V 输出 |
| GPIO5 | HC-SR04 Echo | 必须先分压到约 3.3V |
| GPIO6 | YL-62 输入 | 低电平表示检测到反射目标 |
| GPIO7 | HC-SR501 输入 | 默认高电平表示检测到人体 |
| GPIO10 | SG90 PWM | 50 Hz |
| GPIO11 | 有源蜂鸣器 | 低电平响 |
| GPIO12 | 红灯 | 有效电平可配置 |
| GPIO13 | 黄灯 | 有效电平可配置 |
| GPIO14 | 绿灯 | 有效电平可配置 |
| GPIO48 | 板载 WS2812 | 启动时主动发送全黑颜色，确保熄灭 |

GPIO26–GPIO37 与 N16R8 的 Flash/PSRAM 相关，不用于外设。GPIO43/GPIO44 保留给 UART0 调试。GPIO0、GPIO19、GPIO20、GPIO45、GPIO46 保留给启动和 USB 功能。

MPU6500 的 `AD0` 必须接 GND。若模块引出 `nCS`，I2C 模式下接 3.3V；若引出 `FSYNC`，未使用时接 GND。`INT` 和 `XDA/XCL` 当前不使用。GY-273 HMC5883L 模块的 `DRDY` 可不接；模块名称为 HMC5883L，但当前实物芯片地址为 `0x2C`、ID 为 `0x80`，寄存器按 QMC5883P 工作，固件也兼容真正的 HMC5883L `0x1E`。不同模块的排针排列可能不同，应以实物丝印为准。

## 软件架构

```text
main.cpp
  ├─ SerialConsole       串口 JSON 与本地命令
  ├─ SensorManager       I2C、超声波、红外、PIR 采集
  ├─ ParkingDetector     基线、滤波、阈值与三传感器表决
  ├─ ParkingStateMachine 状态迁移和消抖
  ├─ OutputController    LED、蜂鸣器、SG90
  ├─ SettingsStore       WiFi/MQTT 参数与 NVS 持久化
  ├─ BleGateway          BLE 配网、状态通知、手机 FFE1 数据流和本地命令
  ├─ ConnectivityManager WiFi、NTP、MQTT 重连与遥测发布
  ├─ RpcHandler          setLock 解析、排队、去重和结果生成
  └─ Telemetry           ThingsBoard 遥测和 BLE 状态 JSON
```

每 200 ms 采集一次并运行检测和状态机；超声波每 500 ms 更新一次；完整串口 JSON 每 1 秒输出一次，状态变化时立即输出。BLE 状态和手机传感器 JSON 每秒刷新；手机通道按 20 字节、约 100 ms 间隔分片。ThingsBoard 遥测在状态变化时立即发布，并每 30 秒发送心跳。

## 项目结构

```text
smart-parking-node/
├── include/
│   ├── ble_gateway.h
│   ├── config.h
│   ├── connectivity.h
│   ├── console.h
│   ├── detector.h
│   ├── outputs.h
│   ├── parking_types.h
│   ├── rpc_handler.h
│   ├── secrets.example.h
│   ├── sensors.h
│   ├── settings.h
│   ├── state_machine.h
│   └── telemetry.h
├── src/
│   ├── ble_gateway.cpp
│   ├── connectivity.cpp
│   ├── console.cpp
│   ├── detector.cpp
│   ├── i2c_probe.cpp
│   ├── main.cpp
│   ├── outputs.cpp
│   ├── parking_types.cpp
│   ├── rpc_handler.cpp
│   ├── sensors.cpp
│   ├── settings.cpp
│   ├── state_machine.cpp
│   └── telemetry.cpp
├── docs/
│   ├── HMC5883L-registers.md
│   ├── M1功能与运行逻辑.md
│   ├── M2联网与BLE配网说明.md
│   ├── ThingsBoard-RPC集成说明.md
│   ├── BLE手机接收与控制说明.md
│   ├── wiring.md
│   └── 现场演示串口调试说明.md
├── tools/
│   ├── mqtt_probe_broker.py
│   ├── mqtt_upper_computer.py
│   ├── start_mqtt_upper_computer.bat
│   ├── requirements.txt
│   ├── test_ble_debugger_app.py
│   └── test_mqtt_upper_computer.py
├── .gitignore
├── README.md
└── platformio.ini
```

## 关键参数

| 参数 | 默认值 | 位置 |
|---|---:|---|
| 串口波特率 | 115200 | `config.h` |
| I2C 速率 | 50 kHz | `config.h`，当前实物联调为降低总线抖动而设置 |
| 采样周期 | 200 ms | `config.h` |
| 超声波更新周期 | 500 ms | `config.h` |
| JSON 周期 | 1000 ms | `config.h` |
| 开机基线标定 | 10 s | `config.h` |
| 占用确认时间 | 3 s | `config.h` |
| 离开确认时间 | 3 s | `config.h` |
| 地磁变化阈值 | 30% | `config.h` |
| 地磁滤波系数 | 0.25 | `config.h` |
| 地磁基线慢速修正 | 0.01 | `config.h` |
| 超声波占用距离 | 120 cm | `config.h`，需现场标定 |
| 超声波释放距离 | 180 cm | `config.h`，形成回差 |
| YL-62 有效保持 | 2000 ms | `config.h` |
| SG90 锁定位 | 500 µs | `config.h`，需机械校准 |
| SG90 开锁位 | 2500 µs | `config.h`，需机械校准 |
| 蜂鸣器单次提示 | 120 ms | `config.h` |
| WiFi 连接超时 | 20 s | `config.h` |
| WiFi 重试间隔 | 10 s | `config.h` |
| MQTT 重连退避 | 5 s → 60 s | `config.h` |
| MQTT Keepalive | 60 s | `config.h` |
| MQTT 发送缓冲区 | 1024 B | `config.h` |
| MQTT 遥测周期 | 30 s | `config.h` |
| RPC 订阅重试 | 5 s | `config.h` |
| RPC 动作时间 | 1000 ms | `config.h` |
| RPC 动作超时 | 3000 ms | `config.h` |
| RPC 命令队列 | 2 条 | `config.h` |
| RPC 结果队列 | 2 条 | `config.h` |
| commandId 最大长度 | 64 字节 | `config.h` |
| 固定 spotCode | `A-01` | `config.h` |
| MQTT Client ID | `esp32-A-01-<MAC后4位>` | `connectivity.cpp` |
| BLE 状态通知周期 | 1 s | `config.h` |
| 手机 BLE 服务 | `0000FFE0-0000-1000-8000-00805F9B34FB` | `config.h` |
| 手机 BLE TX/RX | `0000FFE1-0000-1000-8000-00805F9B34FB` | `config.h` |
| 手机 JSON 分片 | 20 B / 100 ms | `config.h`，避免 App UI 队列覆盖分片 |
| 默认 MQTT 端口 | 1883 | `config.h`，内网明文演示 |
| NTP 时区 | `CST-8` | `config.h` |

## 检测逻辑

1. 上电后自动识别磁力计，在车位空闲状态保持 10 秒并计算三轴平均基线。
2. 计算当前磁场向量相对基线的变化百分比，并使用指数平滑降低瞬时噪声。
3. 当地磁变化超过 30% 时形成主证据。
4. 当 HC-SR04 距离小于 120 cm 时形成超声波证据，距离需回升到 180 cm 以上才解除。
5. YL-62 检测到反射目标时 OUT 输出低电平，形成辅助证据，至少保持 2 秒。
6. 地磁与任一辅助证据同时成立时判定为占用；超声波和红外同时成立且 PIR 未触发时也允许判定为占用。
7. 连续 3 秒占用后进入 `occupied`，连续 3 秒空闲后从 `leaving` 进入 `free`。
8. 地磁基线只在所有占用证据均不成立时，以很小系数缓慢修正。

HC-SR501 不参与车辆占用主判据，因为它检测的是人体移动，而不是车辆金属体。

## 串口输出

状态 JSON 示例：

```json
{
  "type": "status",
  "uptime_ms": 42000,
  "state": "free",
  "candidate": "free",
  "confidence": 0.95,
  "calibrating": false,
  "fault": false,
  "fault_reason": "",
  "mag_raw": {"x": 123, "y": -456, "z": 789},
  "mag_gauss": {"x": 0.113, "y": -0.418, "z": 0.724},
  "mag_delta_pct": 2.35,
  "accel_g": {"x": 0.012, "y": -0.008, "z": 1.002},
  "gyro_dps": {"x": 0.15, "y": -0.08, "z": 0.02},
  "tilt_deg": 0.74,
  "distance_cm": 215.4,
  "ir": false,
  "pir": false,
  "sensor_ok": {
    "magnetometer": true,
    "mpu6500": true,
    "ultrasonic": true
  },
  "magnetometer_type": "QMC5883P",
  "magnetometer_id": 128,
  "imu_who_am_i": 112,
  "lock": "unlocked"
}
```

本地命令：

```text
lock       舵机转到锁定位
unlock     舵机转到开锁位
query      查询当前锁状态
auto       恢复自动联动，并立即按车位状态同步锁状态
manual     关闭自动联动，进入手动模式
help       显示命令帮助
status     立即输出完整传感器状态
net        输出 WiFi/MQTT/NTP 网络状态
forget     清空 NVS 中的 WiFi/MQTT 配置
```

手动 `lock`/`unlock` 会自动进入 `manual` 模式。`query` 返回锁状态和当前模式；发送 `auto` 可恢复自动联动。每条命令会返回独立 JSON 回执。

## 联网与 BLE

- WiFi：仅 STA 模式、仅 2.4 GHz；凭据保存到 ESP32 NVS，重启后自动重连。
- BLE：设备名 `Parking-XXXX`，WiFi 连接后仍保持广播，可继续本地调试。
- BLE 配网：写 SSID、PASSWORD、MQTT_HOST、MQTT_PORT、MQTT_TOKEN，再向 APPLY 写入 `CONNECT`。
- BLE STATUS：使用紧凑字段 `t/fw/st/lk/md/wc/wn/mc/mn/ip/r/ntp/up`，保证在常见 MTU 下单包通知。
- 手机串口通道：新增 `FFE0` 服务与 `FFE1` READ/WRITE/WRITE_NR/NOTIFY 特性，兼容用户提供的“蓝牙调试器”1.95。
- 手机传感器 JSON：每秒发送 `sensor` 帧，包含磁场原始值/高斯值、磁场变化率、加速度、角速度、倾角、距离、IR/PIR、模式、RSSI 和时间；按 20 字节、约 100 ms 间隔分片，最后一片带换行。
- 手机控制命令：`lock/unlock/auto/manual/query/status/net/forget/help`；也接受 JSON `{"method":"setLock","params":{"locked":true}}`。
- MQTT：直连 ThingsBoard 设备 API，用户名是设备访问令牌，发布主题固定为 `v1/devices/me/telemetry`，QoS 1。
- 上位机：`tools/mqtt_upper_computer.py` 提供 Broker Host/Port/Token 输入框、开锁/关锁两个按钮，并订阅遥测显示执行结果。
- ThingsBoard RPC：订阅 `v1/devices/me/rpc/request/+`，只处理 `setLock`，每次重连后自动重新订阅。
- RPC 语义：收到平台指令后强制进入 `manual`；需要本地/BLE 发送 `auto` 才恢复自动联动。
- RPC 去重：最近 `commandId`、结果和错误码保存在 NVS；重复 ID 不重复驱动舵机，回放上次真实结果。
- RPC 并发：最多排队 2 条，按到达顺序执行；动作时间按 1 秒计算。
- 本地控制：BLE COMMAND、手机 FFE1 与串口使用同一套 `lock/unlock/query/auto/manual/status/net/forget/help` 动作。
- 时间：WiFi 连接后启动 NTP；未校时时遥测 `ts` 为 `0`。
- 容错：WiFi/MQTT 断开不会阻塞 BLE、串口、传感器、状态机和舵机；MQTT 使用 5–60 秒指数退避重连。

M2 GATT 表、nRF Connect 操作步骤和 ThingsBoard 遥测示例见 [docs/M2联网与BLE配网说明.md](docs/M2联网与BLE配网说明.md)。手机通用 App 的 UUID、JSON 分片和控制步骤见 [docs/BLE手机接收与控制说明.md](docs/BLE手机接收与控制说明.md)。

手机 `FFE1` 传感器帧示例：

```json
{"t":"sensor","spotCode":"A-01","occupied":true,"lockState":"locked","status":"occupied","candidate":"occupied","confidence":0.92,"calibrating":false,"fault":false,"fault_reason":"","mag_raw":{"x":123,"y":-456,"z":789},"mag_gauss":{"x":0.113,"y":-0.418,"z":0.724},"mag_delta_pct":32.10,"accel_g":{"x":0.012,"y":-0.008,"z":1.002},"gyro_dps":{"x":0.15,"y":-0.08,"z":0.02},"tilt_deg":0.70,"distance_cm":86.20,"ir":true,"pir":false,"mode":"manual","rssi":-62,"fw":"0.4.0","ts":1760400000,"uptime_ms":42000}
```

完整帧会按 20 字节、约 100 ms 间隔分片发送；手机端应以 UTF-8 文本接收，
并合并到换行为止。100 ms 间隔用于避免通用 App 的 UI 消息队列覆盖同一帧。

### ThingsBoard 遥测字段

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
  "mode": "auto",
  "rssi": -62,
  "fw": "0.4.0",
  "ts": 1760400000,
  "uptime_ms": 42000
}
```

`distance_cm` 在超声波无效时为 JSON `null`。当前没有电池采样，因此不发送 `battery`。

RPC 完成后立即发送一条带结果字段的遥测：

```json
{
  "spotCode": "A-01",
  "occupied": false,
  "lockState": "locked",
  "mode": "manual",
  "commandId": "test-001",
  "commandResult": "success",
  "fw": "0.4.0",
  "ts": 1760400001
}
```

失败时：

```json
{
  "spotCode": "A-01",
  "occupied": false,
  "lockState": "unknown",
  "mode": "manual",
  "commandId": "test-002",
  "commandResult": "failed",
  "errorCode": "SERVO_TIMEOUT",
  "fw": "0.4.0"
}
```

## 构建与烧录

环境已经安装 PlatformIO，`pio.exe` 位于：

```text
C:\Users\liu\.platformio\penv\Scripts\pio.exe
```

在工程目录执行：

```powershell
pio run
pio run --target upload
pio device monitor
```

诊断构建：

```powershell
# 只验证传感器/本地逻辑，不初始化 BLE/WiFi
pio run -e esp32-s3-diag

# 独立 I2C 探针，仅扫描、读写 WHO_AM_I/QMC 寄存器
pio run -e esp32-s3-i2c-probe

# 强制 RPC 返回 SERVO_TIMEOUT，仅用于失败路径验证
pio run -e esp32-s3-rpc-fail-test

# 严格警告构建
pio run -e esp32-s3-warnings
```

`src/i2c_probe.cpp` 已从正式构建和 `esp32-s3-diag` 构建中排除，只在 `esp32-s3-i2c-probe` 环境编译。

本地 MQTT 冒烟测试：

```powershell
python tools\mqtt_probe_broker.py
```

该脚本只实现 CONNECT、PUBLISH/QoS1、SUBSCRIBE 和 PINGREQ，用于确认 ESP32 发布主题和 JSON 载荷，不具备认证、TLS 或生产可用性。

MQTT 控制上位机：

```powershell
D:\develop\Python\Python313\python.exe tools\mqtt_upper_computer.py
```

也可以双击 `tools\start_mqtt_upper_computer.bat` 启动无控制台窗口的
GUI。默认参数为 `192.168.43.99:1883` 和本地测试 Token `local-demo`。
连接 Broker 后，“开锁/关锁”按钮会发送带唯一 `commandId` 的
`setLock` RPC，并订阅 `v1/devices/me/telemetry` 显示设备返回结果。
依赖文件为 `tools\requirements.txt`，本机已安装 `paho-mqtt 2.2.0`。

手机 BLE 兼容性测试：

```powershell
D:\develop\Python\Python313\python.exe tools\test_ble_debugger_app.py
```

脚本检查 `FFE0/FFE1`、等待 `sensor` JSON，并依次发送
`unlock/lock/auto`。Windows WinRT 若出现 `BleakDeviceNotFoundError`，
应改用手机“蓝牙调试器”直接实连；服务 UUID 和协议仍然相同。

Broker 运行后可在终端输入一行 JSON 注入 RPC：

```json
{"topic":"v1/devices/me/rpc/request/1","payload":"{\"method\":\"setLock\",\"params\":{\"locked\":false,\"commandId\":\"test-001\"}}"}
```

首次烧录前应确认实际串口、开发板启动模式和 USB 驱动。未确认硬件连接时只做编译，不自动烧录。

WiFi 密码和 ThingsBoard Token 不写入仓库。可在本地复制 `include/secrets.example.h` 为 `include/secrets.h` 作为编译期默认值；BLE 配网写入 NVS 后，运行时值优先。当前本机已创建 `include/secrets.h` 用于 `rqx` 和本地 Broker 联调，该文件已被 `.gitignore` 排除，不得提交或分享。

## 已完成目标

- [x] 创建 PlatformIO + Arduino C++ 工程。
- [x] 锁定 ESP32-S3 DevKitC-1 N16R8（16 MB Flash、8 MB Octal PSRAM）板级配置。
- [x] 完成 HMC5883L/QMC5883P 自动识别、MPU6500、HC-SR04、红外和 PIR 采集模块。
- [x] 完成磁力基线、指数滤波、阈值判定和多传感器表决。
- [x] 完成车位状态机、状态消抖和故障状态。
- [x] 完成 LED、有源低电平蜂鸣器和 SG90 控制。
- [x] 完成串口 JSON 和本地 `lock`、`unlock`、`manual`、`auto`、`query` 指令。
- [x] M1 `pio run` 编译通过：RAM 使用 24620 B（7.5%），Flash 使用 369247 B（5.6%）。
- [x] COM7 烧录和串口启动验证。
- [x] MPU6500 实物通信验证，`WHO_AM_I=0x70`。
- [x] HC-SR04 实物通信验证，可输出稳定距离。
- [x] 串口 `unlock/query/lock` 指令验证，回执与锁状态正确。
- [x] QMC5883P 实物通信验证，`0x2C`、芯片 ID `0x80`，10 秒基线标定成功。
- [x] LED 红、黄、绿实物显示验证。
- [x] SG90 开锁、回锁机械动作验证。
- [x] M2 增加 `SettingsStore`，把 WiFi/MQTT 参数持久化到 NVS。
- [x] M2 增加 BLE 配网、BLE 状态通知和 BLE 本地控制。
- [x] M2 增加 WiFi STA、NTP、MQTT 直连 ThingsBoard 和遥测载荷。
- [x] M2 增加串口 `status`、`net` 命令及网络故障重连日志。
- [x] M2 `pio run` 编译通过：RAM 使用 51552 B（15.7%），Flash 使用 1234278 B（18.8%）。
- [x] v0.3.0 `pio run` 与 `-Wall -Wextra` 编译通过：RAM 使用 51880 B（15.8%），Flash 使用 1246702 B（19.0%）。
- [x] 2026-11-15 通过 COM7 烧录 v0.2.0，烧录、校验和硬复位成功。
- [x] 电脑 BLE 扫描确认 `Parking-DADC` 广播，服务 UUID 正确，RSSI 约 -32 dBm。
- [x] BLE GATT 表、`STATUS` 读取、`STATUS` Notify、`COMMAND` 写入均实测通过。
- [x] BLE `unlock`/`lock`/`auto` 实测通过，STATUS 锁状态与模式同步变化。
- [x] 串口 `net`、`status`、`query` 回执实测通过。
- [x] BLE 写入 SSID/密码/MQTT 参数并 APPLY，`forget` 清除 NVS 的完整路径实测通过。
- [x] BLE 配置写入后复位，设备从 NVS 恢复 `wc=1/mc=1`，随后 `forget` 恢复 `wc=0/mc=0`。
- [x] 错误 WiFi 下 20 秒超时、10 秒重试日志实测通过。
- [x] 通过临时 2.4GHz WPA2 热点实测 WiFi 连接，设备获得 IP `192.168.137.206`，RSSI -20。
- [x] NTP 校时实测成功，遥测 `ts` 从首次连接时的 `0` 更新为有效 Unix 时间戳。
- [x] 本地 MQTT Broker 实测收到 `v1/devices/me/telemetry`，CONNECT、QoS1 PUBLISH 和 PUBACK 正常。
- [x] 30 秒心跳、BLE `lock`/`auto` 后的即时遥测均实测通过。
- [x] MPU6500 可读取加速度/角速度；瞬时 I2C 失败会被连续失败重试吸收。
- [x] v0.3.0 通过 COM8 烧录到 ESP32-S3 MAC `7c:e8:b1:aa:e2:c4`，BLE 名 `Parking-E87C`。
- [x] Client ID 实测为 `esp32-A-01-E87C`，成功订阅 `v1/devices/me/rpc/request/+`。
- [x] RPC `setLock(false)` 成功，回报相同 `commandId`、`commandResult=success` 并进入 manual。
- [x] 相同 `commandId` 重复下发不重复动作，回放上次真实结果。
- [x] 非法 `locked` 参数回报 `INVALID_PARAMS`。
- [x] 连续两条 RPC 在 1 秒动作期间顺序执行。
- [x] 重启后 NVS `commandId` 去重仍有效。
- [x] 失败测试构建回报 `lockState=unknown`、`commandResult=failed`、`errorCode=SERVO_TIMEOUT`。
- [x] 热点断开恢复后 MQTT 自动重连并重新订阅 RPC。
- [x] v0.4.0 增加“蓝牙调试器”兼容的 `FFE0/FFE1` 手机串口通道。
- [x] 手机每秒接收完整传感器 JSON，支持 20 字节分片和换行边界。
- [x] 手机可发送文本控制命令或 JSON `setLock`，统一由主循环驱动舵机。
- [x] v0.4.0 正式构建通过：RAM 51944 B（15.9%），Flash 1252610 B（19.1%）。
- [x] v0.4.0 `-Wall -Wextra` 构建通过：RAM 51944 B（15.9%），Flash 1252610 B（19.1%）。
- [x] 2026-11-17 通过 COM7 烧录 v0.4.0，烧录与校验成功。
- [x] 增加 Windows MQTT 上位机 `tools/mqtt_upper_computer.py`，含 Broker Host/Port/Token、开锁、关锁和遥测结果区。
- [x] 上位机协议单元测试 4/4 通过：payload、request Topic、ReasonCode 兼容和遥测摘要。
- [x] `paho-mqtt 2.2.0` 已安装到 `D:\develop\Python\Python313`。
- [x] 本地 `rqx` WiFi 联调成功，ESP32 获得 `192.168.43.229`，连接 `192.168.43.99:1883`。
- [x] MQTT 上位机实测 `setLock(false)` 返回 `commandResult=success`、`lockState=unlocked`、`mode=manual`。
- [x] 舵机堵转确认由电源问题导致后，已恢复原 `500/2500 µs` 端点、上电锁位和原命令集合。
- [ ] “蓝牙调试器”手机端实连、Notify 接收和 `lock/unlock` 机械动作的最终验收。
- [ ] HC-SR04 距离阈值和安装场景校准。
- [ ] 30 分钟稳定运行验收。
- [ ] 使用正式现场 WiFi 再做一次长期在线与断线重连验收。
- [ ] 部署或使用 ThingsBoard 后验证平台侧遥测实收和仪表盘。
- [ ] QMC5883P 总线稳定性验收：当前模块运行数秒后会从 `0x2C` 消失，扫描出现 `0x0C`，需检查供电、焊接和杜邦线。

### 当前串口调试结果

2026-11-10 使用 COM7 实测：

- I2C 扫描地址：`0x2C` 和 `0x68`。
- MPU6500：正常，三轴加速度约 `x=0.08g / y=0.07g / z=1.02g`。
- QMC5883P：正常，芯片 ID `0x80`，磁场约 `x=0.46G / y=-0.03G / z=0.81G`，标定完成后进入 `free`。
- HC-SR04：可输出距离，当前测试值约 `4–18cm`，取决于目标位置。
- YL-62：低电平和 2 秒保持已验证；检测时串口出现 `ir=true`，移开后恢复。
- PIR：当前未接线，固件中禁用。
- SG90：手动 `unlock/query/lock` 回执正确，实际开锁和回锁动作已完成。
- 模式切换：`lock` 后 `mode=manual`，`auto` 后恢复 `mode=auto`。
- 自动联动：标定结束进入 `free` 时输出 `auto_unlock` 并自动开锁；`occupied → auto_lock` 已实现，等待完整车辆占用场景验收。

2026-11-15 v0.2.0 M2 编译结果：

- Arduino core 3.3.12，ESP32-S3 DevKitC-1 N16R8。
- MQTT 库 `256dpi/MQTT` 2.5.3。
- RAM 51552 B（15.7%），Flash 1234278 B（18.8%）。
- 生成 `firmware.bin` 和 `firmware.factory.bin`。
- COM7 烧录、校验和硬复位成功。
- BLE 广播、GATT、STATUS 读取/Notify、COMMAND 写入和舵机控制实测通过。
- 串口 `net/status/query` 实测通过。
- BLE 配网写入、APPLY、NVS 重启恢复和 `forget` 清除实测通过。
- 错误 WiFi 下 20 秒超时、10 秒重试实测通过。
- 临时 2.4GHz WPA2 热点连接成功：设备 IP `192.168.137.206`、RSSI -20。
- NTP 校时成功；首次 MQTT 连接补发 `ts=0`，后续心跳已带有效 Unix 时间戳。
- 本地 MQTT Broker 收到主题 `v1/devices/me/telemetry`，QoS1 PUBLISH/PUBACK 正常。
- 30 秒心跳和 BLE `lock`/`auto` 后的即时遥测实测通过。
- ThingsBoard 服务端尚未部署，因此平台侧仪表盘实收仍未验证。
- QMC5883P 现场存在掉线问题：运行数秒后 `0x2C` 消失，扫描出现 `0x0C`；需检查供电、焊接和接线。

2026-11-15 v0.3.0 RPC 编译与实测结果：

- 新增 ArduinoJson 7.4.3。
- 扩展构建 `-Wall -Wextra` 通过，无新增编译警告。
- RAM 51880 B（15.8%），Flash 1246702 B（19.0%）。
- 通过 COM8 烧录，MAC `7c:e8:b1:aa:e2:c4`。
- 启动遥测包含 `spotCode/occupied/lockState`，不包含 `battery`。
- 成功订阅 RPC Topic，`setLock(true/false)` 均回报相同 `commandId`。
- RPC 成功后进入 manual，锁状态与动作一致。
- 重复 ID、非法参数、连续两条 RPC、NVS 跨重启去重均通过。
- 失败测试构建返回 `SERVO_TIMEOUT` 和 `lockState=unknown`。
- 热点断开恢复后 MQTT 自动重连并重新订阅。
- 真实 ThingsBoard 4.2.1.1 平台和 Express/MySQL 落库尚未联调。

## 已确认事项

- 主控：ESP32-S3 N16R8，单节点，仅一块开发板。
- 开发框架：Arduino C++ + PlatformIO。
- 地磁：采购/丝印型号为 GY-273 HMC5883L；实物芯片实测为 QMC5883P 协议，I2C 地址 `0x2C`、芯片 ID `0x80`；固件同时兼容真正 HMC5883L 的 `0x1E`。
- 倾角：MPU6500，I2C 地址 0x68，`WHO_AM_I` 应为 0x70。
- 车位锁：SG90 舵机模拟。
- 蜂鸣器：有源、低电平触发。
- LED 极性：实物验证正常，当前使用 `LED_ACTIVE_HIGH=true`。
- 联网方式：ESP32-S3 WiFi STA + BLE，共用 2.4 GHz 射频。
- MQTT 方向：直连 ThingsBoard 设备 API，发布遥测并订阅单向 `setLock` RPC。
- ThingsBoard 认证：设备访问令牌作为 MQTT 用户名，密码为空。
- 车位身份：固定 `spotCode=A-01`，Client ID 为 `esp32-A-01-<MAC后4位>`。
- RPC 模式：平台锁定/解锁后进入 `manual`，本地/BLE 发送 `auto` 恢复。
- RPC 去重：最近 `commandId`、结果和错误码保存 NVS。
- 电池：当前没有采样，不发送 `battery`。
- BLE 客户端：用户提供的“蓝牙调试器”1.95 使用 `FFE0/FFE1`；同时兼容 nRF Connect / LightBlue 等通用 App，不自研手机端。
- 配置来源：BLE 配网写入 NVS；可选 `include/secrets.h` 提供编译期默认值。

## 禁止事项

1. 不得把 HC-SR04 的 5V Echo 直接接入 ESP32-S3。
2. 不得从 ESP32-S3 板载 3.3V 或 USB 5V 引脚直接为 SG90 供电。
3. 不得占用 GPIO26–GPIO37 或 GPIO43/GPIO44。
4. 不得把 LED 极性写死在业务代码中。
5. 不得在 MPU6500 上直接套用 MPU6050 DMP 库。
6. 不得在 QMC5883P 上使用 HMC5883L 或旧 QMC5883L 寄存器驱动。
7. 不得把 WiFi 密码、ThingsBoard Token 或其他真实凭据提交到仓库。
8. 不得提交 `.pio/`、日志、编译产物或本地凭据。
9. YL-62 建议使用 3.3V 供电；使用 5V 时必须确认 OUT 不会向 ESP32-S3 输入 5V。
10. 不得配置 5 GHz WiFi SSID，ESP32-S3 只支持 2.4 GHz。
11. 不得在 MQTT 回调或 BLE 回调中直接执行舵机动作；回调只入队，主循环执行。
12. 不得在联网主循环中使用长 `delay()` 阻塞；重连必须节流。
13. 不得修改遥测主题 `v1/devices/me/telemetry` 而不更新本文档和 ThingsBoard 配置。
14. 不得修改 RPC Topic、`setLock` 字段或 `commandId` 格式而不更新平台对接文档。
15. 不得在 RPC 回调中直接驱动舵机；消息只入队，由主循环执行。
16. 不得把 RPC 结果只写到 MQTT response Topic；平台结果必须通过遥测上报。

## 已知限制

- 磁力计基线会漂移，10 秒标定时车位必须保持空闲。
- 超声波距离阈值和回差必须根据安装高度现场修改。
- SG90 的 500–2500 µs 是通用范围，必须通过机械结构确认锁位和开锁位。
- 现有 MPU6500 压缩包混合了 MPU9250/MPU6050 示例，本工程直接实现 MPU6500 基础寄存器访问，不使用其 DMP。
- 手动模式下车位状态仍会变化，但 LED 红/绿跟随锁状态，可能与 `state=free/occupied` 不完全一致。
- 串口 JSON 仍以 `uptime_ms` 为主；ThingsBoard 遥测在 NTP 校时后提供 Unix `ts`，未校时时为 `0`。
- BLE 配网当前没有绑定、加密或口令保护；WiFi 密码和 MQTT Token 明文存放在 NVS，仅适合内网原型。
- 手机 BLE 通道使用通用明文文本协议，手机端自行保存或展示传感器数据；没有消息确认和重传机制。
- 某些 Windows WinRT 环境能扫描到 `Parking-*`，但连接会返回 `BleakDeviceNotFoundError`；此时优先用手机 App 直接验收。
- ThingsBoard MQTT 当前使用 1883 明文端口；生产环境必须改为 8883 + TLS 证书校验。
- RPC 锁定/解锁后会保持 manual，需要本地/BLE `auto` 才能恢复自动联动。
- 舵机没有位置或电流反馈，1 秒动作结束后按 success 处理；无法识别堵转。
- 当前不发送 `battery`，平台不应把电池字段作为必填。
- 真实 ThingsBoard 4.2.1.1、Express 和 MySQL 尚未联调，当前使用本地 MQTT Broker 验证。
- BLE 与 WiFi 共用 2.4 GHz 射频，高吞吐 WiFi 或长 BLE 连接可能影响实时性。
- 当前 SG90 在供电不足时会发生堵转；软件回执只能说明 PWM 已下发，不能证明机械动作正常。
- QMC5883P 当前实物在运行数秒后会从 `0x2C` 掉线，扫描有时出现异常地址 `0x0C`；优先检查模块供电、GND、SDA/SCL 焊接和杜邦线接触。
- Arduino 3.3.12 `i2c-ng` 在配置写后可能瞬时返回 `ESP_ERR_INVALID_STATE`；固件通过 1 秒稳定窗口、扫描探测和连续失败重试降低影响。
- YL-62 的检测距离受目标颜色、面积和表面角度影响，手册标称 `2–80cm`、约 `35°`；电位器出厂已调，非必要不要调整。

## 版本历史

| 版本 | 日期 | 内容 |
|---|---|---|
| v0.4.0 | 2026-11-17（2026-11-24 修订） | 增加“蓝牙调试器”兼容的 `FFE0/FFE1` 通用串口 GATT；每秒转发完整传感器 JSON，按 20 字节分片；手机文本命令和 JSON `setLock` 均进入主循环控制舵机；保留原自定义配网服务。修订将分片间隔从 20 ms 放宽为 100 ms，解决 App UI 队列来不及消费时重复显示同一片段。新增 Windows MQTT 上位机、`paho-mqtt 2.2.0`、开锁/关锁按钮和遥测结果订阅，并完成本地 Broker 实际 RPC 联调。 |
| v0.3.0 | 2026-11-15 | 增加 ThingsBoard 单向 RPC：订阅 `v1/devices/me/rpc/request/+`，处理 `setLock`，固定 `spotCode=A-01`，NVS commandId 去重，2 条命令队列，1 秒动作成功判定，manual 锁定语义和平台遥测字段；完成成功、重复、非法参数、排队、重启去重、失败和重连订阅测试。 |
| v0.2.0 | 2026-11-15 | 增加 WiFi STA、BLE 配网/本地调试、NVS、NTP 和 ThingsBoard MQTT 遥测；BLE、配网/APPLY/forget、NVS 重启恢复、WiFi/NTP、本地 MQTT QoS1 心跳和即时上报已实测；修复 MPU6500、QMC5883P 和 I2C 瞬时错误；ThingsBoard 平台实收与 QMC 长期稳定性仍待验证。 |
| v0.1.9 | 2026-11-10 | 增加 `auto/manual` 模式命令；手动 `lock/unlock` 自动进入手动模式，`auto` 立即恢复并按当前车位状态同步舵机。 |
| v0.1.8 | 2026-11-10 | 车位状态与舵机联动：`occupied` 自动上锁，`free` 自动开锁；锁状态同步控制红绿指示灯。 |
| v0.1.7 | 2026-11-09 | I2C 降至 100kHz；恢复流程增加控制器重启和重新扫描，解决总线异常后无法自动恢复的问题。 |
| v0.1.6 | 2026-11-09 | JSON 增加 YL-62/PIR 原始 GPIO 电平，便于区分传感器未触发与接线/引脚错误。 |
| v0.1.5 | 2026-11-09 | 启用 YL-62 输入，开始 GPIO6 低电平与 2 秒保持的实物验证。 |
| v0.1.4 | 2026-11-09 | 按 YL-62 手册增加低电平有效判定和 2 秒保持，并补充 2–80 cm、35°、3.3V 与目标反射率限制。 |
| v0.1.3 | 2026-11-09 | 增加磁力计自动识别：支持 0x1E HMC5883L 和 0x2C QMC5883P；现场扫描确认当前模块为 0x2C。 |
| v0.1.2 | 2026-11-09 | 修复 SG90 14 位分辨率；未接 IR/PIR 时禁用对应输入；增加启动 I2C 扫描；传感器初始化失败后停止高频重复读取。 |
| v0.1.1 | 2026-11-09 | 启动时关闭 GPIO48 板载 WS2812，避免其保留旧程序颜色。 |
| v0.1.0 | 2026-11-07 | 建立 M1 PlatformIO 工程，实现传感器、检测、状态机、串口、LED、蜂鸣器和舵机模块；N16R8 目标编译通过，尚未实物验证。 |

## 已知失败或禁止复用方案

| 方案 | 原因 | 当前方案 |
|---|---|---|
| 将 5V HC-SR04 Echo 直接接 S3 | 可能损坏 3.3V GPIO | 1 kΩ 串联、2 kΩ 下拉分压 |
| 用开发板 5V 给 SG90 供电 | 启动电流导致复位或 USB 掉电 | SG90 使用独立 5V/2A 电源并共地 |
| 按资料包名称把实物当成 HMC5883L | 实物扫描地址为 0x2C，HMC5883L 应为 0x1E | 固件自动识别 HMC5883L/QMC5883P |
| 在 MPU6500 上直接运行 MPU6050 DMP | 设备 ID 和 DMP 二进制不保证兼容 | 仅实现基础加速度/陀螺仪读取 |
| 把 MPU9250 电路图当成当前模块电路 | 模块型号可能不同 | 以实物丝印和 `WHO_AM_I` 为准 |
| M1 直接加入 MQTT | 放大首阶段调试范围，硬件问题与网络问题互相掩盖 | M1 只做串口本地验证 |
| 自定义头文件命名为 `network.h` | Windows 文件系统大小写不敏感，覆盖 Arduino 核心的 `Network.h`，导致 WiFi/Network 类型缺失 | 改名为 `connectivity.h` |
| 自定义类命名为 `NetworkManager` | 与 Arduino Network 库中的 `NetworkManager` 重名 | 改名为 `ConnectivityManager` |
| 手动给 BLE Notify 特性添加 `BLE2902` | 当前 Arduino/NimBLE BLE 实现自动创建 CCCD，手动添加已弃用并可能重复 | 只设置 `READ|NOTIFY`，由 BLE 栈自动管理描述符 |
| 计划使用 PubSubClient 发布 QoS 1 | PubSubClient 的 publish 仅支持 QoS 0 | 改用 `256dpi/MQTT`，遥测使用 QoS 1 |
| 启用 `esp32_exception_decoder` 监视器过滤器 | 需要额外下载 `esp-rom-elfs`，当前网络长时间无响应 | 暂不启用；普通串口监视不影响固件运行 |
| MPU6500 每次启动先写 `PWR_MGMT_1=0x80` 软复位 | 当前模块复位后不再响应后续 `0x01` 唤醒写 | 依赖上电复位，直接写 `0x01` 唤醒并配置 |
| QMC5883P 使用 `Control1=0x07`（Continuous） | 控制寄存器可写但数据寄存器持续为 0 | 改用 Adafruit 官方参数 `Control2=0x08`、`Control1=0x55` |
| 配置写后立即读取 I2C | `i2c-ng` 瞬时返回 `ESP_ERR_INVALID_STATE`，原逻辑永久标记离线 | 初始化后稳定 1 秒、扫描一次再采样；运行中连续 3 次失败才报 fault |
| 将一次 I2C 失败直接视为传感器损坏 | 瞬时错误后设备其实仍可恢复 | 每 200ms 自动重试，连续失败才置 fault |
| QMC5883P 长时间保持在线 | 当前实物数秒后 `0x2C` 消失并出现 `0x0C` | 硬件问题待查：检查供电、焊接、共地和线材 |
| RPC 在 MQTT 回调中直接驱动舵机 | 阻塞消息循环，影响心跳和后续 RPC | 回调只入队，主循环解析和执行 |
| 不记录 commandId 直接执行 RPC | 网络重试会导致舵机重复动作 | 最近 commandId、结果和错误码写入 NVS |
| 重复 commandId 统一回报 success | 上次失败会被错误覆盖 | 回放上次真实结果和错误码 |
| RPC 使用 MQTT response Topic 回报 | 当前后端按遥测消费结果 | 结果通过 `v1/devices/me/telemetry` 上报 |
| RPC 锁定后仍保持 auto | 占用状态变化会覆盖平台指令 | RPC 强制 manual，本地/BLE `auto` 恢复 |
| 只保留自定义 BLE 服务让手机“蓝牙调试器”连接 | 该 App 默认查找 `FFE0/FFE1`，不会自动识别项目自定义 UUID | 同时提供 `FFE0/FFE1` 兼容通道 |
| 把完整传感器 JSON 作为单个 BLE Notify 发送 | 通用 App 未主动协商 MTU 时大于 20 字节的数据会被截断 | 应用层按 20 字节分片，最后一帧带换行 |
| 在 BLE 回调中直接解析并驱动舵机 | BLE 回调线程可能阻塞，且与主循环状态机竞争 | 回调只缓存命令，主循环统一执行 |
| 手机 BLE JSON 每 20 ms 推送一片 | 通用 App 的 UI 消息队列来不及消费，同一片段被重复显示 | 改为每 100 ms 推送一片，并保持固定顺序 |

## 开源许可

本项目使用 MIT License，详见 [LICENSE](LICENSE)。

