/**
  * 蜂鸣器底层：PB9 推挽输出，低电平响（沿用官方同板例程 BEEP 的极性）
  *
  * 为什么独立成模块：和 LED/按键一样属于板级外设，上层只调 On/Off/Beep，
  * 换板子只改本文件的宏，不动业务代码。
  * 副作用：占用 PB9。该脚在智能节点/4G 节点原理图是蜂鸣器，练手板若没焊蜂鸣器，
  * 代码照常跑、只是听不到响——验收时用万用表量 PB9 电平即可。
  */
#ifndef __BUZZER_H
#define __BUZZER_H

#include <stdint.h>
#include "stdbool.h"

/* 有效电平：官方例程 BEEP_ON = GPIO_ResetBits（低电平响）。
   若现场蜂鸣器极性相反（上电一直响），把这句改成 GPIO_PIN_SET 即可，其余不动。 */
#define BUZZER_ACTIVE_LEVEL   GPIO_PIN_RESET
#define BUZZER_IDLE_LEVEL     GPIO_PIN_SET

void Buzzer_Init(void);
void Buzzer_On(void);
void Buzzer_Off(void);
void Buzzer_Toggle(void);

/**
  * 函    数：非阻塞蜂鸣 N 声
  * 参    数：on_ms 响的毫秒；off_ms 停的毫秒；times 响几次
  * 返 回 值：无
  * 注    意：主循环每轮调 Buzzer_Task() 推进；不阻塞，LED/串口照常跑。
  */
void Buzzer_Beep(uint16_t on_ms, uint16_t off_ms, uint8_t times);
void Buzzer_Task(void);

#endif /* __BUZZER_H */
