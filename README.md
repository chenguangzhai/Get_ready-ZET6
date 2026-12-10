# Get_ready-ZET6

STM32F103ZET6 采集节点固件（HAL 库 + CubeMX），面向物联网赛题的边缘采集/上报节点。
已跑通串口、按键、双旋钮、RS485 温湿度、LoRa 透传、蜂鸣器、风扇 PWM、RC522 读卡。

- MCU：STM32F103ZET6（512KB Flash / 64KB RAM，LQFP144）
- 工具链：STM32CubeMX 6.16 + EIDE（arm-none-eabi-gcc）
- 日志口：USART2，115200 8N1

## 模块清单

工程分三层：`Core/` 是 CubeMX 生成的底层初始化，`Application/BSP/` 是板级驱动，
`Application/Middle/` 是协议/中间层，业务逻辑放 `Application/App/`（以及 `Core/Src/main.c` 的 USER CODE 区）。

### 板级驱动 BSP

| 模块 | 位置 | 接口 / 引脚 | 状态 | 说明 |
|---|---|---|---|---|
| Board | `Application/BSP/Board` | — | ✅ | 板级基础服务：毫秒节拍、DWT 微秒延时、非阻塞定时、LED 控制 |
| UART | `Application/BSP/UART` | USART2 / USART1 / UART4 | ✅ | 三路串口 + DMA 环形缓冲，统一收发接口，`printf` 重定向到日志口 |
| Adc_Knob | `Application/BSP/Adc_Knob` | PA0(ADC_IN0)、PC3(ADC_IN13) | ✅ | 双路旋钮采样，20ms 一轮，输出毫伏 |
| Buzzer | `Application/BSP/Buzzer` | PB9 | ✅ | 低电平有效的蜂鸣器，非阻塞响铃状态机 |
| Fan | `Application/BSP/Fan` | PC6 = TIM8_CH1 | ✅ | 1kHz PWM 调速风扇，占空比 0~100 |
| RC522 | `Application/BSP/RC522` | PC0/PC1/PB10/PB11/PC2 | ✅ | MFRC522 读卡，**软件 SPI**，读 UID + 卡号变化检测 |
| FlashParam | `Application/BSP/FlashParam` | Flash 0x0807F000 / 0x0807F800 | 🧪 | 掉电保存参数（设备号/上报周期/阈值/站点码），**双页 A/B 交替**写，magic + CRC32 校验 |

### 中间层 Middle

| 模块 | 位置 | 接口 / 引脚 | 状态 | 说明 |
|---|---|---|---|---|
| Key | `Application/Middle/Key` | PA1/PA4/PA5/PA6/PA7 | ✅ | 七态按键状态机（单击/双击/长按），由 TIM2 的 1ms 中断驱动 |
| Modbus | `Application/Middle/Modbus` | UART4，9600 8N1 | ⚠️ | Modbus RTU 读温湿度（CRC16），代码可用；**当前日志被屏蔽**（传感器未接） |
| LoRa | `Application/Middle/LoRa` | USART1，9600 8N1 | ⚠️ | E22 透传，ASCII 帧 `$D,<seq>,<t>,<h>,<mv>`；**当前已屏蔽**（`lora.h` 的 `LORA_ENABLE = 0`） |

### 业务层 App

| 模块 | 位置 | 接口 / 引脚 | 状态 | 说明 |
|---|---|---|---|---|
| Cli | `Application/App/Cli` | 复用日志口 USART2（115200） | 🧪 | 串口命令台：`help / stat / fp / rfid / knob / fan / beep / led`；非阻塞收行、表驱动分发，一行 64 字节上限 |

### 生成层 Core（CubeMX）

| 外设 | 用途 |
|---|---|
| ADC1 | 双旋钮（2 通道扫描，DMA） |
| TIM2 | 1ms 时基，驱动按键状态机 |
| TIM8_CH1 | 风扇 PWM（PSC 71 / ARR 999） |
| USART1 | LoRa / 无线模块 |
| USART2 | 调试日志 |
| UART4 | RS485 温湿度（Modbus） |
| DMA | USART1_RX(DMA1_CH5)、UART4_RX(DMA2_CH3)，循环模式 |

## 引脚占用

| 引脚 | 用途 |
|---|---|
| PA0 | 旋钮 1（ADC_IN0） |
| PA1 / PA4 / PA5 / PA6 / PA7 | 按键 KEY0~KEY4 |
| PA2 / PA3 | USART2（日志，115200） |
| PA9 / PA10 | USART1（LoRa，9600） |
| PA13 / PA14 | SWD 调试 |
| PB9 | 蜂鸣器（低电平响） |
| PB10 / PB11 | RC522 的 MOSI / MISO |
| PC0 / PC1 / PC2 | RC522 的 CS / SCK / RST |
| PC3 | 旋钮 2（ADC_IN13） |
| PC6 | 风扇 PWM（TIM8_CH1） |
| PC10 / PC11 | UART4（RS485 / Modbus，9600） |
| PC13 / PC14 / PC15 | LED1 / LED2 / LED3 |

> RC522 用软件 SPI，因为硬件 SPI1（PA5/6/7）被按键占用、SPI2（PB13/15）预留给 LCD。

## 当前进度

**已实机验证**：日志串口、5 个按键、双旋钮、蜂鸣器、风扇 PWM、LoRa 板↔PC 端到端（现屏蔽）、
RC522 读 UID、内部 Flash 存参（双页 A/B）、LED1 心跳（500ms）。

**未完成**：
- 串口命令台（**代码已完成，待实机验收**）
- 1.8 寸 TFT LCD（等驱动芯片型号与引脚定义）
- 光照传感器（等一体式温湿度光照变送器）
- LED 指示与按键业务逻辑
- RFID 业务层（卡号白名单 / 借还书）
- 4G（EC20）上报（模块未到货）

> 图例：✅ 已实机验证　⚠️ 代码可用但当前被屏蔽　🧪 代码完成、待实机验收

## 编译与烧录

```
1. 用 STM32CubeMX 打开 ZET6_Project.ioc → Generate Code
2. 用 EIDE 打开工程 → 编译（GCC / Cortex-M3）
3. 烧录 bin
```

改动 `.ioc` 的约定：**改前先 `git commit`**，改错用 `git checkout -- ZET6_Project.ioc` 回退；
改完需检查 Pin 编号连续、无重复键、`IPNb`/`PinsNb` 一致。
`build/` 与编译产物不入库，bin 由本地生成。

## 目录结构

```
Core/
  Inc/  Src/           CubeMX 生成代码 + 业务主循环（main.c 的 USER CODE 区）
Application/
  BSP/                 Board / UART / Adc_Knob / Buzzer / Fan / RC522
  Middle/              Key / Modbus / LoRa
  ...
Drivers/               STM32F1 HAL + CMSIS
cmake/                 CubeMX 生成的 CMake 构建文件
ZET6_Project.ioc       CubeMX 工程文件（外设配置的源头）
```

## 运行指示

LED1（PC13）每 500ms 翻转一次 —— 一秒一个完整明暗周期，代表主循环正在跑。
**灯停住不动 = 程序卡死了**（串口没输出时，这比猜"是没打日志还是没跑"快得多）。

## 日志样例

```
Hello, ZET6!
[APP] buzzer(PB9) + fan(PC6/TIM8) ready
[UART] debug(USART2)=115200 lora(USART1)=9600 modbus(UART4)=9600
[RFID] rc522 ready, version=0x18
[RFID] UID=90 91 5C 25 type=0400
[RFID] card removed
```
