#ifndef __BSP_DELAY_H
#define __BSP_DELAY_H

#include "stm32f10x.h"
#include "stm32f10x_it.h"

#define SYSCLK 72 //指明CPU工作频率
#define A 9 //一次循环所花的周期数
#define B 3 //调用、初始化、返回总共所用的周期数
#define DelayUs(nus) wait(((nus)*(SYSCLK)-(B))/(A))

void TimingDelay_Decrement(void);
void wait(uint32_t n);
// void DelayUs(__IO uint32_t nTime);
void delay_10us(__IO uint32_t nTime);
void delay_ms(__IO uint16_t nTime);
// void Delay_Init(void);

#endif /* __BSP_DELAY_H */

