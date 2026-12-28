#include "stm32f10x.h"
#include "main.h"
#include "key.h"
#include "sys.h" 
#include "delay.h"
#include "user_io.h"
#include "bsp_lcd1602.h"

void KEY_Init(void) //IO初始化
{
	GPIO_InitTypeDef GPIO_InitStructure;
	// 上拉输入
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA|RCC_APB2Periph_AFIO, ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE); //禁用jtag，不然写入程序和程序执行都会受影响

	GPIO_InitStructure.GPIO_Pin =  GPIO_Pin_6 | GPIO_Pin_7 | GPIO_Pin_11 | GPIO_Pin_12;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &GPIO_InitStructure);
}



// 每10ms扫描一次，连续两次相同才认定按下或松开
void KeyProcess(void)
{
    static uint8_t last = 0, pressed = 0;
    uint8_t key = 0;

    if (!KEY_ENTER) key = 1;
    else if (!KEY_SET) key = 2;
    else if (!KEY_ADD) key = 3;
    else if (!KEY_SUB) key = 4;

    if (key != last)
    {
        last = key;
        return;
    }
    if (key == 0) pressed = 0;
    if (key == 0 || pressed) return;
    pressed = 1;

    switch (key)
    {
        case 1:
            if (!alarmFlag) startFlag = !startFlag;
            break;
        case 2:
            setFlag = !setFlag;  // 电位器和按键两种设定方式
            break;
        case 3:
            if (setFlag && setTemp < 1500) setTemp += 10;
            break;
        case 4:
            if (setFlag && setTemp > -200) setTemp -= 10;
            break;
    }
    refreshFlag = 1;
}
