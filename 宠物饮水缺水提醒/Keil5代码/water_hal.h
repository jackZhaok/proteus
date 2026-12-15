#ifndef WATER_HAL_H
#define WATER_HAL_H

/* Board HAL for AT89C51 at 11.0592 MHz. */
void HAL_Init(void);
void HAL_DelayMs(unsigned int ms);

/* Read one ADC0804 sample. Returns 0 if conversion times out. */
bit HAL_ReadWaterSample(unsigned char *sample);

/* Write a NUL-terminated code-memory string to LCD line 0 or 1. */
void HAL_DisplayLine(unsigned char line, const char code *message);

/* Control the LED and buzzer together. */
void HAL_SetAlarm(bit enabled);

#endif
