#ifndef EXTRAS_H
#define EXTRAS_H
void HAL_SetTestTime(void);
void HAL_ClockInit(void);
unsigned char HAL_ClockMinute(void);
unsigned char HAL_ClockSecond(void);
void HAL_TempStart(void);
int HAL_TempRead(void);
unsigned int HAL_Load(void);
void HAL_Save(unsigned int settings);
#endif
