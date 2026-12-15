#ifndef __1602_H
#define __1602_H

#include "sys.h"

#define RS PAout(13)
#define RW PAout(14)
#define EN PAout(15)

#define PB8 PBout(8)
#define PB9 PBout(9)
#define PB10 PBout(10)
#define PB11 PBout(11)
#define PB12 PBout(12)
#define PB13 PBout(13)
#define PB14 PBout(14)
#define PB15 PBout(15)

void delayms(u8 x);
void LCD1602_GPIO_Init(void);
void DATAOUT(u8 x);
void Init_1602(void);
void Xian_String(u8 x,u8 y,u8 *p);

#endif
