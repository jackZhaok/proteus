#ifndef FAN_HAL_H
#define FAN_HAL_H
void HAL_Init(void);
unsigned char HAL_Ticks10ms(void);
unsigned char HAL_Keys(void);
void HAL_Level(unsigned char level);
void HAL_Line(unsigned char row, char *str);
#endif
