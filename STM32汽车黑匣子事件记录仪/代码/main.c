#include "stm32f10x.h"
#include "lcd.h"
#include "recorder.h"

#include <stdlib.h>
#include <string.h>

#include "control.h"
volatile uint32_t ms;
static volatile uint32_t pulses;
static volatile uint16_t speed,impact_speed;
static volatile uint8_t impact;
static unsigned ab;
static int target=120;
static char rx[32],tx[128];
static volatile unsigned ready,out;
static unsigned in;
static volatile unsigned sending;
void SystemInit(void){RCC_DeInit();} /* HSI 8 MHz */
void TIM3_IRQHandler(void){
 TIM_ClearITPendingBit(TIM3,TIM_IT_Update);
 ms++;
}
// PA0 edge capture, including short pulses between two timer ticks.
void EXTI0_IRQHandler(void){
 static uint32_t last_edge;
 uint32_t now=ms;
 EXTI_ClearITPendingBit(EXTI_Line0);
 if(now-last_edge>=500 && !impact){
  last_edge=now;
  impact_speed=speed;impact=1;
 }
}
static unsigned encoder(void){return (GPIO_ReadInputData(GPIOB)>>6)&3;}
void EXTI9_5_IRQHandler(void){
 static const int8_t step[]={0,1,-1,0,-1,0,0,1,1,0,0,-1,0,-1,1,0};
 unsigned next;
 EXTI_ClearITPendingBit(EXTI_Line6|EXTI_Line7);
 next=encoder();
 pulses+=step[ab*4+next];ab=next;
}
void USART1_IRQHandler(void){
 if(USART_GetITStatus(USART1,USART_IT_RXNE)){
  char ch=(char)USART_ReceiveData(USART1);
  if(!ready){
   if(ch==13||ch==10){
    if(in){rx[in]=0;in=0;ready=1;}
   }else if(in<sizeof(rx)-1)rx[in++]=ch;
  }
 }
 if(USART_GetITStatus(USART1,USART_IT_TXE)){
  if(tx[out])USART_SendData(USART1,tx[out++]);
  else{USART_ITConfig(USART1,USART_IT_TXE,DISABLE);sending=0;}
 }
}
static void send(void){
 out=0;sending=1;USART_ITConfig(USART1,USART_IT_TXE,ENABLE);
}
static void pins(GPIO_TypeDef *port,uint16_t mask,GPIOMode_TypeDef mode){
 GPIO_InitTypeDef g={mask,GPIO_Speed_10MHz,mode};
 GPIO_Init(port,&g);
}
static void irq(uint8_t channel,uint8_t priority){
 NVIC_InitTypeDef n={channel,priority,0,ENABLE};
 NVIC_Init(&n);
}
static void board(void){
 TIM_TimeBaseInitTypeDef t;
 TIM_OCInitTypeDef oc;
 USART_InitTypeDef u;
 EXTI_InitTypeDef x;
 RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA|RCC_APB2Periph_GPIOB|RCC_APB2Periph_GPIOC|RCC_APB2Periph_AFIO|RCC_APB2Periph_USART1,ENABLE);
 RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3|RCC_APB1Periph_TIM2,ENABLE);
 NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
 pins(GPIOA,GPIO_Pin_0,GPIO_Mode_IPD);
 pins(GPIOA,GPIO_Pin_1|GPIO_Pin_2|GPIO_Pin_10|GPIO_Pin_12,GPIO_Mode_IPU);
 GPIO_SetBits(GPIOA,GPIO_Pin_3);
 pins(GPIOA,GPIO_Pin_3,GPIO_Mode_Out_PP);
 GPIO_ResetBits(GPIOB,GPIO_Pin_1);
 pins(GPIOB,GPIO_Pin_1,GPIO_Mode_Out_PP);
 pins(GPIOB,GPIO_Pin_6|GPIO_Pin_7,GPIO_Mode_IPU);
 pins(GPIOB,GPIO_Pin_10|GPIO_Pin_11,GPIO_Mode_AF_PP);
 pins(GPIOA,GPIO_Pin_9,GPIO_Mode_AF_PP);
 GPIO_PinRemapConfig(GPIO_FullRemap_TIM2,ENABLE);
 TIM_TimeBaseStructInit(&t);
 t.TIM_Period=799;
 TIM_TimeBaseInit(TIM2,&t);
 TIM_OCStructInit(&oc);
 oc.TIM_OCMode=TIM_OCMode_PWM1;oc.TIM_OutputState=TIM_OutputState_Enable;
 TIM_OC3Init(TIM2,&oc);TIM_OC4Init(TIM2,&oc);TIM_Cmd(TIM2,ENABLE);
 t.TIM_Prescaler=799;t.TIM_Period=9;
 TIM_TimeBaseInit(TIM3,&t);TIM_ClearITPendingBit(TIM3,TIM_IT_Update);
 irq(TIM3_IRQn,1);TIM_ITConfig(TIM3,TIM_IT_Update,ENABLE);TIM_Cmd(TIM3,ENABLE);
 USART_StructInit(&u);u.USART_BaudRate=9600;USART_Init(USART1,&u);
 irq(USART1_IRQn,2);USART_ITConfig(USART1,USART_IT_RXNE,ENABLE);USART_Cmd(USART1,ENABLE);

 GPIO_EXTILineConfig(GPIO_PortSourceGPIOA,GPIO_PinSource0);
 GPIO_EXTILineConfig(GPIO_PortSourceGPIOB,GPIO_PinSource6);
 GPIO_EXTILineConfig(GPIO_PortSourceGPIOB,GPIO_PinSource7);
 x.EXTI_Mode=EXTI_Mode_Interrupt;x.EXTI_LineCmd=ENABLE;

 x.EXTI_Line=EXTI_Line0;x.EXTI_Trigger=EXTI_Trigger_Rising;EXTI_Init(&x);
 EXTI_ClearITPendingBit(EXTI_Line0);irq(EXTI0_IRQn,0);
 ab=encoder();
 x.EXTI_Line=EXTI_Line6|EXTI_Line7;x.EXTI_Trigger=EXTI_Trigger_Rising_Falling;EXTI_Init(&x);
 EXTI_ClearITPendingBit(EXTI_Line6|EXTI_Line7);
 irq(EXTI9_5_IRQn,1);
 bus_init();
}
static unsigned measured;
static void motor(void){
 static uint32_t last,count;
 static unsigned window[3],interval[3],index;
 uint32_t now=ms,dt=now-last,p=pulses;
 int duty;
 if(dt<100)return;
 window[index]=abs((int)(p-count));interval[index]=dt;
 index=(index+1)%3;count=p;last=now;
 measured=rpm10(window[0]+window[1]+window[2],interval[0]+interval[1]+interval[2]);
 speed=(uint16_t)kmh10(measured);
 duty=regulate(target,measured,dt>250?250:dt);
 if(target>=0){TIM_SetCompare4(TIM2,0);TIM_SetCompare3(TIM2,duty);}
 else{TIM_SetCompare3(TIM2,0);TIM_SetCompare4(TIM2,duty);}
}
static Record live,alarm,history;
static int storage,rtc,alert,replay,dump,write_ok=1;
static uint32_t alert_at,replay_at,limit[2],cursor;
static unsigned bank;
static char *number(char *dst,uint32_t v){
 char buf[10];
 unsigned n=0;
 do{buf[n++]=(char)('0'+v%10);v/=10;}while(v);
 while(n)*dst++=buf[--n];
 *dst=0;
 return dst;
}
static char *velocity(char *dst,unsigned v){
 dst=number(dst,v/10);
 *dst++='.';
 return number(dst,v%10);
}
static void pair(char *s,uint8_t b){
 s[0]=(char)('0'+(b>>4));s[1]=(char)('0'+(b&15));
}
/* D6 sinks current on PA3. PB1 drives the NPN buzzer switch. */
#define ALARM_MS 3000u
static int testing;
static void alarm_start(int test){
 testing=test;
 alert_at=ms;
 GPIO_ResetBits(GPIOA,GPIO_Pin_3);
 GPIO_SetBits(GPIOB,GPIO_Pin_1);
}
static void alarm_service(void){
 if((alert||testing) && ms-alert_at>=ALARM_MS){
  GPIO_SetBits(GPIOA,GPIO_Pin_3);
  GPIO_ResetBits(GPIOB,GPIO_Pin_1);
  alert=0;testing=0;
 }
}
static void stamp(char *s,const uint8_t *t){
 strcpy(s,"2000-00-00 00:00:00");
 pair(s+2,t[6]);pair(s+5,t[5]);pair(s+8,t[4]);
 pair(s+11,t[2]);pair(s+14,t[1]);pair(s+17,t[0]);
}
static void show(void){
 static char s[48];
 char *end;
 Record r=alert?alarm:(replay?history:live);
 LCD_Line(0,testing?"ALARM TEST":alert?"COLLISION":replay?"HISTORY":"CAR BLACK BOX");
 stamp(s,r.time);LCD_Line(1,s);
 strcpy(s,"SPEED ");end=velocity(s+6,r.speed);strcpy(end," KMH");LCD_Line(2,s);
 strcpy(s,"RPM ");end=s+4;
 if(target<0)*end++='-';
 end=number(end,abs(target));strcpy(end," ACT ");number(end+5,(measured+5)/10);LCD_Line(3,s);
 strcpy(s,"NORMAL ");number(s+7,latest(0));LCD_Line(4,s);
 strcpy(s,"CRASH  ");number(s+7,latest(1));LCD_Line(5,s);
 LCD_Line(6,testing?"LED ON  BUZZER ON":!rtc?"RTC ERROR":!storage||!write_ok?"EEPROM ERROR":dump?"EXPORTING":alert?"EVENT SAVED":replay?(r.event?"CRASH":"NORMAL"):"RECORDING");
 LCD_Line(7,"PA1 PLAY  PA2 EXPORT");
}
static void export_start(void){
 limit[0]=latest(0);limit[1]=latest(1);
 bank=1;cursor=0;dump=1;
}
static void export_step(void){
 Record r;
 char s[24];
 if(!dump||sending)return;
 if(dump==1){
  strcpy(tx,"TYPE,ID,DATE TIME,KMH\r\n");dump=2;
 }else{
  if(!cursor)cursor=limit[bank]>capacity(bank)?limit[bank]-capacity(bank)+1:1;
  if(cursor>limit[bank]){
   if(bank){bank=0;cursor=0;return;}
   strcpy(tx,"END\r\n");dump=0;
  }else{
   if(fetch(bank,cursor,&r)){
    char *end;
    stamp(s,r.time);
    strcpy(tx,bank?"CRASH,":"NORMAL,");
    end=number(tx+strlen(tx),cursor);
    *end++=',';strcpy(end,s);end+=19;*end++=',';
    end=velocity(end,r.speed);strcpy(end,"\r\n");
   }else{
    strcpy(tx,"READ ERROR,");
    strcpy(number(tx+11,cursor),"\r\n");
   }
   cursor++;
  }
 }
 send();
}
static void play(void){
 static unsigned e;
 static uint32_t id;
 if(!replay){e=latest(1)?1:0;id=latest(e);}
 if(!id){e=!e;id=latest(e);}
 if(id && fetch(e,id,&history)){
  replay=1;replay_at=ms;
  id--;
  if(latest(e)-id>=capacity(e))id=0;
 }
}
static void keys(void){
 static uint32_t when;
 static unsigned prev,stable;
 unsigned k,edge;
 if(ms-when<20)return;
 when=ms;
 k=(~GPIO_ReadInputData(GPIOA))&(GPIO_Pin_1|GPIO_Pin_2|GPIO_Pin_12);
 if(k!=prev){prev=k;return;}
 edge=k&~stable;stable=k;
 if(edge&GPIO_Pin_1)play();
 if(edge&GPIO_Pin_2)export_start();
 if(edge&GPIO_Pin_12)target=target?0:120;
}
static void command(void){
 if(!ready)return;
 if(!strcmp(rx,"ALARM")){
  if(!alert)alarm_start(1);
  if(!sending && !dump){
   strcpy(tx,alert?"COLLISION ALARM ACTIVE\r\n":"ALARM TEST 3S: PA3 LOW PB1 HIGH\r\n");send();
  }
 }
 else if(!strcmp(rx,"DUMP"))export_start();
 else if(!strcmp(rx,"PLAY"))play();
 else if(!strcmp(rx,"STOP"))dump=0;
 else if(rx[0]=='+'||rx[0]=='-'){
  int v=atoi(rx);
  if(v>=-360&&v<=360)target=v;
 }
 ready=0;
}
int main(void){
 uint32_t logged,screen;
 uint8_t last_sec=255;
 board();LCD_Init();LCD_Clear();
 storage=restore();rtc=clock_read(live.time);
 logged=ms;screen=ms-250;
 strcpy(tx,"BLACK BOX 9600 8N1\r\n+120 -120 +0 PLAY DUMP STOP ALARM\r\n");send();
 for(;;){
  motor();
  live.speed=speed;
  if(impact){
   alarm=live;alarm.event=1;alarm.speed=impact_speed;impact=0;
   alert=1;replay=0;
   alarm_start(0);
   if(!sending && !dump){strcpy(tx,"PA0 CRASH - ALARM 3S\r\n");send();}
   rtc=clock_read(alarm.time);
   write_ok=rtc && storage && append_record(alarm);
   screen=ms-250;
  }
  alarm_service();
  if(replay && ms-replay_at>=5000)replay=0;
  if(ms-logged>=100){
   logged=ms;
   if(!storage)storage=restore();
   rtc=clock_read(live.time);
   if(rtc && storage && live.time[0]!=last_sec){
    write_ok=append_record(live);
    if(write_ok)last_sec=live.time[0];
   }
  }
  keys();command();export_step();
  if(ms-screen>=250){
   static unsigned reported;
   screen=ms;show();
   if(!reported && !sending && ms>=1500 && !dump){
    strcpy(tx,!rtc?"RTC ERROR\r\n":!storage||!write_ok?"EEPROM ERROR\r\n":"LCD UPDATED - RECORDING\r\n");
    send();reported=1;
   }
  }
 }
}
