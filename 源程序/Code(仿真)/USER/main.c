#include "main.h"
#include "user_io.h"
#include "sys.h"
#include "adc.h"
#include "timer.h"
#include "key.h"
#include "bsp_lcd1602.h"
#include "bsp_clkconfig.h"
#include "usart.h"
#include <stdio.h>

volatile uint8_t refreshFlag = 1, uartReportFlag = 0, keyFlag = 0;
uint8_t startFlag = 0, setFlag = 0;
uint8_t alarmFlag = 0;  // 0正常，1超温，2采样异常
int16_t nowTemp, setTemp;    // 温度放大10倍保存
uint16_t voltage;           // PA0电压，单位mV

// 按相邻两点的电压差换算温度，最后一点按最近一次截图暂定
static int16_t Get_Temp(int mv)
{
    static const int v[5] = {1730, 1870, 2210, 2550, 2810};
    static const int t[5] = {-200, 0, 500, 1000, 1500};
    int i, dv;

    for (i = 0; i < 3; i++)
        if (mv <= v[i + 1]) break;
    dv = v[i + 1] - v[i];
    return t[i] + ((mv - v[i]) * (t[i + 1] - t[i]) + dv / 2) / dv;
}

static void Read_Temp(void)
{
    uint16_t adc;

    adc = Get_Adc_Average(0, 4);
    voltage = (adc * 3300UL + 2048) / 4096;
    nowTemp = Get_Temp(voltage);

    // 原来的RV1下端串有10k，PA1电压约为1.65至3.3V
    if (setFlag == 0)
    {
        adc = Get_Adc_Average(1, 2);
        if (adc < 2048) adc = 2048;
        setTemp = (30 + ((adc - 2048) * 50 + 1023) / 2047) * 10;
    }
}

static void Temp_Control(void)
{
    // 断线或短路时禁止加热，超温后降到上限以下2度才解除报警
    if (voltage < 1700 || voltage > 2900)
        alarmFlag = 2;
    else if (nowTemp >= setTemp || (alarmFlag == 1 && nowTemp > setTemp - 20))
        alarmFlag = 1;
    else
        alarmFlag = 0;

    if (alarmFlag) startFlag = 0;  // 报警解除后需重新按启停
    if (startFlag)
    {
        RELAY_HEAT_ON;   // PA4高电平使2N2222导通
        LED_ON;
    }
    else
    {
        RELAY_HEAT_OFF;
        LED_OFF;
    }
    if (alarmFlag) BUZZER_ON;
    else BUZZER_OFF;
}

static char *State_Name(void)
{
    if (alarmFlag == 2) return "ERR ";
    if (alarmFlag == 1) return "HIGH";
    if (startFlag) return "RUN ";
    return "STOP";
}

void Display_Temp(void)
{
    char dis0[24];
    int n = nowTemp < 0 ? -nowTemp : nowTemp;
    char temp[12];

    if (alarmFlag == 2)
        LCD_DispStr(0, 0, "T:ERROR     ERR ");
    else
    {
        sprintf(temp, "%s%d.%d", nowTemp < 0 ? "-" : "", n/10, n%10);
        sprintf(dis0, "T:%6sC   %s", temp, State_Name());
        LCD_DispStr(0, 0, dis0);
    }
    sprintf(dis0, "Set:%4dC    %s", setTemp/10, setFlag ? "KEY" : "POT");
    LCD_DispStr(0, 1, dis0);
}

static char txBuf[48];
static uint8_t txPos = 0;

// 每秒准备一行，串口空闲时逐字节发出
void UART_ReportTemperature(void)
{
    int n = nowTemp < 0 ? -nowTemp : nowTemp;
    char temp[12];

    if (txBuf[txPos]) return;
    if (alarmFlag == 2) sprintf(temp, "ERR");
    else sprintf(temp, "%s%d.%dC", nowTemp < 0 ? "-" : "", n/10, n%10);
    sprintf(txBuf, "T=%s,Set=%dC,%s,%dmV\r\n", temp, setTemp/10, State_Name(), voltage);
    txPos = 0;
}

int main(void)
{
    HSE_SetSysClock(RCC_PLLMul_9);
    SystemCoreClockUpdate();
    NVIC_Configuration();
    USER_IO_Init();
    KEY_Init();
    Adc_Init();
    LCD_GPIO_Init();
    LCD_Init();
    LCD_Clear();
    uart_init(1200);
    TIM3_Int_Init(1000-1, 72-1);

    while (1)
    {
        if (keyFlag)
        {
            keyFlag = 0;
            KeyProcess();
        }
        if (refreshFlag)
        {
            refreshFlag = 0;
            Read_Temp();
            Temp_Control();
            Display_Temp();
        }
        if (uartReportFlag)
        {
            uartReportFlag = 0;
            UART_ReportTemperature();
        }
        if (txBuf[txPos] && (USART1->SR & USART_FLAG_TXE))
            USART1->DR = txBuf[txPos++];

        // 空闲时等待定时器中断，避免一直空转
        if (!refreshFlag && !keyFlag && !uartReportFlag)
            __WFI();
    }
}
