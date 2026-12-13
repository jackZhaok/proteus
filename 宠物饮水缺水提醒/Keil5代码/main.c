#include <REG51.H>
#include <intrins.h>

sbit LCD_RS = P2^0;
sbit LCD_EN = P2^1;
sbit LED_N = P2^2;
sbit BUZZER_N = P2^3;
sbit ADC_WR = P3^5;
sbit ADC_RD = P3^6;
sbit ADC_INTR = P3^7;

#define LOW_LIMIT 51
#define RECOVERY_LIMIT 64

static void delay_ms(unsigned int ms)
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
    delay_ms(1);
}

static void lcd_init(void)
{
    delay_ms(30);
    lcd_nibble(0x30);
    delay_ms(5);
    lcd_nibble(0x30);
    delay_ms(1);
    lcd_nibble(0x30);
    delay_ms(1);
    lcd_nibble(0x20);
    delay_ms(1);
    lcd_byte(0x28, 0);
    lcd_byte(0x0C, 0);
    lcd_byte(0x06, 0);
    lcd_byte(0x01, 0);
    delay_ms(2);
}

static void lcd_line(unsigned char address, const char code *message)
{
    lcd_byte(address, 0);
    while (*message) {
        lcd_byte(*message++, 1);
    }
}

static bit adc_read(unsigned char *sample)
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

void main(void)
{
    unsigned char sample;
    unsigned char display_state = 0xFF;
    unsigned char next_state;
    bit low_water = 0;

    P0 = 0xFF;
    P2 = 0x0C;
    P3 = 0xFF;
    TMOD = 0x01;
    lcd_init();
    lcd_line(0x80, "PET WATER LEVEL ");

    while (1) {
        if (adc_read(&sample)) {
            if (sample < LOW_LIMIT) {
                low_water = 1;
            } else if (sample >= RECOVERY_LIMIT) {
                low_water = 0;
            }
            next_state = low_water ? 1 : 0;
        } else {
            next_state = 2;
        }

        LED_N = next_state != 1;
        BUZZER_N = next_state != 1;

        if (next_state != display_state) {
            if (next_state == 2) {
                lcd_line(0xC0, "ADC ERROR       ");
            } else if (next_state == 1) {
                lcd_line(0xC0, "LOW WATER       ");
            } else {
                lcd_line(0xC0, "WATER OK        ");
            }
            display_state = next_state;
        }
        delay_ms(50);
    }
}
