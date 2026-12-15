#include "stm32f10x.h"
#include "recorder.h"
#include <string.h>
#define SCL GPIO_Pin_8
#define SDA GPIO_Pin_9
#define RTC_ADDR 0xd0
#define MEM 0xa0
static void line(uint16_t pin,int high){
 volatile unsigned n;
 GPIO_WriteBit(GPIOB,pin,high?Bit_SET:Bit_RESET);
 for(n=0;n<5;n++){}
}
static void start(void){
 line(SDA,1);line(SCL,1);line(SDA,0);line(SCL,0);
}
static void stop(void){
 line(SDA,0);line(SCL,1);line(SDA,1);
}
void bus_init(void){
 GPIO_InitTypeDef g={SCL|SDA,GPIO_Speed_2MHz,GPIO_Mode_Out_OD};
 unsigned i;
 GPIO_SetBits(GPIOB,SCL|SDA);
 GPIO_Init(GPIOB,&g);
 for(i=0;i<9;i++){line(SCL,0);line(SCL,1);}
 stop();
}
static int put(uint8_t b){
 int i,ok;
 for(i=7;i>=0;i--){line(SDA,b&(1<<i));line(SCL,1);line(SCL,0);}
 line(SDA,1);line(SCL,1);
 ok=!GPIO_ReadInputDataBit(GPIOB,SDA);
 line(SCL,0);
 return ok;
}
static uint8_t get(int last){
 unsigned i,b=0;
 line(SDA,1);
 for(i=0;i<8;i++){
  line(SCL,1); b=b*2+GPIO_ReadInputDataBit(GPIOB,SDA);line(SCL,0);
 }
 line(SDA,last);line(SCL,1);line(SCL,0);line(SDA,1);
 return b;
}
static int transfer(unsigned chip,unsigned addr,uint8_t *p,unsigned n,int read){
 int ok;
 start();
 ok=put(chip);
 if(ok && chip==MEM)ok=put(addr>>8);
 if(ok)ok=put(addr);
 if(ok && read){start();ok=put(chip+1);}
 while(ok && n){
  n--;
  if(read)*p=get(!n);else ok=put(*p);
  p++;
 }
 stop();
 return ok;
}
int clock_set(uint8_t *t){return transfer(RTC_ADDR,0,t,7,0);}
int clock_read(uint8_t *t){
 unsigned h;
 if(!transfer(RTC_ADDR,0,t,7,1))return 0;
 if(t[0]&128){t[0]&=127;if(!transfer(RTC_ADDR,0,t,1,0))return 0;}
 if(t[2]&64){
  h=((t[2]>>4)&1)*10+(t[2]&15);
  h=h%12+((t[2]&32)?12:0);t[2]=h/10*16+h%10;
 }
 return t[0]<=0x59 && t[1]<=0x59 && t[2]<=0x23 && t[4] && t[4]<=0x31 && t[5] && t[5]<=0x12;
}
typedef char check_record_size[sizeof(Record)==16?1:-1];
static uint32_t head[2];
unsigned capacity(unsigned e){return e?512:3584;}
uint32_t latest(unsigned e){return head[e];}
static unsigned address(unsigned e,uint32_t id){
 return (e?0xe000:0)+((id-1)%capacity(e))*16;
}
static uint16_t crc16(Record *r){
 uint8_t *p=(uint8_t*)r;
 unsigned i,j;
 uint16_t c=0xffff;
 for(i=0;i<14;i++){
  c^=p[i];
  for(j=0;j<8;j++)c=(c>>1)^((c&1)?0xa001:0);
 }
 return c;
}
static int read_slot(unsigned e,uint32_t id,Record *r){
 if(!transfer(MEM,address(e,id),(uint8_t*)r,16,1))return -1;
 return (*r).id && (*r).event==e && (*r).crc==crc16(r) && address(e,(*r).id)==address(e,id);
}
int fetch(unsigned e,uint32_t id,Record *r){
 return read_slot(e,id,r)==1 && (*r).id==id;
}
/* In a circular log, IDs increase until the wrap point. */
int restore(void){
 unsigned e,lo,hi,mid;
 int ok;
 Record r;
 for(e=0;e<2;e++){
  ok=read_slot(e,1,&r);
  if(ok<0)return 0;
  head[e]=ok?r.id:0;
  if(!ok){
   ok=read_slot(e,capacity(e),&r);
   if(ok<0)return 0;
   if(ok)head[e]=r.id;
   continue;
  }
  lo=1;hi=capacity(e)+1;
  while(hi-lo>1){
   mid=(hi+lo)/2;
   ok=read_slot(e,mid,&r);
   if(ok<0)return 0;
   if(ok && r.id>head[e]){lo=mid;head[e]=r.id;}
   else hi=mid;
  }
 }
 return 1;
}
int append_record(Record r){
 unsigned e=r.event;
 Record check;
 uint32_t begin;
 r.id=head[e]+1;
 r.crc=crc16(&r);
 if(!transfer(MEM,address(e,r.id),(uint8_t*)&r,16,0))return 0;
 begin=ms;
 do{
  start();
  if(put(MEM)){stop();break;}
  stop();
 }while(ms-begin<25);
 if(!fetch(e,r.id,&check)||memcmp(&r,&check,16))return 0;
 head[e]=r.id;
 return 1;
}

