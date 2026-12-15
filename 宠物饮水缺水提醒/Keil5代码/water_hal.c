#include "water_hal.h"
#include <REG51.H>
#include <intrins.h>

sbit LCD_RS = P2^0;
sbit LCD_EN = P2^1;
sbit LED_N = P2^2;
sbit BUZZER_N = P2^3;
sbit ADC_WR = P3^5;
sbit ADC_RD = P3^6;
sbit ADC_INTR = P3^7;

void HAL_DelayMs(unsigned int ms)
{
    while (ms--) {
        TR0 = 0;
        TH0 = 0xFC;
        TL0 = 0x66;
        TF0 = 0;
        TR0 = 1;
        while (!TF0) { }
    }
    TR0 = 0;
}

static void lcd_nibble(unsigned char value)
{
    P2 = (P2 & 0x0F) | (value & 0xF0);
    LCD_EN = 1;
    _nop_();
    LCD_EN = 0;
}

static void lcd_byte(unsigned char value, bit data_mode)
{
    LCD_RS = data_mode;
    lcd_nibble(value);
    lcd_nibble(value << 4);
    HAL_DelayMs(1);
}

static void lcd_init(void)
{
    HAL_DelayMs(30);
    lcd_nibble(0x30);
    HAL_DelayMs(5);
    lcd_nibble(0x30);
    HAL_DelayMs(1);
    lcd_nibble(0x30);
    HAL_DelayMs(1);
    lcd_nibble(0x20);
    HAL_DelayMs(1);
    lcd_byte(0x28, 0);
    lcd_byte(0x0C, 0);
    lcd_byte(0x06, 0);
    lcd_byte(0x01, 0);
    HAL_DelayMs(2);
}

void HAL_DisplayLine(unsigned char line, const char code *message)
{
    lcd_byte(line == 0 ? 0x80 : 0xC0, 0);
    while (*message) {
        lcd_byte(*message++, 1);
    }
}

bit HAL_ReadWaterSample(unsigned char *sample)
{
    ADC_WR = 0;
    _nop_();
    ADC_WR = 1;

    /* Allow about 5 ms for conversion and recover on a missing INTR. */
    TR0 = 0;
    TH0 = 0xEE;
    TL0 = 0x00;
    TF0 = 0;
    TR0 = 1;
    while (ADC_INTR && !TF0) { }
    TR0 = 0;
    if (ADC_INTR) {
        return 0;
    }

    ADC_RD = 0;
    _nop_();
    *sample = P0;
    ADC_RD = 1;
    return 1;
}

void HAL_Init(void)
{
    P0 = 0xFF;
    P2 = 0x0C;
    P3 = 0xFF;
    TMOD = 0x01;
    lcd_init();
}

void HAL_SetAlarm(bit enabled)
{
    LED_N = !enabled;
    BUZZER_N = !enabled;
}
