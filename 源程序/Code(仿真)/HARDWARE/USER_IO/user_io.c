#include "user_io.h"


void USER_IO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC, ENABLE); // 使能端口时钟
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE); //禁用jtag，不然写入程序和程序执行都会受影响

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5; // 端口配置
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;         // 推挽输出
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;        // IO口速度为50MHz
    GPIO_Init(GPIOA, &GPIO_InitStructure);                   // 根据设定参数初始化

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;                // PC0 蜂鸣器，高电平启动
    GPIO_Init(GPIOC, &GPIO_InitStructure);
    
    RELAY_HEAT_OFF;
    LED_OFF;
    BUZZER_OFF;
}
