# M1 接线说明

## 1. 电源

- ESP32-S3、传感器和 LED 可由 USB 或 MB102 电源模块供电。
- 磁力计和 MPU6500 使用 3.3V，避免 I2C 电平不一致。
- SG90 必须使用独立 5V/2A 电源。
- SG90 电源地、ESP32-S3 地、传感器地必须共地。

## 2. I2C

磁力计和 MPU6500 共用同一条 I2C 总线。器材名称和模块丝印为 **GY-273 HMC5883L**，但当前实物在 I²C 总线上的应答地址为 `0x2C`、芯片 ID 为 `0x80`，寄存器行为对应 QMC5883P。固件同时兼容 HMC5883L `0x1E` 和 QMC5883P `0x2C`。

当前调试固件把总线速率设为 `50kHz`，以降低面包板和杜邦线带来的通信不稳定。

| 模块 | 模块引脚 | ESP32-S3 | 要求 |
|---|---|---|---|
| HMC5883L 模块 VCC（实物 QMC5883P） | VCC | 3.3V | 必需 |
| HMC5883L 模块 GND（实物 QMC5883P） | GND | GND | 必需 |
| HMC5883L 模块 SCL（实物 QMC5883P） | SCL | GPIO9 | 必需 |
| HMC5883L 模块 SDA（实物 QMC5883P） | SDA | GPIO8 | 必需 |
| HMC5883L | DRDY | 不接 | 可选；内部上拉，当前固件轮询状态寄存器 |
| MPU6500 | VCC/VDD | 3.3V | 必需 |
| MPU6500 | GND | GND | 必需 |
| MPU6500 | SCL/SCLK | GPIO9 | 必需 |
| MPU6500 | SDA/SDI | GPIO8 | 必需 |
| MPU6500 | AD0/SDO | GND | 必需，确保 I2C 地址为 0x68 |
| MPU6500 | nCS | 3.3V | 如果模块引出该脚，I2C 模式必须为高电平 |
| MPU6500 | FSYNC | GND | 如果模块引出该脚，未使用时必须接地 |
| MPU6500 | INT | 不接 | 可选；当前固件不依赖中断 |
| MPU6500 | AUX_DA/ESD | 不接 | 可选辅助 I2C，用于外接传感器 |
| MPU6500 | AUX_CL/ESC | 不接 | 可选辅助 I2C，用于外接传感器 |
| MPU6500 | REGOUT | 不接 | 模块内部已有滤波电容；不要接 MCU |

注意事项：

- 按模块 PCB 的丝印接线，不要把 QFN 芯片的 1–24 脚编号当成模块排针编号。
- 常见 8 针 MPU6500 模块通常只引出 `VCC/GND/SCL/SDA/XDA/XCL/AD0/INT`，此时必须接的是 `VCC/GND/SCL/SDA/AD0`，其余保持不接。
- 如果模块引出 `nCS`，必须接到 3.3V；悬空可能使芯片进入不确定接口状态。
- 如果模块引出 `FSYNC`，未使用时应接 GND；MPU6500 数据手册明确要求如此。
- 当前模块采购型号/丝印为 GY-273 HMC5883L，但实物芯片响应 QMC5883P：地址 `0x2C`、芯片 ID `0x80`，只需 `VCC/GND/SCL/SDA` 四根线。
- HMC5883L 模块通常有 5 个排针：`VCC/GND/SCL/SDA/DRDY`，地址为 `0x1E`，当前固件也可自动识别。
- 两个模块至少应各有一组 4.7 kΩ I2C 上拉。若每块模块板上已经带有 4.7 kΩ 上拉，总线等效约 2.35 kΩ，通常可以工作，不必再额外并联。
- 如果两条 I2C 线在断电状态下测得对 GND 短路，应先排查模块或杜邦线，不能直接上电。

建议接线：

```text
ESP32-S3 3.3V ── MAG VCC ── MPU VCC
ESP32-S3 GND  ── MAG GND ── MPU GND ── MPU AD0
ESP32-S3 GPIO8 ── MAG SDA ── MPU SDA
ESP32-S3 GPIO9 ── MAG SCL ── MPU SCL

MPU nCS（如果引出）   ── 3.3V
MPU FSYNC（如果引出） ── GND
HMC DRDY / MPU INT / XDA / XCL ── 不接
```

### 2.1 手册依据

- HMC5883L 芯片手册：VDD 范围 2.16–3.6V，I2C 地址由器件固定为 0x1E，第 15 脚 DRDY 为内部上拉的可选输出。
- GY-273 HMC5883L 模块现场扫描地址为 0x2C，芯片 ID 寄存器 `0x00` 返回 `0x80`，因此实际硅片按 QMC5883P 协议驱动；数据寄存器为 `0x01–0x06`，控制寄存器为 `0x0A–0x0B`。
- MPU6500 产品手册：VDD/VDDIO 范围 1.71–3.6V；AD0 接 GND 时地址为 0x68；I2C 模式下 nCS 应为高；FSYNC 不使用时接 GND。
- 当前资料包内的 MPU6500 目录同时混有 GY-9250 的 10 针模块图和 MPU6050 示例，因此模块排针不能只根据图片推断，必须结合实物丝印确认。

## 3. HC-SR04

| HC-SR04 | 连接 |
|---|---|
| VCC | 5V |
| GND | GND |
| Trig | ESP32-S3 GPIO4 |
| Echo  | 分压节点 → GPIO5 |

Echo 5V 分压：

```text
HC-SR04 Echo ── 1 kΩ ──┬── ESP32-S3 GPIO5
                       │
                      2 kΩ
                       │
                      GND
```

分压后约为 `5V × 2 / (1 + 2) = 3.33V`。

## 4. 红外与人体传感器

| 模块 | 输出 | ESP32-S3 |
|---|---|---|
| YL-62 红外避障模块 | OUT | GPIO6 |
| HC-SR501 | OUT | GPIO7 |

YL-62 接线：

| YL-62 | ESP32-S3 |
|---|---|
| VCC | 3.3V（建议） |
| GND | GND |
| OUT | GPIO6 |

YL-62 检测到反射目标时 OUT 输出低电平，绿色指示灯点亮。固件按低电平有效配置并保持 2 秒。手册标称检测距离 `2–80cm`、检测角约 `35°`；黑色和小面积目标距离较短，白色和大平面目标距离较长。电位器出厂已调节，非特殊情况不要调整。

当前 YL-62 已接线并启用；PIR 仍未接线，因此固件中配置：

```cpp
INFRARED_INPUT_ENABLED = true;
PIR_INPUT_ENABLED = false;
```

PIR 未接线期间不会参与占用判断，也不会因输入悬空造成误触发。

## 5. SG90

| SG90 | 连接 |
|---|---|
| 橙/黄信号线 | GPIO10 |
| 红/正电源 | 独立 5V/2A |
| 棕/黑地线 | 独立电源地并连接 ESP32-S3 GND |

不要使用 ESP32-S3 开发板的 3.3V 引脚或 USB 5V 引脚直接驱动舵机。

## 6. 蜂鸣器与 LED

| 器件 | ESP32-S3 |
|---|---|
| 有源蜂鸣器信号 | GPIO11 |
| 红灯控制 | GPIO12 |
| 黄灯控制 | GPIO13 |
| 绿灯控制 | GPIO14 |

有源蜂鸣器按低电平触发连接。LED 若为共阴极，保持 `LED_ACTIVE_HIGH=true`；若为共阳极，改为 `false`。

## 7. 上电检查顺序

1. 不连接 SG90，先确认 ESP32-S3 和两个 I2C 传感器工作。
2. 确认 MPU6500 的 `WHO_AM_I` 为 0x70；启动扫描应出现 `0x2C` QMC5883P 或 `0x1E` HMC5883L。
3. 检查 HC-SR04 距离输出和 Echo 分压。
4. 检查红外与 PIR 输入电平。
5. 最后接入独立供电的 SG90，并先做小角度测试。

