#ifndef __MAIN_H
#define __MAIN_H
#include "stm32f10x.h"

extern volatile uint8_t refreshFlag, uartReportFlag, keyFlag;
extern uint8_t startFlag, setFlag, alarmFlag;
extern int16_t setTemp;

void Display_Temp(void);
void UART_ReportTemperature(void);
#endif
