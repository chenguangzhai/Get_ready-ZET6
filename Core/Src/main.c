/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "dma.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "board.h"
#include "uart_app.h"
#include "Key.h"       /* 七态按键状态机：由 TIM2 的 1ms 中断驱动 */
#include "Adc_Knob.h"  /* 双路旋钮采样：PA0 / PC3 */
#include "modbus_rtu.h" /* 温湿度传感器：UART4(PC10/PC11) + 9600 */
#include "lora.h"      /* LoRa 上报：USART1(PA9/PA10) + 9600；4G 验收期间 LORA_ENABLE=0 且拔线 */
#include "ml307.h"     /* 4G：USART1(PA9/PA10) + 115200，ML307C AT+MQTT */
#include "buzzer.h"    /* 蜂鸣器：PB9，低电平响 */
#include "fan.h"       /* 风扇 PWM：PC6 = TIM8_CH1 */
#include "rc522.h"     /* RFID：软件 SPI，PC0(CS)/PC1(SCK)/PB10(MOSI)/PB11(MISO)/PC2(RST) */
#include "flash_param.h" /* 掉电保存参数：片内 Flash 最后两页，A/B 交替 */
#include "cli.h"        /* 串口命令台：从日志口收行并分发到各模块 */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* 第五键（KEY_5 = PA7）验收测试：验完可删本节与 while 里的 Key5_Test() 调用。
   为什么单独测第五键：前四个键已实机验过，只有 PA7 之前没焊/没接线。
   设计取舍：短按 → 蜂鸣器响一声 + 风扇转 3 秒；双击 → 风扇停。
   这样一次按键就能同时验收「第五键 + 蜂鸣器 + 风扇」三样，不用额外测试命令。 */
static void Key5_Test(void)
{
  static uint32_t fan_off_at;
  static uint8_t  fan_running;

  /* 风扇定时停：非阻塞，用差值法判到点，不耽误其他任务 */
  if (fan_running != 0U)
  {
    if ((uint32_t)(Board_Millis() - fan_off_at) >= 3000U)
    {
      Fan_Off();
      fan_running = 0U;
      printf("[KEY5] fan off after 3s\r\n");
    }
  }

  if (Key_Check(KEY_5, KEY_SINGLE))
  {
    printf("[KEY5] SINGLE -> beep once + fan 50%%\r\n");
    Buzzer_Beep(100U, 0U, 1U);   /* 响 100ms 一次 */
    Fan_SetDuty(50U);            /* 半速 */
    fan_off_at  = Board_Millis();
    fan_running = 1U;
  }

  if (Key_Check(KEY_5, KEY_DOUBLE))
  {
    printf("[KEY5] DOUBLE -> fan stop\r\n");
    Fan_Off();
    fan_running = 0U;
  }
}

/* ===== 掉电参数验收测试 =====
   为什么用按键而不是自动跑：Flash 擦写会停顿 20~40ms，必须由人手在"确知没在干别的"
   的时刻触发，否则可能打断串口收数。这也让"改值 → 断电 → 上电"这条验收链完全可控。
     KEY_1(PA1，第 1 个键)长按：device_id + 1 并保存
     KEY_2(PA4，第 2 个键)长按：恢复默认并保存
   验完这节可以删，只保留 FlashParam_Init/Print。 */
static void FlashParam_Test(void)
{
  if (Key_Check(KEY_1, KEY_LONG))
  {
    fp_params_t p = *FlashParam_Get();      /* 复制一份再改，不动内部缓存 */

    p.device_id++;
    if (p.device_id == 0U)
    {
      p.device_id = 1U;                     /* 0 是保留值，回绕到 1 */
    }

    if (FlashParam_Set(&p) != 0U)
    {
      printf("[FP] saved: id=%u\r\n", (unsigned)p.device_id);
      FlashParam_Print();
    }
    else
    {
      printf("[FP] save FAILED (flash protected or erase error)\r\n");
    }
  }

  if (Key_Check(KEY_2, KEY_LONG))
  {
    if (FlashParam_ResetToDefault() != 0U)
    {
      printf("[FP] reset to default ok\r\n");
      FlashParam_Print();
    }
    else
    {
      printf("[FP] reset FAILED\r\n");
    }
  }
}

/* ===== LED 心跳 =====
   为什么放主循环而不是定时器中断：
   1) 不跟 TIM2（按键 1ms 时基）抢优先级，也不用改 .ioc；
   2) 更重要的诊断价值——**主循环一旦卡死在某个 while 里，灯就停在某个状态不动**。
      串口卡死时你看不出"是没打印"还是"压根没跑"，但灯不再闪就一目了然。
   500ms 翻转一次 = 一秒一个完整明暗周期，肉眼刚好能看清又不晃眼。
   LED 低电平点亮，具体极性由 Board 层的 Effective_level 负责，这里不用管。 */
static void Led_Heartbeat_Task(void)
{
  static uint32_t t_beat;

  if (Timer_Expired(&t_beat, 500U) != 0U)
  {
    Board_GPIO_Toggle(LED1);
  }
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_UART4_Init();
  MX_USART1_UART_Init();
  MX_USART2_UART_Init();
  MX_TIM2_Init();
  MX_ADC1_Init();
  MX_TIM8_Init();
  MX_UART5_Init();
  /* USER CODE BEGIN 2 */
  Uart_Init();
  printf("Hello, ZET6!\r\n");

  /* 启动 TIM2 的 1ms 中断驱动 Key_Tick()。
     tim.h/htim2 已由 CubeMX Generate Code 生成（MX_TIM2_Init 在上方初始化序列），
     原先的 __has_include 条件编译已无必要，直接启动。 */
  HAL_TIM_Base_Start_IT(&htim2);

  /* 双路旋钮：必须在 MX_ADC1_Init() 之后调，做一次 ADC 上电校准。 */
  Adc_Knob_Init();

  /* 蜂鸣器 PB9 + 风扇 PWM(PC6/TIM8)：引脚/时基已由 CubeMX 生成代码配好
     （MX_GPIO_Init / MX_TIM8_Init 在上方初始化序列），这里只启动外设。 */
  Buzzer_Init();
  Fan_Init();
  printf("[APP] buzzer(PB9) + fan(PC6/TIM8) ready\r\n");

  /* RC522 读卡模块：引脚模式由 MX_GPIO_Init() 配（.ioc 已配 PC0/PC1/PC2/PB10/PB11），
     这里只做芯片复位 + 配 ISO14443A + 读版本号自检。
     返回值不用：读不到芯片时它已经在日志里说清楚了，主循环照常跑，
     不会因为模块没插就让整块板子卡住（原例程的 while 死等会）。 */
  (void)RC522_Init();

  /* 掉电参数：上电从片内 Flash 最后两页载入（A/B 交替，取 seq 最新的有效记录）。
     没有有效记录时用默认值，并**不主动写 Flash**——没改过配置不消耗擦写寿命。
     必须在 printf 可用（Uart_Init）之后调用，它内部会打一行来源说明。 */
  (void)FlashParam_Init();
  FlashParam_Print();

  /* 波特率自检：一眼看出 .ioc 有没有重新 Generate Code。
     485 传感器(LoRa 停用期间) 是 9600，4G(ML307C) 是 115200；
     这里要是还是老值，说明 CubeMX 没重新生成，通讯必然不通/乱码。 */
  printf("[UART] debug(USART2)=%u ml307(USART1)=%u modbus(UART4)=%u\r\n",
         (unsigned)huart2.Init.BaudRate,
         (unsigned)huart1.Init.BaudRate,
         (unsigned)huart4.Init.BaudRate);

  /* Modbus 上电自检：暂时屏蔽——当前没接温湿度传感器，自检结果和后续
     超时日志都是噪音，干扰蜂鸣器/电机/第五键的验收。接回传感器后恢复本节。 */
#if 0
  {
    int mb_ret = Modbus_SelfTest();

    printf("[MB] selftest %s (%d)\r\n", (mb_ret == 0) ? "PASS" : "FAIL", mb_ret);
  }
#endif

  /* LoRa 暂时屏蔽（2026-12-11 20:35，给 4G 让串口）：lora.h 的 LORA_ENABLE 已置 0，
     LoRa_Init / LoRa_Task 都是空函数，所以这两处调用留着也不会发帧。
     ⚠ 硬件上要把 E22 模块的线从 PA9/PA10 拔掉，否则会和 ML307C 抢同一个串口。
     "ready" 这句日志保持注释——关了还报 ready 会误导。
     恢复：4G 验收通过后把 LoRa 挪到 UART5(PC12/PD2)，按归档方案
          `记忆/归档/2026-12-11-WiFi-LoRa归位.md` 给 uart_app 加 UART5 通道并支持
          中断接收（UART4_RX 和 UART5_RX 共用 DMA2_Channel3，不能都用 DMA），
          再改 lora.h 的 LORA_ENABLE=1 / LORA_UART_CH，最后取消下面 printf 注释。 */
  LoRa_Init();
  /* printf("[APP] lora(USART1) ready (modbus log muted)\r\n"); */

  /* 串口命令台：从日志口(USART2)收 "命令 参数" 形式的行。
     必须在 Uart_Init 与 FlashParam_Init 之后，它初始化时要读参数。 */
  Cli_Init();

  /* 4G（ML307C）挂在 USART1（PA9=TX / PA10=RX），115200。
     必须在 MX_USART1_UART_Init() 与 Uart_Init() 之后：这里只清零状态并清空收队列，
     由 Uart_Init 启动的 DMA1_Channel5 环形接收负责收 AT 响应（不另写中断）。
     裸模块直接上电，不控 PWRKEY；上电约 3s 后状态机才开始探活。 */
  Ml307_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    Cli_Task();        /* 命令台：只处理已收到的字节，收不满一行立即返回 */
    Led_Heartbeat_Task(); /* LED1 每 500ms 翻转：板子活着的肉眼信号，卡死则停 */
    Adc_Knob_Task();   /* 旋钮：每 20ms 采一轮，LoRa 帧里的 mv 取的就是它 */
    Modbus_Poll();     /* Modbus：UART4 温湿度传感器，非阻塞轮询；4G 上报取它的最新值
                          （2026-12-11 真数据替换演示值，传感器已接好） */
    LoRa_Task();       /* LoRa：收 $PING 回 $P,<seq>；每 2s 上报一帧 $D */
    Ml307_Task();      /* 4G：攒行 + AT 状态机；READY 后每 2s 发一条上报 JSON */
    RC522_Task();      /* RFID：每 300ms 寻一次卡，读到新卡/换卡/拿开才打印 */
    FlashParam_Test(); /* 掉电参数测试：KEY_1 长按 +1 保存，KEY_2 长按恢复默认 */
    Buzzer_Task();     /* 蜂鸣器：推进非阻塞蜂鸣状态机 */
    Key5_Test();       /* 第五键测试：验 PA7 是否接好，按下时响一声+风扇转 3 秒 */

    /* 每 5s 的体检行暂时整块屏蔽（2026-12-09 21:38）：
       LoRa 关掉后 tx/rx 恒为 0，Modbus 也没接传感器，这行全是 0、纯噪音。
       恢复：去掉下面的 #if 0 / #endif，并按需补回 mb 字段。 */
#if 0
    {
      static uint32_t t_stat;
      if (Timer_Expired(&t_stat, 5000U))
      {
        printf("[STAT] lora tx=%lu rx=%lu\r\n",
               (unsigned long)LoRa_TxCount(),
               (unsigned long)LoRa_RxCount());
      }
    }
#endif

    Board_Watchdog_Feed();  /* 喂狗放最后：这一圈所有任务都跑完才算"活着" */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
/* 1ms 周期回调：只有 TIM2 触发时才喂给按键状态机。
   Key_Tick 内部 20 分频 -> 每 20ms 扫一次键，消抖和单击/双击/长按计时都基于这个 1ms 基准。 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if(htim->Instance == TIM2)
  {
    Key_Tick();
  }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
