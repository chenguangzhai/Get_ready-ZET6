# CHANGELOG — ZET6_Project

本文件记录每次代码改动的「为什么」，代码细节交给 git / 编辑器历史。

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
