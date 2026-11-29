# HMC5883L 寄存器参考

本文件依据 `HMC5883L.pdf` 和 `HMC5883L中文规格书.pdf` 整理，用于核对固件驱动。

## I2C 地址

- 7 位从机地址：`0x1E`
- 写地址字节：`0x3C`
- 读地址字节：`0x3D`
- 支持 100kHz 标准模式和 400kHz 快速模式。

HMC5883L 的 I2C 地址固定，没有 HMC 原厂地址选择脚。若总线上没有 `0x1E`，仅凭模块丝印不能证明芯片就是 HMC5883L。

## 寄存器表

| 地址 | 名称 | 读写 | 用途 |
|---|---|---|---|
| `0x00` | Configuration Register A | R/W | 平均次数、输出速率、测量偏置模式 |
| `0x01` | Configuration Register B | R/W | 增益/量程 |
| `0x02` | Mode Register | R/W | 连续、单次、空闲模式 |
| `0x03` | Data Output X MSB | R | X 轴高字节 |
| `0x04` | Data Output X LSB | R | X 轴低字节 |
| `0x05` | Data Output Z MSB | R | Z 轴高字节 |
| `0x06` | Data Output Z LSB | R | Z 轴低字节 |
| `0x07` | Data Output Y MSB | R | Y 轴高字节 |
| `0x08` | Data Output Y LSB | R | Y 轴低字节 |
| `0x09` | Status Register | R | `LOCK`、`RDY` |
| `0x0A` | Identification Register A | R | ASCII `H`，即 `0x48` |
| `0x0B` | Identification Register B | R | ASCII `4`，即 `0x34` |
| `0x0C` | Identification Register C | R | ASCII `3`，即 `0x33` |

三轴数据在寄存器中的顺序是 **X、Z、Y**，不是 X、Y、Z。

## Configuration Register A（0x00）

| 位 | 名称 | 说明 |
|---|---|---|
| `7` | CRA7 | 必须为 0 |
| `6:5` | MA1:MA0 | 平均次数：00=1、01=2、10=4、11=8 |
| `4:2` | DO2:DO0 | 输出频率：000=0.75Hz、001=1.5Hz、010=3Hz、011=7.5Hz、100=15Hz、101=30Hz、110=75Hz |
| `1:0` | MS1:MS0 | 00=正常、01=正偏置自检、10=负偏置自检、11=保留 |

当前固件写入 `0x70`：

- 8 次平均
- 15Hz 输出
- 正常测量

## Configuration Register B（0x01）

| GN2:GN0 | 建议量程 | 比例 |
|---|---|---|
| 000 | ±0.88 Ga | 1370 LSB/Gauss |
| 001 | ±1.3 Ga | 1090 LSB/Gauss |
| 010 | ±1.9 Ga | 820 LSB/Gauss |
| 011 | ±2.5 Ga | 660 LSB/Gauss |
| 100 | ±4.0 Ga | 440 LSB/Gauss |
| 101 | ±4.7 Ga | 390 LSB/Gauss |
| 110 | ±5.6 Ga | 330 LSB/Gauss |
| 111 | ±8.1 Ga | 230 LSB/Gauss |

当前固件写入 `0x20`，即 GN2:GN0=`001`、±1.3Ga、1090 LSB/Gauss。

## Mode Register（0x02）

| MD1:MD0 | 模式 |
|---|---|
| 00 | 连续测量 |
| 01 | 单次测量，上电默认 |
| 10 | 空闲 |
| 11 | 空闲 |

当前固件写入 `0x00`，使用连续测量模式。

## Status Register（0x09）

| 位 | 名称 | 说明 |
|---|---|---|
| `0` | RDY | 六字节数据全部更新后置 1 |
| `1` | LOCK | 只读取了部分数据寄存器时置 1 |
| `7:2` | 保留 | 0 |

读取数据时应一次读完 `0x03–0x08` 六个字节。

## 数据换算

每个轴由 MSB/LSB 两个字节组成有符号 16 位二进制补码：

```cpp
x = (int16_t)((xMsb << 8) | xLsb);
z = (int16_t)((zMsb << 8) | zLsb);
y = (int16_t)((yMsb << 8) | yLsb);
```

当前 ±1.3Ga 量程：

```text
Gauss = raw / 1090
```

## 当前实物检查结论

- 项目要求的模块型号：GY-273 HMC5883L。
- 真实 HMC5883L 必须在 `0x1E` 应答，ID 必须依次为 `H43`。
- 当前实物扫描没有发现 `0x1E`。
- 当前实物在 `0x2C` 应答，芯片 ID 为 `0x80`，其寄存器行为符合 QMC5883P，不符合 HMC5883L。
- 因此固件保留 HMC5883L 驱动，同时增加 QMC5883P 自动识别，避免按模块名称错误读取。

## QMC5883P 当前配置

- Control2 `0x0B = 0x08`：±8G，set/reset on。
- Control1 `0x0A = 0x55`：Normal mode、50Hz、OSR=4、DSR=2。
- 数据寄存器 `0x01–0x06`，X/Y/Z 每轴 LSB+MSB。
- 3750 LSB/Gauss。

实测发现：

- `Control1=0x07`（Continuous）在这颗模块上控制寄存器可写，但数据寄存器持续为 0。
- 使用 Adafruit 官方参数 `0x55` 后可立即读出非零磁场数据。
- 当前模块运行数秒后可能从 `0x2C` 掉线，扫描出现 `0x0C`，需检查模块供电、GND、SDA/SCL 焊接和杜邦线。

