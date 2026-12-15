#include "FanHAL.h"
#include <string.h>
static unsigned char speed=5, running, breeze, actual, preset;
static unsigned int seconds;
static unsigned char wave[]={5,7,9,10,8,6,4,7};
static unsigned char step, sub;
static void update(void)
{
    actual=running ? speed : 0;
    if (running && breeze) actual=(speed*wave[step]+9)/10;
    HAL_Level(actual);
}
static void press(unsigned char k)
{
    switch(k) {
    case 1: running=!running; preset=0; seconds=0; sub=step=0; break;
    case 2: if(speed<10) ++speed; break;
    case 4: if(speed>1) --speed; break;
    case 8: breeze=!breeze; step=0; break;
    case 16:
        if(!running) return;
        if(++preset>3) preset=0;
        seconds=30u*preset;
        sub=0;
        break;
    }
    update();
}
static void two(char *p,unsigned char n)
{
    p[0]='0'+n/10; p[1]='0'+n%10;
}
static void show(void)
{
    char line[17];
    strcpy(line,"STOP FIX  LV:00 ");
    if(running) memcpy(line,"RUN ",4);
    if(breeze) memcpy(line+5,"NAT",3);
    two(line+13,speed);
    HAL_Line(0,line);
    strcpy(line,"OUT:00 OFF:--s  ");
    two(line+4,actual);
    if(seconds) two(line+11,(unsigned char)seconds);
    HAL_Line(1,line);
}
void main(void)
{
    unsigned char now,last,raw,prev=0,stable=0;
    unsigned char dirty=1;
    HAL_Init();
    last=HAL_Ticks10ms();
    for(;;) {
        now=HAL_Ticks10ms();
        if(now!=last) {
            while(last!=now) {
                ++last;
                if(running && ++sub==100) {
                    sub=0;
                    if(seconds && --seconds==0) {running=0; preset=0;}
                    if(breeze) step=(step+1)&7;
                    update(); dirty=1;
                }
            }
            raw=HAL_Keys();
            if(raw==prev && raw!=stable) {
                stable=raw;
                if(raw) {press(raw); dirty=1;}
            }
            prev=raw;
        }
        if(dirty) {dirty=0; show();}
    }
}
