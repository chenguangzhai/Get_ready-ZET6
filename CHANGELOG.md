# CHANGELOG — ZET6_Project

本文件记录每次代码改动的「为什么」，代码细节交给 git / 编辑器历史。

---

## 2026-12-11 21:14 — 4G 上行改用 Modbus 真实温湿度（光照占位）

### 为什么

用户 21:12 要求执行 21:05 定稿的「真数据替换演示值」方案：4G 链路已通，
但网页温湿度还是写死的 26.5℃ / 60.0%；现场温湿度变送器已接在 UART4（9600）。

### 改动

- `Core/Src/main.c` — 主循环放开 `Modbus_Poll()`（原注释即"接回传感器后去掉本行注释"），
  放在 `Ml307_Task()` 之前，同一轮里 4G 取到的就是最新采集值。
- `Application/Middle/ML307/ml307.c` — `ml307_build_json()` 从 `Modbus_Data()` 取
  `temp/humi`，float×10 四舍五入成 x10 整数；`ok_cnt == 0`（首帧前/传感器未接）时
  退回兜底 26.5/60.0，避免上电闪 0；光照恒发占位 520，**不读 `mb->lux`**
  （`MB_HAS_LIGHT=0` 时无效）。
- `Application/Middle/ML307/ml307.h` — `ML307_DEMO_*` 改名为
  `ML307_FALLBACK_*` / `ML307_LUX_PLACEHOLDER`，注释写明"兜底/占位，非真读数"。
- `Application/Middle/Modbus/modbus_rtu.c` — `[MB]` 调试行加 `ok=%lu`，
  验收时直接看 ok_cnt 是否在涨。
- `Application/App/Cli/cli.c` — 帮助与回显里的"演示"改成"上报"。

### 验证

- 全工程 `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` 通过
  （EIDE 自带 gcc 14.3.1 + builder.params 全部 -I）；仅 `uart_app.c:_write`
  一条历史未用参数警告（非本次引入）。
- **实机验收通过（2026-12-11 21:19，用户日志）**：`[MB] ok=21…58` 持续递增，
  `raw0≈480`（湿度 48.0%）/`raw1≈247`（温度 24.7℃）→ 与现场室温一致，
  网页温湿度随读实时刷新；同时段 `MQTTPUB`→`OK`→`puback 0` 连发 #4~#12 无失败；
  光照恒 520（无传感器，预期）。覆盖的异常路径：传感器未接时 `ok_cnt=0` 退回 26.5/60.0。

---

## 2026-12-11 20:29 — 4G 接入落地（ML307C）：删 WiFi 骨架、LoRa 让出 USART1

### 为什么

用户 20:20 拍板：4G 代码风格照 `wifi.c` 来、串口沿用 USART1 的 DMA、测试口径先用网页那套
（`111.230.92.227:1883` / `team_1_1` / `4G_team_1_1`）、先发固定演示值验收、裸模块直接上电。
WiFi 骨架（ESP8266）就此移除，避免和 4G 抢同一个串口与编译资源；LoRa 暂时让出 USART1。

### 改动

- `Application/Middle/ML307/{ml307.c,ml307.h}`（新增）— 静态上下文 + 非阻塞 AT 状态机
  （IDLE→PROBE→SIM→CFUN→CEREG→PDP→MQTT_CFG→MQTT_CONN→MQTT_SUB→READY→FAIL），
  按行解析 OK/ERROR/URC；发布按 ML307 两步式：`AT+MQTTPUB` → 等单独 `>` → 发裸 JSON → 等 OK。
  串口收发走 `uart_app` 的 `UART_Network`（USART1 的 DMA1_Ch5 环形缓冲），不新增 .ioc 外设。
- `Application/Middle/WiFi/{wifi.c,wifi.h}`（删除）— 由 ML307 驱动取代。
- `Core/Src/main.c` — include 由 wifi→ml307；`Wifi_Init/Task`→`Ml307_Init/Task`；
  LoRa 屏蔽原因注释改为「4G 让串口」；波特率自检文案 `lora(USART1)`→`ml307(USART1)`。
- `Core/Src/usart.c` + `ZET6_Project.ioc` — USART1 波特率 9600→115200。
- `Application/App/Cli/cli.c` — `wifi` 命令换成 `ml307`（`ml307 pub` 可手动补发一条演示帧）；
  `at` 透传改接 4G 模块；`Cmd_At` 缓冲 80→`CLI_LINE_MAX`。
- `Application/App/Cli/cli.h` — `CLI_LINE_MAX` 64→128（长 AT 指令不截断）。
- `Application/Middle/LoRa/lora.h` — `LORA_ENABLE` 1→0（USART1 让给 4G；硬件上要拔 E22 线），
  注释写明 4G 验收后挪 UART5 的恢复路径。

### 验证

- EIDE rebuild（`unify_builder -p build/Debug/builder.params --rebuild`）通过，0 error / 0 warning；
  FLASH 36484 B / RAM 6512 B，生成 `build/Debug/ZET6_Project.hex`。
- 演示载荷：`{"device_id":1,"temp":26.5,"humi":60.0,"light":520}`，每 2s 发到 `4G_team_1_1`。
- **2026-12-11 20:40 上板全链路实测通过**（用户提供串口日志）：
  `+MATREADY` → `+CPIN: READY` → `+CEREG: 1,"B710",…` → `+MIPCALL: 1,1,"10.31.250.241",…`
  → `AT+MQTTCONN` OK → `+MQTTURC: "conn",1,0` → 双主题 `+MQTTSUB` 回执 →
  `AT+MQTTPUB …,51` → `+MQTTPUB`/OK/`puback 0`，连续 7 包全成功。
- **20:46 网页 `Tools/Web/index.html` 出数**（用户确认）：温度 26.5 / 湿度 60.0 / 光照 520 /
  `device_id=7`（Flash 里的值），趋势图滚动。→ 4G 阶段 0~3 验收通过。
- 20:48 代码已推 GitHub `620b9c5`（`main`，16 文件 +1369/−54）。

### 下一步

上板：先 USB-TTL 手动 AT（CPIN/CEREG/MIPCALL/MQTTCONN），再上板看网页是否出数；
ML307C 供电 3.8V / IO 电平现场确认；4G 验收后 LoRa 挪 UART5。

## 2026-12-11 17:35 — 接入 WiFi（ESP8266）：UART5 + AT 握手骨架

### 为什么

4G（ML307C）还没下单，先用 ESP8266 把"设备→MQTT→网页"这条链路跑通。
现有工程五个串口里：USART1=LoRa、USART2=日志(CH340)、UART4=485、
USART3 的 PB10/PB11 被 RC522 软 SPI 占着 —— **只有 UART5（PC12/PD2）是空的**。

### 引脚冲突结论

| 端口 | 引脚 | 现占用 | 结论 |
|---|---|---|---|
| USART1 | PA9/PA10 | LoRa(E22) | 不可用 |
| USART2 | PA2/PA3 | CH340 日志 | 不可用 |
| USART3 | PB10/PB11 | RC522 MOSI/MISO | 冲突（可挪 RC522，但偏离赛板） |
| UART4 | PC10/PC11 | Modbus 485 | 不可用 |
| **UART5** | **PC12(TX)/PD2(RX)** | 空闲 | ✅ 采用 |

⚠ 物理层提醒：PC12/PD2 在多数 ZET6 板上是 **SDIO_CLK / SDIO_CMD**（接 SD 卡座）。
不用 SDIO 时当普通串口可用，但**插卡会干扰**——测试前拔卡。

### 改动

- `ZET6_Project.ioc` — 加 `UART5`（115200 8N1）、`PC12=UART5_TX`、`PD2=UART5_RX`、
  `NVIC.UART5_IRQn` 使能、初始化序列加 `MX_UART5_Init`；`IPNb=11`、`PinsNb=33`。
- `Application/Middle/WiFi/{wifi.c,wifi.h}`（新增）— UART5 **1 字节中断接收** → 环形缓冲(256)
  → 攒行 → AT 探活状态机（idle → probe → ready / fail）。
  **为什么不用 DMA**：UART5_RX 该挂 DMA2 哪条通道没有把握，挂错的现象是"永远收不到"，
  排查成本高；AT 响应都是几十字节小包，中断足够。参考例程（串口5 驱动 EC20/BC26）也这么写。
- `Application/App/Cli/cli.c` — 加两条命令：`at <指令>`（原样转发，如 `at AT+GMR`）、
  `wifi`（查状态与 OK/ERR 计数，fail 时给排查提示）。
- `Core/Src/main.c` — `Wifi_Init()` 放 USER CODE 2（Cli_Init 之后）、主循环加 `Wifi_Task()`。

### 验证（待实机）

1. `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` 三个文件通过（`huart5` 用临时桩头文件模拟）。
2. `.ioc` 结构校验：无重复键、`PinsNb=33/33`、`IPNb=11/11` 连续。
3. 实机待验：上电应看到 `[WIFI] probe: send AT` → `[WIFI] RX OK` → `[WIFI] ready (UART5 115200)`；
   CLI 发 `at AT+GMR` 应回版本信息；`wifi` 显示 `state=ready`。

### 下一步

按 `AT+GMR` 返回的固件版本选路线：
- **ESP-AT 2.x**（支持 `AT+MQTTCONN`/`AT+MQTTPUB`）→ MCU 只发文本指令，最简单；
- **老 AT 1.x** → 走 `AT+CIPMODE=1` 透传 + 移植参考工程里的 `mqtt_client.c`（Paho MQTTPacket）。

---

## 2026-12-11 12:25 — 蜂鸣器改走板级输出表（BUZZ），与 LED 统一

### 问题

蜂鸣器原来自己直接调 `HAL_GPIO_WritePin(BEEP_GPIO_Port, BEEP_Pin, ...)`，
极性用 `buzzer.h` 里两个宏（`BUZZER_ACTIVE_LEVEL` / `BUZZER_IDLE_LEVEL`）单独定义。
LED 走的是 `board.c` 的 `s_outport[]` 表（引脚 + 有效电平集中一处），两套机制并存：
换板子要改两个地方，而且 CubeMX 把标签从 BEEP 改成 BUZZ 后，`buzzer.c` 里的
`BEEP_Pin` 直接编不过。

### 改动

- `Application/BSP/Board/board.h` — 输出枚举加 `BUZZ = 3`（用户已加）。
- `Application/BSP/Board/board.c` — `s_outport[BUZZ] = {BUZZ_GPIO_Port, BUZZ_Pin, 0}`，
  第三列 `0` = 低电平有效（与 PB9 蜂鸣器一致）。
- `Application/BSP/Buzzer/buzzer.c` — 四处操作全部换成板级接口：
  `Board_GPIO_WritePin(BUZZ, true/false)`、`Board_GPIO_Toggle(BUZZ)`；
  去掉 `#include "main.h"`（不再需要引脚宏）。
- `Application/BSP/Buzzer/buzzer.h` — 删掉两个极性宏，注释改为"极性看 board.c 里 BUZZ 那格"。

### 验证

- `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` 全工程通过；
  仅 `uart_app.c` 有 4 条历史遗留警告（`_write` 的 file 未用、`ch < 0` 恒假），与本次无关。
- 实机待验：上电不响；CLI 发 `beep` 应响两声。

### 注意

- 现场若"上电一直响"，说明该板蜂鸣器是高电平有效：把 `board.c` 里 BUZZ 那行末尾的 `0` 改成 `1`。

---

## 2026-12-10 17:15 — 新增串口命令台（Cli），测模块不用再改代码重烧

### 问题

到 12-10 为止 9 个模块都验收过了，但**跟板子交互只有被动方式**：按键、旋钮、等日志自己冒出来。
每次想验证一个东西（读一张卡、改个参数、调风扇转速）都得改 `main.c` → 编译 → 烧录，
一轮几分钟；现场调试时间紧，这个成本不可接受。

### 改动

- 新建 `Application/App/Cli/{cli.c, cli.h}` —— 从**日志口 USART2** 收 `命令 参数` 形式的行：
  - **非阻塞**：每次最多吃 32 字节，收不满一行立即返回。老例程那种 `while` 等回车
    会把 LED 心跳一起卡住，这里不采用。
  - **表驱动**：`s_cmds[]` 里一行一条命令，加命令不改分发逻辑。
  - 行缓冲 64 字节，超长整行丢弃并回 `[CLI] line too long`；支持退格（0x08/0x7F）。
  - 命令：`help / stat / fp / fp set <id> / rfid / knob / fan [0-100] / beep / led <1-3>`。
  - 回话统一带 `[CLI] ` 前缀，串联口助手 3.0 里可单独配一种颜色，与模块日志区分开。
- `Core/Src/main.c` — `#include "cli.h"`；USER CODE 2 末尾加 `Cli_Init()`（在 `FlashParam_Init`
  之后，初始化要读参数）；主循环首行加 `Cli_Task()`。
- `README.md` — 新增「业务层 App」模块表与进度条目；`Flash 存参`、`LED 心跳` 从"未完成"移入已验证。

### 验证

- `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra`：`cli.c` 与 `main.c` 均零错误零警告。
- 实际编到目标文件：`cli.o` text 2035 B / bss 67 B（体积可忽略）。
- **未烧录**：实机验收见下一步清单。

### 注意

- `fp set` 写 Flash 会停 CPU 20~40ms，串口短暂不出字是正常现象（不是死机）。
- `stat` 每次读一次 RC522 版本寄存器（单字节 SPI 读），不触发复位。

---

## 2026-12-08 15:55 — 新增非阻塞串口回显函数，供比赛现场快速测串口

### 问题

比赛现场调试串口时，每次都要现写一段「把某口收到的数据打出来」的代码，费时且易错。
用户要求：写一个可复用函数，传入串口通道号即可把该口收到的数据原样回显到日志口，
且必须非阻塞（不能霸占主循环）。

### 改动

- `Application/BSP/UART/uart_app.h` — 新增 `Uart_EchoPoll(uart_ch_t ch)` 声明，
  返回本次转发字节数，0 表示无新数据。

- `Application/BSP/UART/uart_app.c::Uart_EchoPoll` — 新函数：每轮从指定通道取已到达的
  字节（最多 64），用 `Uart_Write(UART_Debug, ...)` 按字节转发到日志口后立即返回。
  设计取舍：
  1. 走阻塞的 `Uart_Write` 而非 DMA 发送 —— 日志口被 `printf`（`_write`）占用，
     异步发送会与 printf 抢口导致字节交错；
  2. 按字节转发而非 `printf %s` —— 避免数据中的 0x00 被截断；
  3. 拒绝 `UART_Debug` 自身作被测口 —— 该通道未开 DMA 接收，且回显给自己会自激。

- `Core/Src/main.c::main` — 主循环 `USER CODE BEGIN 3` 区加一行
  `Uart_EchoPoll(UART_Modbus);`，测 UART4(PC10/PC11)；换口只改枚举名，
  正式功能上线前删此行。

### 验证

- 用 EIDE 自带 arm-none-eabi-gcc 对 `uart_app.c` / `main.c` 做 `-fsyntax-only` 检查，
  零错误零警告。未生成 bin、未烧录（按约定由用户自行编译烧录）。
- 实机验收待用户执行：短接目标口 TX/RX，用串口助手发数据，日志口应原样回显；
  同时确认 LED 闪烁不受影响（证明非阻塞）。

### 遗留

- 寄存器/波特率：UART4 当前 115200，接 9600 的 485 传感器前需在 CubeMX 改波特率。
- 该函数为临时调试工具，进入正式收发逻辑后应从主循环移除。

---

## 2026-12-08 16:30 — 回显改为独立游标，不再吞掉业务数据

### 问题

上一版 `Uart_EchoPoll` 内部调用 `Uart_Read`，而 `Uart_Read` 会推进全局读游标
`rd_total`。回显一旦和业务层同时监听同一串口，回显先把字节取走，业务层
`Uart_Read` 算出的 `avail = wr_total - rd_total` 就变成 0，永远读不到帧。
用户要求：回显的同时别的地方也要能读取并使用同一批数据。

### 改动

- `Application/BSP/UART/uart_app.c::UartPort_t` — 新增 `echo_total` 回显专用读游标，
  与 `rd_total` 分离。`Uart_Init` 整块 memset，新字段自动归零，无需额外初始化。

- `Application/BSP/UART/uart_app.c::Uart_EchoPoll` — 改为窥视式读：
  直接按 `echo_total` 取环形缓冲字节，只推进 `echo_total`，**不碰 `rd_total`、
  不碰 `idle_flag`**。业务层仍可用原游标读到同一批数据、用 `idle_flag` 判帧结束。
  回显落后 DMA 一整圈时把游标推到有效起点，避免搬出被覆盖的字节。

- `Application/BSP/UART/uart_app.c::HAL_UARTEx_RxEventCallback` — 溢出分支补
  `echo_total` 的绕圈保护，原因同上（回显忙不过来时也会落后整圈）。

### 验证

- EIDE 自带 gcc 对 `uart_app.c` / `main.c` 跑 `-fsyntax-only`，零错误零警告；
  未生成 bin、未烧录。
- 实机验收待用户执行：同一口同时跑回显和业务读取，两边应拿到完全相同的字节流。

### 遗留

- 用户当前主循环用的是 `Uart_EchoPoll(UART_Network)` + 自发数据做回环，
  尚未挂真正的业务读取；分流是否生效需按上述验收场景实测。

---

## 2026-12-08 16:55 — ioc 配置按键五脚 / ADC 双通道 / TIM2 1ms 中断

### 问题

要进入 P1.2 按键和 P1.3 旋钮，先在 CubeMX 层把引脚归属定下来。
引脚配置必须在 .ioc 里改——直接改生成的 .c 会在下次 Generate Code 时被冲掉。

### 改动

- `ZET6_Project.ioc` — 三处新增：
  1. 按键 PA1/PA4/PA5/PA6/PA7 → GPIO_Input + GPIO_PULLUP，标签 KEY_0~KEY_4
     （赛板 10k 上拉、按下接地，故低有效、内部上拉兜底）
  2. ADC1 双通道：PA0-WKUP=ADCx_IN0（旋钮1）、PC3=ADCx_IN13（旋钮2）。
     PC3 对应 IN13 而非 IN3——F103 上 PC0~PC5 映射到 IN10~IN15。
  3. TIM2：Prescaler=71 / Period=999 → 72MHz/72/1000 = 1kHz = 1ms，
     NVIC 使能 TIM2_IRQn，供按键 Key_Tick() 用。
  - 顺带修正 RCC.ADCFreqValue 36000000 → 12000000（DIV6）：原值超 F103 ADC 的
    14MHz 上限，启用 ADC 后必须降频。
  - `functionlistsort` 追加 `MX_TIM2_Init`、`MX_ADC1_Init`。
  - 备份：`ZET6_Project.ioc.bak_20261208`（改坏可回滚）。

### 验证

- 脚本校验：无重复键；Pin0~21 与 PinsNb=22 一致；IP0~8 与 IPNb=9 一致；
  五个按键标签/极性正确；ADC 通道映射 PA0→IN0、PC3→IN13 正确。
- **未编译验证**：.ioc 的改动需用户在 CubeMX 里 Generate Code 后才进入 .c 代码，
  本轮未代生成（按约定由用户操作）。

### 遗留

- 用户需在 CubeMX 打开 .ioc → Generate Code，之后 main.c 会增加
  `MX_TIM2_Init()` / `MX_ADC1_Init()` 调用，并新增 adc.c / tim.c。
- 生成代码后要检查 USER CODE 区是否保留（ProjectManager.KeepUserCode=true），
  尤其 `Uart_EchoPoll` 那行和自发数据测试代码。

---

## 2026-12-08 17:58 — 按键接入 board 层：查表法解耦编号与引脚

### 问题

用户把 Key 模块拷进了 `Middle/Key/`，board.h 也填了 KEY0~KEY5 枚举，但 Key.c 的
`Key_GetState` 仍直接调 `HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_11)` 等旧板引脚（PA11/12/15/PB3），
没接 board 层。且旧代码里 KEY_3/KEY_4 按高有效读、KEY_4 分支重复两次，
与赛板「五键全部按下低电平、空闲高电平」不符。

### 改动

- `Application/BSP/Board/board.h` — 删掉多余的 KEY5（Key.h 只有 5 个键 0~4），
  避免 `s_inport[5]` 读空表；哨兵 Board_INPUT_CH_NUM 改为 5。

- `Application/BSP/Board/board.c::BoardPort_INPUT_t` — 输入表项加 `ch` 逻辑键号字段，
  填五个按键：PA1/PA4/PA5/PA6/PA7，空闲 SET、按下 RESET。
  加 `Board_FindIn()` 按 ch 查表——逻辑键号与数组下标脱钩，枚举怎么写都不错位，
  这是用户连续几轮追问「枚举能否随便写」的最终解法。

- `Application/BSP/Board/board.c::Board_GPIO_ReadPin` — 改为查表定位引脚；
  原越界分支反而索引 `s_inport[ch]`（空表必崩），改为查不到返回 GPIO_PIN_SET（视作没按下）。

- `Application/Middle/Key/Key.c::Key_GetState` — 删掉整串引脚 if-else 和重复分支，
  改为 `Board_GPIO_ReadPin((Board_INPUT_ch_t)n) == GPIO_PIN_RESET` 判按下；
  五键统一低有效。Key.c 只 include board.h，不再直接依赖具体 GPIO 引脚号。

- `Core/Src/main.c` — include Key.h；用 `__has_include("tim.h")` 条件编译加
  `HAL_TIM_Base_Start_IT(&htim2)` 和 `HAL_TIM_PeriodElapsedCallback`（TIM2 分支喂 Key_Tick）。
  条件编译的原因：ioc 已配 TIM2 但用户尚未 Generate Code，直接引用 htim2 会编译失败。

### 验证

- EIDE gcc `-fsyntax-only` 检查 board.c / Key.c / uart_app.c / main.c，全零错误零警告。
  当前无 tim.h，走条件编译的跳过分支；未生成 bin、未烧录。

### 遗留

- **必须 Generate Code 后按键才真正跑起来**：生成出 tim.c/tim.h 后，`MX_TIM2_Init()`
  才会进初始化序列、`htim2` 才有定义，条件编译分支才生效。生成后应去掉 ifdef 判断。
- 验收：逐个按 PA1/4/5/6/7 有日志；单击/双击/长按可触发；不按时无自发事件。
- 今后加数字传感器：在 board.h 从 5 起编号、填进 s_inport[]；模拟走 ADC、485 走 UART4，都不进本表。

---

## 2026-12-08 18:25 — 输入表简化回「下标即键号」，移除查表法

### 问题

上一版给输入表加了 `ch` 字段和 `Board_FindIn()` 查表法，用户质疑：多一个字段加一个函数，
为什么不直接按顺序写。复盘后确认用户的判断正确：查表法只解耦了「表项在数组里排第几行」，
并**没有**解耦 Key.h 与 board.h 的编号（两边仍靠 0~4 数值相等匹配），
前一轮「枚举怎么写都不会错位」的说法夸大了。5 个键的场景用查表法是过度设计。

### 改动

- `Application/BSP/Board/board.c::BoardPort_INPUT_t` — 删掉 `ch` 字段，回到「GPIOx/Pin/Default_level」三列。
- `Application/BSP/Board/board.c` — 删掉 `Board_FindIn()` 整个函数。
- `Application/BSP/Board/board.c::Board_GPIO_ReadPin` — 改回直接用 `ch` 当数组下标，
  但保留越界保护：`ch >= Board_INPUT_CH_NUM` 时返回 GPIO_PIN_SET，不碰数组（修掉最初的越界 bug）。
- 表项注释写明纪律：下标即键号、编号 0~4 连续、新传感器追加末尾不插中间。

### 验证

- board.c / Key.c / main.c 三个文件 `-fsyntax-only` 零错误零警告；
  grep 确认 `ch` 字段与 `Board_FindIn` 无残留。未生成 bin。

### 遗留

- 同上一版：按键真正运行仍需用户 Generate Code 生成 tim.c/htim2，之后去掉 main.c 的 ifdef。
- Key.c 那侧不用改——它调 `Board_GPIO_ReadPin((Board_INPUT_ch_t)n)`，n 是 0~4，正好对应数组下标。

---

## 2026-12-08 19:30 — 按键功能测试代码：七态事件打到日志口

### 问题

用户已 Generate Code（tim.c/h、MX_TIM2_Init、TIM2_IRQHandler 齐备），要验证移植后的
按键是否真能工作。此前主循环残留的自发数据（Hello, ZEET6!）和串口回显会淹没按键日志，
且条件编译的 ifdef 已无必要。

### 改动

- `Core/Src/main.c::Key_Test` — 新增测试函数：主循环每轮轮询 5 个键的 DOWN/UP/SINGLE/
  DOUBLE/LONG/REPEAT 六种事件，命中的打到日志口（Key_Check 非 HOLD 事件会自清标志，不刷屏）。
- `Core/Src/main.c::main` — 去掉自发数据和 `Uart_EchoPoll(UART_Network)` 调用，改调 `Key_Test()`；
  去掉 `__has_include` / `KEY_TIM2_READY` 条件编译（tim.h 已生成），直接 `HAL_TIM_Base_Start_IT(&htim2)`；
  回调里的 ifdef 也去掉。启动后打印 `[KEY] test ready` 作存活指示。

### 验证

- 六个文件（main/tim/stm32f1xx_it/board/Key/uart_app）`-fsyntax-only` 全零错误零警告。
  未生成 bin、未烧录。

### 遗留

- 实机验收待用户执行，判据见回复；验完删掉 `Key_Test()` 函数和主循环调用。
- 测试只打印六种一次性事件，HOLD 是持续状态故未打印（长按由 LONG/REPEAT 体现）。
- 按键四键（KEY_1~KEY_4 = PA1/4/5/6）用户 19:39 实机验证通过，逐键对号、DOWN/UP/SINGLE 齐全。
  KEY_5(PA7) 用户暂未接线，表已填好待焊。

---

## 2026-12-08 19:46 — 双旋钮 P1.3：修 ADC 通道数 + 移植 Adc_Knob

### 问题

用户实机验证按键通过后要求做双旋钮。查 HAL 源码确认：生成的 `adc.c` 里虽配了 CH0/CH13 两个
Rank，但 `NbrOfConversion=1` + `ScanConvMode=DISABLE` 意味着硬件只转换 Rank1(CH0)，
PC3(CH13) 永远读不到。根因是 .ioc 里 `ADC1.NbrOfConversionFlag=1` 配错。

### 改动

- `ZET6_Project.ioc` — `ADC1.NbrOfConversionFlag` 1 → 2（备份 `.bak_20261208_2`）。
  **需用户 Generate Code 后才进 adc.c**。
- `Application/BSP/Adc_Knob/{Adc_Knob.c,Adc_Knob.h}` — 从 template_c8t6 拷入，
  `ADC_KNOB_NUM` 1 → 2；改掉为 C8T6 写的注释（C8T6 无 PC3，ZET6 有），
  注明 Rank1→s_raw[0](PA0)、Rank2→s_raw[1](PC3) 的对应关系。
- `Core/Src/main.c` — 删掉按键测试的 `Key_Test()`（按键已验收），换成 `Knob_Test()`：
  每 20ms 打一行 `[KNOB] PA0=xxxxmV  PC3=xxxxmV`；include Adc_Knob.h；
  `MX_ADC1_Init()` 之后调 `Adc_Knob_Init()` 做上电校准。

### 验证

- main.c / Adc_Knob.c / board.c / Key.c 四个文件 `-fsyntax-only` 全零错误零警告。
  未生成 bin、未烧录。

### 遗留（关键）

- **用户必须 CubeMX Generate Code**，让 `adc.c` 变成 `NbrOfConversion=2`；否则直接烧录
  PC3 恒为 0，会误判成旋钮坏。生成后确认 adc.c 第 51 行 `NbrOfConversion = 2`。
- 实机验收：转 PA0 只有通道0变、转 PC3 只有通道1变（不串扰）；两ù路量程 0~3300mV；松手稳定。
- 验完删 `Knob_Test()` 和主循环调用。

---

## 2026-12-08 20:05 — 修复双旋钮读数被 PA0 覆盖（F1 扫描模式 EOC 陷阱）

### 问题

用户开扫描模式后两路都有值，但 PA0/PC3 读数完全相同、只有 PA0 能驱动——两路读到同一通道。
根因在 HAL 源码 `stm32f1xx_hal_adc.c:1222-1235` 白纸黑字：F1 扫描模式 + NbrOfConversion>=2 时
**EOC 只在整序列结束时置一次**，不是每通道置一次。`Adc_Knob_Task` 原来连续
Poll+Get 两次的写法在扫描模式下失效，两次都读到 Rank1(PA0)。
注：上一轮我说「这个写法在扫描模式下是对的」是错的，以 HAL 源码为准。

### 改动

- `Application/BSP/Adc_Knob/Adc_Knob.c` — 只改模块代码，不动 CubeMX：
  - 加 `s_knob_ch[]` = {ADC_CHANNEL_0, ADC_CHANNEL_13}，逻辑通道到 ADC 通道的映射。
  - `Adc_Knob_Init()`：运行时把 `hadc1.Init.ScanConvMode` 改回 DISABLE、
    `NbrOfConversion` 改回 1，重新 `HAL_ADC_Init`——绕开扫描模式的 EOC 行为。
  - `Adc_Knob_Task()`：改成逐通道单次转换，每个通道走
    `ConfigChannel(Rank1) → Start → Poll(等EOC) → GetValue → Stop`，单通道模式 EOC 每次都置位。

### 验证

- Adc_Knob.c / main.c `-fsyntax-only` 零错误零警告。未生成 bin、未烧录。

### 遗留

- 实机验收：转 PC3 第二路应独立变化；固定 PA0 转 PC3，PA0 纹丝不动（不串扰判据）。
- 副作用：运行时 ADC 配置与 CubeMX 生成值不同（生成的是 SCAN+2，运行时改成单通道），
  但改动在 USER 模块内，重新 Generate Code 不会冲掉。若以后想用 DMA 采序列，需重写本模块。

---

## 2026-12-08 20:46 — 接入 Modbus 温湿度传感器与 LoRa 上报，清掉旋钮测试代码

### 问题

旋钮验证完，`main.c` 里还挂着 `Knob_Test()` 每 20ms 刷两行毫伏值，会淹没后续采集日志。
同时按《下一阶段计划》要进 T1（Modbus 采集）与 T2（节点→4G 链路，用户选定走 LoRa），
工程里这两块都还没有：`Application/Middle/` 下只有 Key。

另一个隐藏前提：UART4 与 USART1 生成出来都是 115200，
而 485 传感器和 E22 模块都要 9600，不改就是"收不到/乱码"。

### 改动

- `ZET6_Project.ioc` — `UART4.BaudRate=9600`、`USART1.BaudRate=9600` 写入 IPParameters
  （备份 `ZET6_Project.ioc.bak_20261208_3`）。改在 CubeMX 源头而不是 usart.c 生成区，
  否则下次 Generate Code 就被冲回 115200。USART2 保持 115200 当日志口。

- `Application/Middle/Modbus/modbus_rtu.{c,h}` — 从 `template_c8t6` 整份移植，只动三处：
  1. `uart.h` → `uart_app.h`，`MB_UART_CH` 由 `UART_3` 改为 `UART_Modbus`（挂 UART4 PC10/PC11）；
  2. 删掉 `board_config.h` 依赖与 `Board_Rs485_De(1/0)` 两句 —— 赛板 MAX13487 与
     用户手上的 TTL 转 485 模块都是自动收发切换，没有 DE 脚要控；
  3. 头注释改成 ZET6 的三口分配。
  CRC/组帧/校验/非阻塞状态机/自检逻辑一个字未改（模板里已实机验证过）。
  配置沿用现场那台变送器：`MB_SWAP_TH=1`（0x0000 湿度、0x0001 温度）、`MB_HAS_LIGHT=0`。

- `Application/Middle/LoRa/lora.{c,h}` — 新写。接口与帧格式照 `docs/LORA_PLAN.md` 第 7 节：
  `$D,<seq>,<t>,<h>,<mv>\r\n` 上行、`$PING` → `$P,<seq>` 下行；挂 `UART_Network`(USART1) 9600。
  关键取舍：
  1. 不复用 `_draft_lora_20261119` 那份 315 行二进制草稿（AA55+CRC16），按文档结论重写 ——
     改成 ASCII 后那份只剩空壳；且 E22 空口自带 FEC/CRC，应用层不必再叠校验；
  2. 数值格式化不用 `%f`，`lora_put_fixed1()` 按整数拆位拼一位小数，避免拖入软浮点；
  3. `mb->ok_cnt == 0` 时不发帧，否则对面分不清"没采到"和"真的是 0"；
  4. 按 `\n` 逐字节断帧、`\r` 跳过，不假设一次 `Uart_Read` 只给一行（DMA 会粘包）。

- `Core/Src/main.c` — 删 `Knob_Test()` 及其调用；保留 `Adc_Knob_Task()`（LoRa 帧里的 mv 靠它刷新）；
  上电加波特率自检打印、`Modbus_SelfTest()` 结果打印、`LoRa_Init()`；
  主循环改成 `Adc_Knob_Task() → Modbus_Poll() → LoRa_Task()`，另加每 5s 一行 `[STAT]`
  （ok/err/last_err/lora 收发计数）——成功才打 `[MB]`，一条不出时靠这行区分"没响应"和"CRC 错"。

### 验证

- `modbus_rtu.c` / `lora.c` / `main.c` 用 EIDE 自带 arm-none-eabi-gcc 做
  `-fsyntax-only -Wall -Wextra`，三个文件零错误零警告。未生成 bin、未烧录（按约定用户自行编译）。
- EIDE 的 `.eide/eide.yml` 用 `srcDirs: [Core, Drivers, Application]` 递归 glob，
  且会自动为含头文件的目录加 `-I`（旧日志里能看到 `-IApplication/BSP/Board` 等），
  所以新增 Modbus / LoRa 两个目录**不需要改任何构建配置**。
- LoRa 逻辑另外在电脑上用主机 gcc 跑了 6 项单元测试（假 Uart_Write 抓字节）：
  正常值 / 负温度 / 整数位补 0 / 空数据不发 / `$PING` 应答 / 分片到达
  （先 `$PI` 再 `NG\n` 也能拼成一帧）——全部 PASS。

### 遗留

- **用户必须 CubeMX Generate Code**，否则 `usart.c` 里仍是 115200；上电日志
  `[UART] lora(USART1)=115200` 就是没生成的证据。
- 实机验收：① Modbus 接 TTL 转 485 后看 `[MB] raw0= raw1= -> T.. H..`；
  ② 串口助手 9600 接另一片 E22 看每 2s 一行 `$D,...`；③ 发 `$PING` 收 `$P,<seq>`。
- `MB_DEBUG_PRINT` / `LORA_LOG_EN` 目前都是 1，定版前按需改 0。

---

## 2026-12-09 20:45 — 新增蜂鸣器与风扇 PWM 底层，附第五按键验收测试

### 问题

用户要求先补齐底层驱动（业务代码暂不写），点名蜂鸣器、风扇，并顺带验收此前未接线的第五键（PA7）。
两块外设此前完全没代码：`.ioc` 只配了 22 项，PB9 / PC6 / TIM8 均空闲；
第五键虽已在 board 输入表（KEY_4=PA7）且 Key 状态机在跑，但主循环无人调 `Key_Check`。

### 改动

- `Application/BSP/Buzzer/{buzzer.c,buzzer.h}` — 新模块。PB9 推挽输出、低电平响
  （沿用官方同板例程 `调速风扇/HARDWARE/BEEP` 的极性）；提供 `Buzzer_On/Off/Toggle`
  与非阻塞 `Buzzer_Beep(on_ms,off_ms,times)` + `Buzzer_Task()`。
  有效电平抽成 `BUZZER_ACTIVE_LEVEL` 宏：现场若上电常响，改一个宏即可翻极性。
  模块内开 GPIOB 时钟并配引脚，不走 CubeMX，免去重新 Generate Code。

- `Application/BSP/Fan/{fan.c,fan.h}` — 新模块。PC6 = TIM8_CH1，模块内运行时自配
  TIM8（PSC=71 / ARR=999 → 1kHz）+ PC6 复用推挽，不碰 .ioc 与生成区。
  用 PWM1 + 高极性（占空比越大转越快），与 `Fan_SetDuty(0~100)` 百分比口径一致；
  官方例程用 PWM2 是配可调灯的，风扇这样更直观。
  高级定时器主输出 MOE 由 `HAL_TIM_PWM_Start()` 内部自动开，无需手动调。

- `Core/Src/main.c` — include 两个新头；初始化序列加 `Buzzer_Init()` / `Fan_Init()`；
  主循环加 `Buzzer_Task()` 与 `Key5_Test()`。
  `Key5_Test()`：短按 KEY_5 → 蜂鸣 100ms 一次 + 风扇 50% 转 3 秒；双击 → 风扇停。
  一次按键同时验收第五键、蜂鸣器、风扇三样，验完可删本节及调用。

### 验证

- EIDE 自带 arm-none-eabi-gcc 对 `buzzer.c` / `fan.c` / `main.c` 跑
  `-fsyntax-only -Wall -Wextra`，三个文件零错误零警告。
- 静态核对：main.c 中 6 个新调用在两个模块里都有定义；`KEY_5/KEY_SINGLE/KEY_DOUBLE`
  宏在 `Key.h` 中存在。
- 未生成 bin、未烧录（按约定由用户自行编译）。

### 遗留

- **接线须按原理图**：蜂鸣器 PB9（智能节点板 B1+R68）；风扇 OUT1=PC6 → R1(1k) →
  Q1 AO3400A → CN1，风扇另一端接 +5V；第五键 PA7 → 按键 → GND（board 内部上拉）。
  练手板若没焊蜂鸣器/没接风扇，代码照跑但听不到/看不到动，需量 PB9 / PC6 电平验收。
- 第五键此前未焊未接，实机前先确认 PA7 已接线；测试通过后在 main.c 删掉 `Key5_Test()`。
- 用户尚未确认手上是否有风扇与蜂鸣器硬件——软件已就绪，属“待硬件验收”。

---

## 2026-12-09 20:50 — 把蜂鸣器与风扇外设配置写进 .ioc（改源头，不再模块内自配）

### 问题

用户明确要求：以后新增外设一律从 `ZET6_Project.ioc` 配置、由 CubeMX 生成代码，
不再用模块内运行时自配的方式。上一轮的蜂鸣器(PB9)与风扇(TIM8_CH1/PC6)是运行时自配的，
.ioc 里没有对应配置，需要补到源头。

### 改动

- `ZET6_Project.ioc`（备份 `.bak_20261209_2049`）——三处新增：
  1. `Mcu.IP9=TIM8`、`IPNb` 9→10；`Mcu.Pin22=PB9`、`Pin23=PC6`、
     `Pin24=VP_TIM8_VS_ClockSourceINT`、`PinsNb` 22→25。
  2. `PB9`：GPIO_Output、标签 `BEEP`、PinState=SET（空闲不响，对应低有效蜂鸣器）。
     `PC6`：Mode=`PWM Generation CH1`、Signal=`TIM8_CH1`。
  3. `TIM8`：PSC=71 / ARR=999 / CH1=PWM_Generation（1kHz，与 fan.c 运行时值一致）；
     虚拟时钟源 `VP_TIM8_VS_ClockSourceINT`；`functionlistsort` 追加 `9-MX_TIM8_Init`。
- `记忆/MEMORY.md` — 新增工作约定「外设配置一律从 .ioc 加，不再模块内运行时自配」，
  含"改前备份 + 改后结构校验 + Generate Code 后检查衔接"三条。

### 验证

- Python 结构校验：无重复键；Pin0~24 连续且 PinsNb=25；IP0~9 连续且 IPNb=10；
  PB9/PC6/TIM8 各关键键值齐全；functionlistsort 含 MX_TIM8_Init。全部通过。
- 未跑 CubeMX Generate Code（按约定由用户在 IDE 里操作）。

### 遗留（关键）

- **用户必须在 CubeMX 打开 .ioc → Generate Code**，之后 `tim.c/h` 会出现 `htim8`/`MX_TIM8_Init()`，
  `gpio.c` 会出现 `BEEP_Pin/BEEP_GPIO_Port`，`main.c` 初始化序列会多一行 `MX_TIM8_Init()`。
- **Generate Code 后需收尾**：当前 `fan.c`/`buzzer.c` 仍是运行时自配，会与生成的外设重复配置
  （参数一致、暂不崩，但违反"从 .ioc 加"的规矩）。下一步把两个模块改成消费生成的
  `htim8` 与 `BEEP_Pin`，删掉模块内开时钟/配引脚的代码。
- USER CODE 区已确认 KeepUserCode=true，Generate Code 不会冲掉 Buzzer_Init/Fan_Init/Key5_Test 调用。

---

## 2026-12-09 21:20 — 修正 .ioc 里 TIM8_CH1 被 CubeMX 误判为触发输入的问题

### 问题

用户 Generate Code 后检查发现：BEEP 引脚、htim8、USER CODE 都正确保留，
但 TIM8 初始化里只有 `HAL_TIM_Base_Init`、没有 PWM 通道配置，
且 `MX_TIM8_Init` 的 MSP 把 PC6 配成了 `GPIO_MODE_INPUT`。
根因：上次手写的 `.ioc` 里 `PC6.Signal=TIM8_CH1` 被 CubeMX 重新打开后解析成了
`S_TIM8_CH1`（S_ 前缀 = 从模式触发输入），SH 行变成 `TriggerSource_TI1ED`，
于是 TIM8 被当成触发源而非 PWM 输出——PWM 通道键 `TIM8.Channel-1\#PWM_Generation`
虽在文件里，但 CubeMX 不认这个信号组合。

### 改动

- `ZET6_Project.ioc`（备份 `.bak_20261209_2120`）——两处修正：
  1. `PC6.Signal=S_TIM8_CH1` → `PC6.Mode=PWM Generation CH1` + `PC6.Signal=TIM8_CH1`。
  2. `SH.S_TIM8_CH1.0=...,TriggerSource_TI1ED` → `SH.TIM8_CH1.0=TIM8_CH1,PWM`，
     `SH.S_TIM8_CH1.ConfNb` → `SH.TIM8_CH1.ConfNb`。
  - 保留 `TIM8.Channel-1\#PWM_Generation=TIM_CHANNEL_1` 与 PSC71/ARR999。

### 验证

- grep 确认 `S_TIM8_CH1` / `TriggerSource` 零残留；PC6 信号/模式、SH 行、PWM 通道键齐全。
- Python 结构校验：无重复键，Pin0~24 连续且 PinsNb=25。

### 遗留

- **用户需再次 Generate Code**，然后检查 `tim.c` 里 `MX_TIM8_Init` 应出现
  `HAL_TIM_PWM_Init` + `HAL_TIM_PWM_ConfigChannel`，MSP 里 PC6 应为 `GPIO_MODE_AF_PP`
  （当前是 `GPIO_MODE_INPUT`，生成后应改变）。
- 若 CubeMX 仍解析错误，则改用 GUI 手动点选：PC6 → TIM8_CH1 → PWM Generation CH1。
- Generate Code 后仍需收尾：fan.c/buzzer.c 改用 htim8/BEEP_Pin，去掉模块内自配。

---

## 2026-12-09 21:05 — 暂时屏蔽 Modbus 日志（现场没接传感器）

### 问题

用户实机验第五键：蜂鸣器响、日志 `[KEY5] SINGLE -> beep once + fan 50%` / `[KEY5] fan off after 3s`
都正常，但电机不转。排查发现接线问题是用户把电机一端接 5V、一端直接接 PC6——
MCU 引脚带不动电机且有 5V 倒灌风险（已在回复里给出正确接法：需经 MOS 管/驱动模块 + 共地）。
同时用户要求：**当前没接温湿度传感器，先把读温湿度的日志屏蔽**，避免超时噪音干扰验收。

### 改动

- `Core/Src/main.c` 三处（都标注「暂时屏蔽 / 接回传感器后恢复」）：
  1. 上电 `Modbus_SelfTest()` 打印块用 `#if 0` 包起来。
  2. 主循环 `Modbus_Poll();` 注释掉——没接传感器时它每轮超时、err 一直涨。
  3. `[STAT]` 行去掉 mb 三个字段（ok/err/last），只留 lora tx/rx；
     启动提示改为 `[APP] lora(USART1) ready (modbus log muted)`。
  - 没有删 modbus 模块、没有改 .ioc、没有动接线——只屏蔽日志调用，恢复时去掉注释/#if 0 即可。

### 验证

- EIDE arm-none-eabi-gcc 对 `main.c` 跑 `-fsyntax-only -Wall -Wextra`，零错误零警告。
- 未生成 bin、未烧录（按约定用户自行编译）。

### 遗留

- 电机不转是**硬件接线问题**，不是代码问题：PC6 只输出 PWM 信号，必须经 N-MOS（如 AO3400A）
  或驱动模块（TB6612/L298N）才能带电机，且外部电源 GND 要与 MCU GND 共地。
  按用户规矩「接线以原理图为准、改线先请示」，本次只给方案未动硬件。
- 用户需验证 PC6 是否因 5V 倒灌受损：按第五键 3 秒内量 PC6 对 GND，应在 0~3.3V 间变化。
- 接回温湿度传感器后，恢复上述三处屏蔽。

---

## 2026-12-09 21:27 — CubeMX GUI 配置成功，fan/buzzer 收尾统一到生成外设

### 问题

用户在 CubeMX GUI 里手动点选 PC6 → TIM8_CH1 → PWM Generation CH1 并 Generate Code，
验证生成结果正确（`MX_TIM8_Init` 含 `HAL_TIM_PWM_Init` + `HAL_TIM_PWM_ConfigChannel`，
`HAL_TIM_MspPostInit` 把 PC6 配成 `GPIO_MODE_AF_PP`；`gpio.c` 里 BEEP_Pin 已是输出）。
此前 fan.c/buzzer.c 仍是运行时自配，与生成代码重复配置同一外设，需收尾。

### 改动

- `Application/BSP/Fan/fan.c` — 删掉本地 `s_htim8` 与全部开时钟/配 GPIO/配时基代码，
  改用生成代码的 `htim8`（`#include "tim.h"`）；`Fan_Init` 只调 `HAL_TIM_PWM_Start`
  并默认 `Fan_Off()`；占空比映射的 ARR 从 `htim8.Init.Period` 动态读，不再写死 999。
- `Application/BSP/Fan/fan.h` — 删掉 `FAN_PWM_PRESCALER/PERIOD` 两个宏（频率现由 .ioc 管，
  两处定义会漂移）。
- `Application/BSP/Buzzer/buzzer.c` — 删掉开 GPIOB 时钟与 HAL_GPIO_Init，
  三处电平操作改用生成的 `BEEP_Pin/BEEP_GPIO_Port`（`#include "main.h"`）。
- `Core/Src/main.c` — 更新初始化注释，反映"引脚/时基已由 CubeMX 配好"。

### 验证

- 三个 .c 跑 `-fsyntax-only -Wall -Wextra` 全零错误零警告。
- grep 检查 `s_htim8`/`__HAL_RCC_TIM8_CLK_ENABLE`/`FAN_PWM_PRESCALER`/`GPIO_PIN_9` 等自配残留：无。
- 未生成 bin、未烧录（按约定用户自行编译）。

### 遗留

- 需重新编译烧录，复验第五键：蜂鸣器响 + PC6 应有 1.65V（50% 占空比）3 秒后归零。
- 温湿度日志仍屏蔽中，接回传感器后恢复。
- 1.8 寸 LCD、RFID 未动；按新规矩走 .ioc → GUI → Generate Code。

## 2026-12-09 21:40 — 暂时屏蔽 LoRa（用户要求，日志去噪）

### 为什么

用户实机复验第五键通过（日志 `[KEY5] SINGLE -> beep once + fan 50%`、
`[KEY5] fan off after 3s`），确认「收尾统一到生成外设」没弄坏功能。
随后要求「把 LoRa 也暂时屏蔽」——当前不做空口上报，5s 一条的
`[STAT] lora tx=0 rx=0` 纯属噪音，干扰后续调 LCD。

### 改了什么

- `Application/Middle/LoRa/lora.h` — `LORA_ENABLE` 由 `1` 改 `0`。
  模块自带兜底：整段编掉，`LoRa_Init/Task/SendLine/ReportSensor/TxCount/RxCount`
  全部变空实现，收发日志也不打。注释写明日期、原因、恢复方法（只改这一个宏）。
- `Core/Src/main.c` — ① 注释掉 `[APP] lora(USART1) ready` 这句（关了还报 ready 会误导；
  `LoRa_Init()` 调用保留，它已是空函数，恢复时 main.c 无需改）；② 每 5s 的 `[STAT] lora tx/rx`
  整块用 `#if 0` 屏蔽（关掉后恒为 0）。

### 设计取舍

选 lora.h 的总开关而不是在 main.c 里逐处注释：恢复只需改 1 个值，
不会出现「改了 5 处漏 1 处」；且 `.c` 里 `#else` 分支已提供全部空实现，不会链接失败。

### 验证

- `Core/Src/main.c`、`Application/Middle/LoRa/lora.c` 跑 `-fsyntax-only -Wall -Wextra`：
  零错误零警告（EIDE 内置 arm-none-eabi-gcc，cortex-m3/thumb）。
- 未生成 bin、未烧录（按约定用户自行编译）。

### 遗留

- 下次开机日志应只剩 `Hello, ZET6!`、蜂鸣器/风扇行、波特率自检行 + 按键事件，无 lora/STAT 行。
- LoRa 恢复：`lora.h` 的 `LORA_ENABLE` 改回 1，再取消 main.c 里那条 printf 注释。
- 温湿度日志仍屏蔽；1.8 寸 LCD 待屏型号与引脚。

## 2026-12-10 08:45 — 接入 RC522（MFRC522）读卡，软件 SPI + 任务书引脚

### 为什么

第 5 键实机验过、LoRa 已屏蔽，1.8 寸屏卡在「型号 + 引脚」信息上；用户手上有 RC522，
要求在练手板上先跑通读卡。用户明确批准：「帮我把参考例程修改成适合我用的例程，
接线按任务书方案，然后加到我这个工程里，并进行测试」。

### 改了什么

- `ZET6_Project.ioc` — 新增 5 个 GPIO（备份 `ZET6_Project.ioc.bak_20261210_0830`）：
  PC0=RC522_CS（输出，初值高）、PC1=RC522_SCK（输出，初值低）、
  PC2=RC522_RST（输出，初值高）、PB10=RC522_MOSI（输出，初值低）、
  PB11=RC522_MISO（输入，上拉）。`Mcu.PinsNb` 25→30，Pin 编号 0..29 连续。
- `Application/BSP/RC522/rc522.h`（新建）— 引脚表/为什么软 SPI/寄存器与命令字定义、
  对外 4 个接口（Init / ReadVersion / ReadUid / Task）、`RC522_LOG_EN`/`RC522_POLL_MS`/
  `RC522_SPI_DELAY_US` 三个现场可调宏。
- `Application/BSP/RC522/rc522.c`（新建）— 移植参考例程（实验11）的寄存器读写、
  复位、射频配置、寻卡/防冲突/选卡流程；改动四处：
  ① 引脚改为任务书方案；② 延时改用 `Delay_Us`/`Delay_Ms`/`Board_Millis`；
  ③ 删掉例程里 LCD/BEEP/USART 直调与 `GPIOF->BSRR` 那套另一版硬件的宏；
  ④ **复位等待加 50ms 超时**——原例程 `while (ReadRawRC(CommandReg) & 0x10);`
     在 SPI 不通时会死循环，开机就卡死，这是必须修的移植缺陷。
- `Core/Src/main.c` — include `rc522.h`；`(void)RC522_Init();` 放在 Fan_Init 之后；
  主循环加 `RC522_Task();`。

### 设计取舍

- **不做运行时 GPIO 配置**：模式/上下拉/时钟全由 `.ioc` 生成的 `MX_GPIO_Init()` 负责，
  驱动只读写电平，符合「外设从 .ioc 加」的规矩。代价是必须先 Generate Code，
  否则引脚宏不存在——`.c` 里用 `#error` 给出人话提示，而不是让编译器报一堆未定义符号。
- **软 SPI 半周期 2us（约 160kHz）**：杜邦线长或读卡不稳时把 `RC522_SPI_DELAY_US` 加大即可。
- **日志只在事件发生时打**（新卡 / 换卡 / 卡拿走），不是每 300ms 刷一行，
  避免又把日志变噪音（和 LoRa/Modbus 屏蔽的动机一致）。
- **读卡失败默认静默**：天线区没卡是常态，不算错误。

### 验证

- `rc522.c`、`main.c` 跑 `-fsyntax-only -Wall -Wextra`：零错误零警告
  （临时用 `-D` 模拟 Generate Code 后的引脚宏，见日志）。
- `.ioc` 结构校验：Pin 编号 0..29 连续、30 条与 `PinsNb` 一致、无重复键。
- **未生成 bin、未烧录**（按约定用户自行编译）。

### 遗留

- 用户需在 CubeMX 里打开 `ZET6_Project.ioc` → **Generate Code** → EIDE 编译烧录。
- MISO/RST 与 PB11/PC2 的对应关系仍属"任务书值"，若读卡失败先换这两根线（不烧硬件）。
- 上赛板时 PB10/PB11 并着 MAX13487 的 485 收发器，届时注意 485 总线干扰。
- 只做到"读 UID"，借还书等业务逻辑等选题定了再说。

## 2026-12-10 08:56 — RC522 读卡后补发 HALT，修「卡贴着不动也报 card removed」

### 为什么

实机日志出现 UID → card removed → UID 交替，用户确认「卡一直靠近不动也会这样」。
根因是 ISO14443A 的卡被 SELECT 后进入 ACTIVE 态，不再应答寻卡命令（REQA/WUPA），
所以下一次轮询寻不到 → 程序判定"卡被拿走"；但卡仍在射频场内，之后又被重新激活 → 再读到。
不是接线问题，也不是软 SPI 时序问题（UID/CRC/BCC 全部校验通过）。

### 改了什么

- `Application/BSP/RC522/rc522.c` — 新增 `PcdHalt()`（发 0x50 0x00 + CRC），
  在 `RC522_ReadUid()` 选卡成功之后调用。
  HALT 卡不回数据，所以**只发不等应答**（若走收发模式会白等 25ms 超时），
  启动发送后延时 1ms 收尾（4 字节 @106kbps 约 0.4ms），省下 24ms 给主循环。
- `Application/BSP/RC522/rc522.h` — `RC522_ReadUid` 注释补充四步流程与原因。
- 未动 `.ioc`、未动接线、无需重新 Generate Code。

### 原理

HALT 让卡退回 HALT 态，下一次用的 `RC522_PICC_REQALL = 0x52` 正是 WUPA（唤醒）命令，
所以能一直读到。这也是为什么选 0x52 而不是 0x26：0x26(REQA) 唤不醒 HALT 态的卡。

### 验证

- `rc522.c`、`main.c` 跑 `-fsyntax-only -Wall -Wextra` 零错误零警告。
- 未生成 bin、未烧录；等用户实机复验。

### 遗留

- 若换成 0x52 后仍偶发 card removed，下一步给"掉卡判定"加去抖（连续 2 次寻不到才算拿走）。

## 2026-12-10 16:05 — 新增内部 Flash 参数存储（掉电保存，双页 A/B 交替）

### 为什么

下一步要做 4G 上报，设备号、站点码、上报周期、告警阈值必须先能**掉电记住**；
行为本身也不依赖任何新硬件，能立刻实机验收。用户批准「做内部存参吧」。

### 改了什么

- 新建 `Application/BSP/FlashParam/{flash_param.c,flash_param.h}`
  - 存储位置：片内 Flash 最后两页 `0x0807F000`（A）/ `0x0807F800`（B），每页 2KB。
  - 记录格式 32 字节：`magic(4) version(2) length(2) seq(4) payload(16) crc32(4)`。
  - 双页交替：每次保存擦"当前没在用的那页"，另一页始终保留上一份完整数据，
    断电最坏只丢最后一次修改。
  - 上电两页都读，取"有效且 seq 最大"的一条；都无效则用默认值，且**不主动写 Flash**。
  - 编译期断言 `sizeof(fp_record_t)==32`、`sizeof(fp_params_t)==16`，防止编译器填充错位。
  - **程序区越界保护**：用链接脚本的 `_sidata/_sdata/_edata` 算出程序末端，
    若快碰到 `0x0807F000` 就拒绝写入，宁可丢参数不擦掉代码。
  - 写入后**回读逐字节比对**，不信"函数返回 OK"。
- `Core/Src/main.c`：加 include、`FlashParam_Init()` + `FlashParam_Print()`、
  `FlashParam_Test()`（KEY_1 长按 = device_id+1 保存；KEY_2 长按 = 恢复默认）。
- `README.md`：模块表新增 FlashParam 行与 🧪 图例。

### 设计取舍

不用 ST 官方 X-CUBE-EEPROM 库：官方按虚拟地址追加写 + 页面轮换，功能全但状态机复杂。
本工程只需几十字节配置，"整页一条记录 + 双页交替"足够，逻辑一眼可读、出问题好查。
代价是每次保存擦一页（20~40ms，寿命约 1 万次），按键手动配置的频率下绰绰有余。

### 验证

- `flash_param.c`、`main.c` 跑 `-fsyntax-only -Wall -Wextra`：零错误零警告。
- 编译期结构体尺寸断言通过（32 / 16 字节）。
- **未生成 bin、未烧录**；待用户实机验收后再提交推送（按 2026-12-10 新规矩）。

### 遗留

- 待实机验收：首次开机应打印 `[FP] no record, use default`；
  长按 KEY_1 后打印 `[FP] saved: id=2`；**断电重启**后应打印 `[FP] loaded from flash` 且 id 仍为 2。
- 参数结构后续要加字段时**只能追加到末尾**并同步改 `FP_VERSION`，否则老记录判为版本不符。
- 业务层尚未使用这些参数（4G 到货后才会真正读）。

## 2026-12-10 16:15 — 新增 LED1 心跳（500ms 翻转）

### 为什么

板子跑起来只有串口能证明"还活着"，但串口没输出时分不清是"没东西可打"还是"程序卡死"。
用户要求加 LED 心跳。无线电源控制（PA8）暂不做——用户手上没有无线模块硬件。

### 改了什么

- `Core/Src/main.c` — 新增 `Led_Heartbeat_Task()`，在主循环最前面调用，
  用 `Timer_Expired(&t, 500)` + `Board_GPIO_Toggle(LED1)`，非阻塞。
- `README.md` — 新增「运行指示」一节说明灯的语义。

### 设计取舍

- **放主循环，不放定时器中断**：不与 TIM2（按键 1ms 时基）抢优先级、不用改 .ioc；
  且主循环卡死时灯会停住——这正是我们要的诊断信号，放中断里反而看不出来。
- LED 低电平点亮，极性由 `Board` 层的 `Effective_level` 处理，业务层不关心。
- 没有加"开机三连闪"：会阻塞 600ms 拖慢启动，收益不大。

### 验证

- `main.c` 跑 `-fsyntax-only -Wall -Wextra` 零错误零警告。
- **未生成 bin、未烧录**；待用户实机确认灯在匀速闪。
