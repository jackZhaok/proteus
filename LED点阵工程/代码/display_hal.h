#ifndef DISPLAY_HAL_H
#define DISPLAY_HAL_H
void HAL_Init(void);
void HAL_Row(unsigned char row, unsigned short pixels);
void HAL_Present(void);
unsigned char HAL_Key(void);
unsigned char HAL_Ticks(void);
#endif
