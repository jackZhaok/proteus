/* 题目25 串口指令彩灯控制器  STM32F103C8  72MHz */
#include "sys.h"
#include "usart.h"

#define STEP_MS  200     // 流水灯每一步的时间，单位为毫秒
#define RX_SIZE  16      // 串口接收缓冲区长度
#define KEY1     PAin(13)
#define KEY2     PAin(14)
#define BEEP     PBout(15)

static u8 autoMode = 0;  // 0 手动，1 自动
static u8 group = 0;     // 保存上一次手动选择的灯组
static u8 position = 0;  // 流水灯位置，取值为0到7
static u32 lastStep = 0;
static volatile u32 ticks = 0;  // 定时器中断每毫秒加1

// 中断负责写入，主循环负责读取
static volatile u8 rxBuffer[RX_SIZE];
static volatile u8 writeIndex = 0;
static volatile u8 readIndex = 0;

static void IO_Init(void)
{
    GPIO_InitTypeDef gpio;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_AFIO, ENABLE);
    // 原仿真图复用了调试引脚，关闭SWJ后才能用PA13和PA14接按键
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_Disable, ENABLE);

    // PA0到PA7接彩灯，PA11和PA12接模式指示灯
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Pin = 0x00FF | GPIO_Pin_11 | GPIO_Pin_12;
    GPIO_SetBits(GPIOA, gpio.GPIO_Pin);
    GPIO_Init(GPIOA, &gpio);

    // PB0到PB7接数码管，PB15接蜂鸣器
    gpio.GPIO_Pin = 0x00FF | GPIO_Pin_15;
    GPIO_SetBits(GPIOB, gpio.GPIO_Pin);
    GPIO_Init(GPIOB, &gpio);

    // 按键使用上拉输入，按下时读到0
    gpio.GPIO_Pin = GPIO_Pin_13 | GPIO_Pin_14;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &gpio);
}

static void Timer_Init(void)
{
    TIM_TimeBaseInitTypeDef timer;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);
    // 72 MHz / 72 / 1000 = 1000 Hz，即每1 ms中断一次
    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = 72 - 1;
    timer.TIM_Period = 1000 - 1;
    TIM_TimeBaseInit(TIM1, &timer);
    TIM_ClearITPendingBit(TIM1, TIM_IT_Update);
    TIM_ITConfig(TIM1, TIM_IT_Update, ENABLE);
    NVIC_EnableIRQ(TIM1_UP_IRQn);
    TIM_Cmd(TIM1, ENABLE);
}

void TIM1_UP_IRQHandler(void)
{
    TIM_ClearITPendingBit(TIM1, TIM_IT_Update);
    ticks++;
}

void USART1_IRQHandler(void)
{
    u8 data, next;
    u32 status = USART1->SR;
    data = USART_ReceiveData(USART1);  // 先读状态再读数据，清除接收标志
    if (status & (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE))
        return;
    if ((status & USART_SR_RXNE) == 0)
        return;

    // 写到数组末尾后回到开头，留一个空位区分满和空
    next = (writeIndex + 1) % RX_SIZE;
    if (next != readIndex)
    {
        rxBuffer[writeIndex] = data;
        writeIndex = next;
    }
}

static void Display(void)
{
    // 每一位代表一盏灯，1表示需要点亮
    // 依次为全灭、前四灯、后四灯、全亮、奇数灯、偶数灯
    static const u8 lamps[] = {0x00, 0x0F, 0xF0, 0xFF, 0x55, 0xAA};
    // 共阳数码管显示0、1、2、3、4、5、A
    static const u8 digit[] = {0xC0,0xF9,0xA4,0xB0,0x99,0x92,0x88};
    u8 pattern, number;

    if (autoMode == 1)
    {
        pattern = 1 << position;  // 每次只点亮一盏灯
        number = 6;               // 下标6对应字母A
        PAout(11) = 0;
        PAout(12) = 1;
    }
    else
    {
        pattern = lamps[group];
        number = group;
        PAout(11) = 1;
        PAout(12) = 0;
    }

    // 只更新低8位，保留高8位。彩灯低电平点亮，所以要取反
    GPIOA->ODR = (GPIOA->ODR & 0xFF00) | (u8)(~pattern);
    GPIOB->ODR = (GPIOB->ODR & 0xFF00) | digit[number];
}

// 串口和按键共用这一段程序，保证控制效果相同
static void Command(u8 cmd)
{
    if (cmd >= '0' && cmd <= '5')
    {
        group = cmd - '0';       // 例如字符'3'减去字符'0'得到数字3
        autoMode = 0;
    }
    else if (cmd == 'A' || cmd == 'a')
    {
        autoMode = 1;
        position = 0;
        lastStep = ticks;
    }
    else if (cmd == 'M' || cmd == 'm')
    {
        autoMode = 0;            // 恢复上一次的手动灯组
    }
    else
        return;                  // 忽略回车、换行和其他字符

    Display();
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET) {}
    if (autoMode == 1)
        USART_SendData(USART1, 'A');
    else
        USART_SendData(USART1, '0' + group);
}

// 电平连续稳定20 ms才确认变化，长按只触发一次
static u8 KeyPressed(u8 id, u8 down)
{
    static u8 previous[2], stable[2];
    static u32 changeTime[2];
    u32 now = ticks;
    if (down != previous[id])
    {
        previous[id] = down;
        changeTime[id] = now;
    }
    if (now - changeTime[id] >= 20 && down != stable[id])
    {
        stable[id] = down;
        return down;
    }
    return 0;
}

static void KeyScan(void)
{
    if (KeyPressed(0, KEY1 == 0))
    {
        if (autoMode == 1)
            Command('M');
        else
            Command('A');
    }
    if (KeyPressed(1, KEY2 == 0))
    {
        if (group == 5)
            Command('1');
        else
            Command('0' + group + 1);
    }
    BEEP = KEY1 && KEY2;  // 任意键按下时蜂鸣器输出低电平
}

int main(void)
{
    u8 cmd;
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
    IO_Init();
    uart_init(9600);     // USART1，PA9发送，PA10接收
    Timer_Init();
    Display();

    while (1)
    {
        // 第一步，取出一条串口指令
        if (readIndex != writeIndex)
        {
            cmd = rxBuffer[readIndex];
            readIndex = (readIndex + 1) % RX_SIZE;
            Command(cmd);
        }

        // 第二步，检查本地按键
        KeyScan();

        // 第三步，只有自动模式才更新流水灯
        if (autoMode == 1 && ticks - lastStep >= STEP_MS)
        {
            lastStep += STEP_MS;
            position++;
            if (position == 8)
                position = 0;
            Display();
        }
    }
}
