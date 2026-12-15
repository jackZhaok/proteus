#include <REG51.H>
#include <intrins.h>

/* Wiring: 12MHz, classic 12-clock AT89C51.
 * P2.0 -> L293D EN1; P2.1 -> IN1; P2.2 -> IN2.
 * LCD: P0 -> D0..D7; P2.3 -> RS; P2.4 -> E; RW -> GND.
 * Keys P1.0..P1.4 -> GND: power, up, down, breeze, timer.
 * Encoder Q1 -> P3.2/INT0; model PPR = 24.
 */
sbit EN = P2^0;
sbit IN1 = P2^1;
sbit IN2 = P2^2;
sbit RS = P2^3;
sbit LE = P2^4;

void delay_ms(unsigned int ms)
{
    unsigned int i;
    while (ms--)
        for (i = 0; i < 120; i++) _nop_();
}

void lcd_write(unsigned char value, unsigned char data_flag)
{
    LE = 0;
    RS = data_flag;
    P0 = value;
    _nop_();
    _nop_();
    LE = 1;
    _nop_();
    _nop_();
    _nop_();
    _nop_();
    LE = 0;
    delay_ms(1);
}

void lcd_init(void)
{
    RS = 0;
    LE = 0;
    delay_ms(30);
    lcd_write(0x38, 0);
    delay_ms(5);
    lcd_write(0x38, 0);
    lcd_write(0x38, 0);
    lcd_write(0x08, 0);
    lcd_write(0x01, 0);
    delay_ms(5);
    lcd_write(0x06, 0);
    lcd_write(0x0C, 0);
}

#include "FanHAL.h"
static volatile unsigned char ticks, width;
/* 12MHz / 12, 250us auto reload, 40 steps per period */
void timer_isr(void) interrupt 1 using 1
{
    static unsigned char phase;
    EN = (phase < width);
    if (++phase == 40) { phase=0; ++ticks; }
}
void HAL_Init(void)
{
    EN=0; IN1=1; IN2=0;
    P1=0xff;
    lcd_init();
    TMOD=0x02;
    TH0=6; TL0=6;
    ET0=1; EA=1; TR0=1;
}
unsigned char HAL_Ticks10ms(void) { return ticks; }
unsigned char HAL_Keys(void) { return (~P1)&31; }
void HAL_Level(unsigned char level) { width=level*4; }
void HAL_Line(unsigned char row, char *str)
{
    lcd_write(row ? 0xc0 : 0x80,0);
    while (*str) lcd_write(*str++,1);
}
