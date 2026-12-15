#include <REG51.H>
#include <intrins.h>
#include "extras.h"
typedef unsigned char U8;
sbit dq=P3^0;
sbit ce=P3^1;
sbit io=P3^2;
sbit clk=P3^3;
sbit sda=P3^4;
sbit scl=P3^5;

/* 11.0592 MHz, 12 clocks per machine cycle. */
static void waitCycles(U8 count)
{
    do { _nop_(); } while (--count);
}

static bit resetBus(void)
{
    bit present;
    EA=0;
    dq=0;
    waitCycles(155);
    dq=1;
    waitCycles(18);
    present=!dq;
    EA=1;
    waitCycles(135);
    return present;
}

static U8 oneWire(U8 v)
{
    U8 n=8;
    do {
        EA=0;
        dq=0;
        _nop_();
        dq=v & 1;
        _nop_();
        _nop_();
        _nop_();
        v >>= 1;
        if (dq) v |= 128;
        waitCycles(15);
        dq=1;
        EA=1;
        _nop_();
    } while (--n);
    return v;
}

void HAL_TempStart(void)
{
    if (resetBus()) {
        oneWire(0xcc);
        oneWire(0x44);
    }
}

int HAL_TempRead(void)
{
    U8 low;
    if (!resetBus()) return -32767;
    oneWire(0xcc);
    oneWire(0xbe);
    low=oneWire(255);
    return ((unsigned int)oneWire(255)<<8) | low;
}

/* DS1302 shifts least significant bit first. */
static void rtcSend(U8 v)
{
    U8 n=8;
    do {
        clk=0;
        io=v & 1;
        clk=1;
        v >>= 1;
    } while (--n);
}

static U8 rtcRead(U8 address)
{
    U8 n=8, v=0;
    ce=1;
    rtcSend(address);
    io=1;
    do {
        clk=0;
        v >>= 1;
        if (io) v |= 128;
        clk=1;
    } while (--n);
    ce=0;
    clk=0;
    return v;
}

static void rtcWrite(U8 address,U8 v)
{
    ce=1;
    rtcSend(address);
    rtcSend(v);
    ce=0;
    clk=0;
    io=1;
}

void HAL_SetTestTime(void)
{
    U8 protection = rtcRead(0x8f);
    rtcWrite(0x8e,0);
    rtcWrite(0x80,0x80); /* Halt while setting BCD hours and minutes. */
    rtcWrite(0x84,0x11);
    rtcWrite(0x82,0x59);
    rtcWrite(0x80,0x55);
    rtcWrite(0x8e,protection & 0x80);
}

void HAL_ClockInit(void)
{
    ce=0;
    clk=0;
    if (rtcRead(0x81) & 128) {
        rtcWrite(0x8e,0);
        rtcWrite(0x80,0);
    }
}

U8 HAL_ClockMinute(void) { return rtcRead(0x83); }
U8 HAL_ClockSecond(void) { return rtcRead(0x81); }

/* 24C02B, address 0, one page transaction per save. */
static void start(void)
{
    sda=1;
    scl=1;
    waitCycles(2);
    sda=0;
    waitCycles(2);
    scl=0;
}

static void stop(void)
{
    sda=0;
    scl=1;
    waitCycles(2);
    sda=1;
}

static bit putByte(U8 v)
{
    U8 n=8;
    bit ack;
    do {
        sda=v & 128;
        v <<= 1;
        scl=1;
        waitCycles(1);
        scl=0;
    } while (--n);
    sda=1;
    scl=1;
    waitCycles(1);
    ack=!sda;
    scl=0;
    return ack;
}

static U8 getByte(bit last)
{
    U8 n=8, v=0;
    sda=1;
    do {
        scl=1;
        v <<= 1;
        if (sda) ++v;
        scl=0;
        waitCycles(1);
    } while (--n);
    sda=last;
    scl=1;
    waitCycles(2);
    scl=0;
    return v;
}

unsigned int HAL_Load(void)
{
    U8 high, low, check;
    start();
    if (putByte(0xa0) && putByte(0)) {
        start();
        if (putByte(0xa1)) {
            high=getByte(0);
            low=getByte(0);
            check=getByte(1);
            stop();
            if ((high ^ low ^ 0xa5)==check)
                return ((unsigned int)high<<8) | low;
            return 0xffff;
        }
    }
    stop();
    return 0xffff;
}

void HAL_Save(unsigned int settings)
{
    U8 high=settings>>8, low=settings;
    start();
    if (putByte(0xa0) && putByte(0) && putByte(high) && putByte(low))
        putByte(high ^ low ^ 0xa5);
    stop();
}

