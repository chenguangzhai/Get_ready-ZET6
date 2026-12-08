/**
  * ADC 旋钮：电位器电压采集
  *
  * 分工：
  *   Core/Src/adc.c  CubeMX 生成，只负责「ADC1 外设怎么配」
  *   本文件          负责「每 20ms 采一次、滤个波、换算成毫伏」
  *
  * 为什么要滤波：电位器这类器件的滑臂在静止时也会有 ±1~2 LSB 的抖动，
  * 直接拿去显示，末位会一直跳。一阶低通（新值占 1/4）足够，且不占内存。
  *
 * 本版用于 ZET6(LQFP144)：两路旋钮 PA0=ADC1_IN0、PC3=ADC1_IN13，
 * 对应赛板原理图的两路 ADC 旋钮。ZET6 引出了 PC3，C8T6(LQFP48) 没有。
 * 通道顺序与 CubeMX 的 Rank 一致：Rank1=CH0(PA0)、Rank2=CH13(PC3)。
 */
#ifndef __ADC_KNOB_H
#define __ADC_KNOB_H

#include <stdint.h>

/* 通道数：0=PA0(旋钮1)、1=PC3(旋钮2)。
   必须与 adc.c 的 NbrOfConversion 以及 Rank 顺序一致：Rank1 进 s_raw[0]，Rank2 进 s_raw[1]。 */
#define ADC_KNOB_NUM    2U

/**
  * 函    数：初始化 —— ADC 上电校准 + 清零滤波状态
  * 参    数：无
  * 返 回 值：无
  * 注    意：必须在 MX_ADC1_Init() 之后调用。
  *           F1 的 ADC 每次上电都要校准一次，不校准读数会整体偏移几十个 LSB。
  */
void Adc_Knob_Init(void);

/**
  * 函    数：主循环轮询 —— 每 20ms 采一轮
  * 参    数：无
  * 返 回 值：1 = 本轮采到了新值（调用方据此决定要不要重算/刷新显示）
  *           0 = 还没到采样时刻
  * 注    意：非阻塞。采样本身约 6us（(55.5+12.5) 周期 @12MHz），
  *           对主循环无感。
  */
uint8_t Adc_Knob_Task(void);

/**
  * 函    数：取原始值
  * 参    数：idx —— 0 = PA0 那一路
  * 返 回 值：滤波后的 12 位值 0~4095，越界返回 0
  */
uint16_t Adc_Knob_Raw(uint8_t idx);

/**
  * 函    数：取电压
  * 参    数：idx —— 同上
  * 返 回 值：毫伏 0~3300，越界返回 0
  * 注    意：按 3.3V 参考算。若板上用的是外部基准，改 ADC_VREF_MV 即可。
  */
uint16_t Adc_Knob_MilliVolt(uint8_t idx);

#endif /* __ADC_KNOB_H */
