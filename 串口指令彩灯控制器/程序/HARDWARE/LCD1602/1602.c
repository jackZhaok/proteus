#include "1602.h"

void delayms(u8 x)
{
  u16 i;
  while(x--)for(i = 0; i < 960; i++);
}

void LCD1602_GPIO_Init(void)
{
	GPIO_InitTypeDef  GPIO_InitStructure;
 	
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);	 

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_8|GPIO_Pin_9|GPIO_Pin_10|GPIO_Pin_11|GPIO_Pin_12|GPIO_Pin_13|GPIO_Pin_14|GPIO_Pin_15;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP; 		 
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;		
	GPIO_Init(GPIOB, &GPIO_InitStructure);					 
	
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_13|GPIO_Pin_14|GPIO_Pin_15;	
	GPIO_Init(GPIOA, &GPIO_InitStructure);	
}

void DATAOUT(u8 x)
{
	if(x&0x01)PB8 = 1; else PB8 = 0;
	if(x&0x02)PB9 = 1; else PB9 = 0;
	if(x&0x04)PB10 = 1; else PB10 = 0;
	if(x&0x08)PB11 = 1; else PB11 = 0;
	if(x&0x10)PB12 = 1; else PB12 = 0;
	if(x&0x20)PB13 = 1; else PB13 = 0;
	if(x&0x40)PB14 = 1; else PB14 = 0;
	if(x&0x80)PB15 = 1; else PB15 = 0;
}

void Write_Data(u8 x)
{
  delayms(1);
  RS = 1;
  RW = 0;
	DATAOUT(x);
  EN = 1;
  EN = 0;
  RW = 1;
}

void Write_Order(u8 x)
{
  delayms(1);
  RS = 0;
  RW = 0;
  DATAOUT(x);
  EN = 1;
  EN = 0;
  RW = 1; 
}

void Init_1602(void)
{
  Write_Order(0x38);
  Write_Order(0x38);
  Write_Order(0x08);
  Write_Order(0x01);
  Write_Order(0x06);
  Write_Order(0x0c);
}

void Xian_String(u8 x,u8 y,u8 *p)
{
  u8 i = 0;
  if(x == 0)y |= 0x80;
  if(x == 1)y |= 0xC0;
	if(x == 2)y |= 0x94;
	if(x == 3)y |= 0xD4;
  Write_Order(y);
  while(p[i] != 0)
  {
    Write_Data(p[i++]);
  }
}
