#include <REG51.H>
#include <intrins.h>
#include "display_hal.h"

typedef unsigned char U8;
sbit ClockPin = P2^0;
sbit DataPin = P2^1;
sbit LatchPin = P2^2;

static volatile U8 frames[64];
static volatile U8 front, ticks;
static volatile bit pending;
static U8 scanIndex;
static U8 code masks[] = {1,2,4,8,16,32,64,128};
static U8 code keys[] = "789/456*123-C0=+";

/* First serial bit reaches Q7. Local Y=0 is Q0. */
#define SHIFT(n) DataPin = (value & (n)) != 0; ClockPin = 1; ClockPin = 0
static void sendByte(U8 value) using 1
{
    SHIFT(128);
    SHIFT(64);
    SHIFT(32);
    SHIFT(16);
    SHIFT(8);
    SHIFT(4);
    SHIFT(2);
    SHIFT(1);
}

void scan(void) interrupt 1 using 1
{
    U8 offset, selectColumn;
    TH0 = 0xfe;
    TL0 = 0x40;
    if (!scanIndex && pending) {
        front ^= 32;
        pending = 0;
    }
    offset = front + scanIndex*2;
    selectColumn = masks[scanIndex & 7];
    /* U5 right, U4 left, U3 lower, U1 upper. */
    sendByte(~frames[offset+1]);
    sendByte(~frames[offset]);
    sendByte((scanIndex >= 8 ? selectColumn : 0));
    sendByte((scanIndex < 8 ? selectColumn : 0));
    LatchPin = 1;
    LatchPin = 0;
    scanIndex = (scanIndex+1) & 15;
    if (scanIndex & 1) ++ticks;
}

void HAL_Init(void)
{
    /* MATRIX-8X8-BLUE: active-high X, active-low Y. */
    ClockPin = 0;
    LatchPin = 0;
    TMOD = 1;
    TH0 = 0xfe;
    TL0 = 0x40;
    ET0 = 1;
    EA = 1;
    TR0 = 1;
}

void HAL_Row(U8 row, unsigned short pixels)
{
    U8 base, bitMask, i;
    /* Each 8x8 tile uses K/A for X and C for Y.
       Build eight scan columns for each half of the screen. */
    base = (front ^ 32) + (row & 8)*2;
    bitMask = masks[row & 7];
    for (i=0; i<8; ++i) {
        if (!(row & 7)) {
            frames[base] = 0;
            frames[base+1] = 0;
        }
        if (pixels & 0x8000) frames[base] |= bitMask;
        if (pixels & 0x0080) frames[base+1] |= bitMask;
        pixels <<= 1;
        base += 2;
    }
}

void HAL_Present(void)
{
    pending = 1;
    while (pending) {}
}

U8 HAL_Ticks(void) { return ticks; }

U8 HAL_Key(void)
{
    U8 row, col, columns;
    for (row=0; row<4; ++row) {
        P1 = ~masks[row];
        _nop_();
        _nop_();
        columns = ~P1;
        P1 = 0xff;
        for (col=0; col<4; ++col)
            if (columns & masks[4+col]) return keys[row*4+col];
    }
    return 0;
}

