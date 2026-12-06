/*=============================================================================
 * 实时温度报警器 —— 应用层实现
 * MCU : STM32F103C8T6 (Cortex-M3, 72MHz)
 * 库   : STM32F10x 标准外设库
 *
 * 硬件连接（与 Proteus 原理图一致）
 *   DS18B20 DQ  -> PB10   单总线，外接上拉电阻
 *   OLED  SCL   -> PB6    软件模拟 I2C，开漏输出
 *   OLED  SDA   -> PB7    软件模拟 I2C，开漏输出
 *   按键 SET    -> PA0    低电平有效，内部上拉
 *   按键 UP     -> PB1    低电平有效，内部上拉
 *   按键 DOWN   -> PB0    低电平有效，内部上拉
 *   蜂鸣器 PWM  -> PA7    TIM3_CH2，经三极管驱动
 *
 * 时基
 *   TIM2 : 1us 计数，用于 1-Wire 延时
 *   TIM3 : PWM 输出，频率随报警状态切换
 *   TIM4 : 1ms 计数，用于按键消抖与刷新节拍
 *===========================================================================*/

#include "App.h"
#include "stm32f10x.h"

/*------------------------- 引脚与参数 -------------------------------------*/
#define PIN_DQ        GPIO_Pin_10   /* PB10 : DS18B20 数据线            */
#define PIN_SCL       GPIO_Pin_6    /* PB6  : OLED 时钟线               */
#define PIN_SDA       GPIO_Pin_7    /* PB7  : OLED 数据线               */

#define OLED_ADDR         0x3C      /* SSD1306 7 位地址（写地址 0x78）  */
#define OLED_CHUNK        16u       /* 单次 I2C 传输的数据字节数        */

#define CONVERSION_MS     760u      /* DS18B20 12 位转换 750ms 加余量   */
#define SENSOR_RETRY_MS   250u      /* 传感器失联后的重试间隔           */
#define KEY_DEBOUNCE_MS   25u       /* 按键消抖时间                     */
#define DISPLAY_MS        200u      /* 显示刷新周期                     */

#define TEMP_MIN_X16      (-55 * 16)
#define TEMP_MAX_X16      (125 * 16)

typedef enum { VIEW = 0, SET_LOW = 1, SET_HIGH = 2 } EditMode;
typedef enum { NORMAL = 0, COLD = 1, HOT = 2, SENSOR_ERROR = 3 } AlarmState;

/*------------------------- 全局状态 ---------------------------------------*/
static uint32_t milliseconds;         /* 由 TIM4 累加的毫秒计数            */
static uint16_t lastMilliTick;

static int      limitLow  = 20;       /* 温度下限，单位 ℃                  */
static int      limitHigh = 35;       /* 温度上限，单位 ℃                  */
static int16_t  temperatureX16;       /* 温度，单位 1/16 ℃                 */
static uint8_t  temperatureValid;     /* 1 = 本次读数通过 CRC 校验         */
static uint8_t  sensorCrcError;
static uint8_t  sensorBytes[3];
static uint8_t  sensorTiming;
static uint8_t  conversionBusy;       /* 1 = 已启动转换，等待 750ms        */
static uint32_t sensorDeadline;

static EditMode  editMode;
static uint32_t  nextDisplay;
static uint16_t  buzzerHz;

static uint8_t oledReady;
static char    rowCache[4][17];       /* 四行文本缓存，避免重复刷新        */

/* GPIO access through the STM32 standard peripheral library. */
static void PinHigh(uint16_t pin) { GPIO_SetBits(GPIOB, pin); }
static uint8_t PinRead(uint16_t pin) { return GPIO_ReadInputDataBit(GPIOB, pin); }

void Display_WritePin(uint16_t pin, unsigned high);

static void I2cSettle(void)
{
    volatile unsigned count;
    for (count = 0; count < 75u; ++count) {}
}

/*------------------------- 时基 -------------------------------------------*/
/* TIM2 为 1us 自由计数，16 位回绕用无符号减法处理 */
static void DelayUs(uint16_t us)
{
    uint16_t start = TIM_GetCounter(TIM2);
    uint32_t attempts = 32u * us + 64u;
    while ((uint16_t)(TIM_GetCounter(TIM2) - start) < us && attempts > 0u)
        --attempts;
}

/* TIM4 为 1ms 自由计数，累加成 32 位毫秒 */
static void UpdateTime(void)
{
    uint16_t tick = TIM_GetCounter(TIM4);
    milliseconds += (uint16_t)(tick - lastMilliTick);
    lastMilliTick = tick;
}

/* 判断当前时刻是否已到 deadline，支持 32 位回绕 */
static uint8_t TimeReached(uint32_t now, uint32_t deadline)
{
    return (uint32_t)(now - deadline) < 0x80000000u;
}

/*------------------------- 软件模拟 I2C -----------------------------------*/
/* SCL/SDA 均为开漏输出：写 1 释放总线由上拉拉高，写 0 拉低 */
static void I2cStart(void)
{
    Display_WritePin(PIN_SDA, 1);
    I2cSettle();
    Display_WritePin(PIN_SCL, 1);
    I2cSettle();
    Display_WritePin(PIN_SDA, 0);                 /* SCL 高电平期间 SDA 下降 = 起始位 */
    I2cSettle();
    Display_WritePin(PIN_SCL, 0);
    I2cSettle();
}

static void I2cStop(void)
{
    Display_WritePin(PIN_SDA, 0);
    I2cSettle();
    Display_WritePin(PIN_SCL, 1);
    I2cSettle();
    Display_WritePin(PIN_SDA, 1);                /* SCL 高电平期间 SDA 上升 = 停止位 */
    I2cSettle();
}

/* 发送一个字节，返回 1 表示从机应答；本设计不因应答失败中断传输 */
static uint8_t I2cWriteByte(uint8_t data)
{
    uint8_t bit, ack;
    for (bit = 0; bit < 8u; ++bit) {
        if (data & 0x80u)
            Display_WritePin(PIN_SDA, 1);
        else
            Display_WritePin(PIN_SDA, 0);
        I2cSettle();
        Display_WritePin(PIN_SCL, 1);
        I2cSettle();
        Display_WritePin(PIN_SCL, 0);
        I2cSettle();
        data <<= 1;
    }
    Display_WritePin(PIN_SDA, 1);               /* Release SDA for ACK. */
    I2cSettle();
    Display_WritePin(PIN_SCL, 1);
    I2cSettle();
    ack = (uint8_t)(PinRead(PIN_SDA) == 0u);
    Display_WritePin(PIN_SCL, 0);
    I2cSettle();
    return ack;
}

/* 一次完整写传输：起始 + 从机地址 + 控制字节 + 数据 + 停止 */
static uint8_t I2cWrite(uint8_t control, const uint8_t *data, uint8_t count)
{
    uint8_t i, ack;
    I2cStart();
    ack = I2cWriteByte((uint8_t)(OLED_ADDR << 1));
    I2cWriteByte(control);
    for (i = 0; i < count; ++i)
        I2cWriteByte(data[i]);
    I2cSettle();
    I2cStop();
    return ack;
}

/*------------------------- SSD1306 驱动 -----------------------------------*/
static uint8_t OledCommand(const uint8_t *cmd, uint8_t count)
{
    return I2cWrite(0x00, cmd, count);      /* 控制字节 0x00 = 命令 */
}

static uint8_t OledData(const uint8_t *data, uint8_t count)
{
    return I2cWrite(0x40, data, count);     /* 控制字节 0x40 = 显存数据 */
}

/* 页寻址模式下把显存指针定位到 page 的 column 列。
   Proteus 8.17 的 SSD1306 模型只实现了页寻址：0x21/0x22 水平寻址窗口
   命令不会被接受，必须用 0xB0|page + 列低 4 位 + 列高 4 位。 */
static void OledLocate(uint8_t page, uint8_t column)
{
    uint8_t window[3];
    window[0] = (uint8_t)(0xB0u | page);
    window[1] = (uint8_t)(0x00u | (column & 0x0Fu));
    window[2] = (uint8_t)(0x10u | (column >> 4));
    OledCommand(window, 3);
}

/* 清屏：8 页 x 128 列全部写 0。上电时 GDDRAM 内容是随机的，必须先清屏，
   否则未写入的页会残留乱码。 */
static uint8_t OledInit(void)
{
    static const struct {
        uint8_t count;
        uint8_t bytes[2];
    } commands[] = {
        {1,{0xAE}}, {2,{0xD5,0x80}}, {2,{0xA8,0x3F}}, {2,{0xD3,0}},
        {1,{0x40}}, {2,{0x8D,0x14}}, {2,{0x20,0x02}}, {1,{0xA1}},
        {1,{0xC8}}, {2,{0xDA,0x12}}, {2,{0x81,0x7F}}, {2,{0xD9,0xF1}},
        {2,{0xDB,0x40}}, {1,{0xA4}}, {1,{0xA6}}, {1,{0x2E}}, {1,{0xAF}}
    };
    unsigned i;

    /* Match the transactions recorded from the working Proteus project. */
    I2cStart();
    (void)I2cWriteByte((uint8_t)(OLED_ADDR << 1));
    I2cSettle();
    I2cStop();
    for (i = 0; i < sizeof commands / sizeof commands[0]; ++i)
        OledCommand(commands[i].bytes, commands[i].count);
    for (i = 0; i < 4u; ++i)
        rowCache[i][0] = 0;
    return 1;
}

/*------------------------- 5x7 字模（列扫描） -----------------------------*/
static const char glyphSet[] = " 0123456789-.>:ACEGHILMNOPRSTUWBDFQ";

static const uint8_t font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00},   /* 空格 */
    {0x3E,0x51,0x49,0x45,0x3E},   /* 0 */
    {0x00,0x42,0x7F,0x40,0x00},   /* 1 */
    {0x42,0x61,0x51,0x49,0x46},   /* 2 */
    {0x21,0x41,0x45,0x4B,0x31},   /* 3 */
    {0x18,0x14,0x12,0x7F,0x10},   /* 4 */
    {0x27,0x45,0x45,0x45,0x39},   /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30},   /* 6 */
    {0x01,0x71,0x09,0x05,0x03},   /* 7 */
    {0x36,0x49,0x49,0x49,0x36},   /* 8 */
    {0x06,0x49,0x49,0x29,0x1E},   /* 9 */
    {0x08,0x08,0x08,0x08,0x08},   /* - */
    {0x00,0x60,0x60,0x00,0x00},   /* . */
    {0x00,0x41,0x22,0x14,0x08},   /* > */
    {0x00,0x36,0x36,0x00,0x00},   /* : */
    {0x7E,0x11,0x11,0x11,0x7E},   /* A */
    {0x3E,0x41,0x41,0x41,0x22},   /* C */
    {0x7F,0x49,0x49,0x49,0x41},   /* E */
    {0x3E,0x41,0x49,0x49,0x7A},   /* G */
    {0x7F,0x08,0x08,0x08,0x7F},   /* H */
    {0x00,0x41,0x7F,0x41,0x00},   /* I */
    {0x7F,0x40,0x40,0x40,0x40},   /* L */
    {0x7F,0x02,0x0C,0x02,0x7F},   /* M */
    {0x7F,0x04,0x08,0x10,0x7F},   /* N */
    {0x3E,0x41,0x41,0x41,0x3E},   /* O */
    {0x7F,0x09,0x09,0x09,0x06},   /* P */
    {0x7F,0x09,0x19,0x29,0x46},   /* R */
    {0x46,0x49,0x49,0x49,0x31},   /* S */
    {0x01,0x01,0x7F,0x01,0x01},   /* T */
    {0x3F,0x40,0x40,0x40,0x3F},   /* U */
    {0x3F,0x40,0x38,0x40,0x3F}    /* W */,
    {0x7F,0x49,0x49,0x49,0x36},
    {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x51,0x21,0x5E}
};

/* Match the original firmware's 18-column display packets. */
static uint8_t OledText(uint8_t page, const char *text)
{
    uint8_t packet[18];
    unsigned col = 0, slot, j, glyph;
    char *saved = rowCache[page / 2];
    const char *next = text;
    while (text[col] && text[col] == saved[col])
        ++col;
    if (text[col] == saved[col])
        return 1;
    for (col = 0; col < 96u; col += 18u) {
        unsigned count = (96u - col < 18u) ? 6u : 18u;
        for (slot = 0; slot < count; slot += 6u) {
            char c = *next;
            if (c)
                ++next;
            for (glyph = 0; glyphSet[glyph] && glyphSet[glyph] != c; ++glyph) {}
            for (j = 0; j < 5u; ++j)
                packet[slot + j] = glyphSet[glyph] ? font5x7[glyph][j] : 0;
            packet[slot + 5u] = 0;
        }
        OledLocate(page, (uint8_t)col);
        OledData(packet, (uint8_t)count);
    }
    while ((*saved++ = *text++) != 0) {}
    return 1;
}

static char *AppendText(char *out, const char *text)
{
    while (*text)
        *out++ = *text++;
    *out = 0;
    return out;
}

/*------------------------- 界面绘制 ---------------------------------------*/
/* Temperatures and limits are restricted to -55 through 125 C. */
static char *AppendNumber(char *out, int number)
{
    unsigned magnitude;
    if (number < 0)
        *out++ = '-';
    magnitude = (unsigned)(number < 0 ? -number : number);
    if (magnitude >= 100u)
        *out++ = (char)('0' + magnitude / 100u);
    if (magnitude >= 10u)
        *out++ = (char)('0' + (magnitude / 10u) % 10u);
    *out++ = (char)('0' + magnitude % 10u);
    return out;
}

static void DrawScreen(AlarmState alarm)
{
    static const char *const statusText[4] = {
        "NORMAL", "LOW ALARM", "HIGH ALARM", "SENSOR ERROR"
    };
    char lineTemp[17], lineLow[17], lineHigh[17];
    unsigned value;

    if (!oledReady) {
        oledReady = OledInit();
        if (!oledReady)
            return;
    }

    if (temperatureValid) {
        char *out = lineTemp + 5;
        int t = temperatureX16 < 0 ? -temperatureX16 : temperatureX16;
        value = ((unsigned)t * 10u + 8u) / 16u;
        AppendText(lineTemp, "TEMP:");
        if (temperatureX16 < 0)
            *out++ = '-';
        out = AppendNumber(out, (int)(value / 10u));
        *out++ = '.';
        *out++ = (char)('0' + value % 10u);
        AppendText(out, " C");
    } else {
        AppendText(lineTemp, "TEMP: --.- C");
    }

    lineLow[0] = editMode == SET_LOW ? '>' : ' ';
    lineHigh[0] = editMode == SET_HIGH ? '>' : ' ';
    AppendText(lineLow + 1, "LOW : ");
    AppendText(lineHigh + 1, "HIGH: ");
    AppendText(AppendNumber(lineLow + 7, limitLow), " C");
    AppendText(AppendNumber(lineHigh + 7, limitHigh), " C");

    if (alarm == SENSOR_ERROR && sensorCrcError) {
        static const char hex[] = "0123456789ABCDEF";
        unsigned i;
        AppendText(lineTemp, "DQ: ");
        for (i = 0; i < 3u; ++i) {
            lineTemp[4u + i * 3u] = hex[sensorBytes[i] >> 4];
            lineTemp[5u + i * 3u] = hex[sensorBytes[i] & 15u];
            lineTemp[6u + i * 3u] = ' ';
        }
        lineTemp[12] = 0;
    }
    oledReady = OledText(0, lineTemp) && OledText(2, lineLow) &&
                OledText(4, lineHigh) && OledText(6, alarm == SENSOR_ERROR && sensorCrcError ? "SENSOR CRC" : statusText[alarm]);
}

/*------------------------- DS18B20 单总线 ---------------------------------*/
/* Timing-sensitive mode changes use the ST LL GPIO driver. */
void Sensor_DriveLow(void);
void Sensor_Release(void);
void Sensor_ShortPulse(void);

static uint8_t OneWireReset(void)
{
    Sensor_DriveLow();
    DelayUs(500);
    /* Clear the master's falling edge while DQ is still driven low. */
    TIM_ClearFlag(TIM2, TIM_FLAG_CC3 | TIM_FLAG_CC3OF);
    Sensor_Release();
    DelayUs(480);
    return TIM_GetFlagStatus(TIM2, TIM_FLAG_CC3) == SET && PinRead(PIN_DQ);
}

/* Retry a small set of timings to account for VSM clock and GPIO overhead.
   Every profile still requires a valid scratchpad CRC and fixed bytes. */
static const struct {
    uint8_t zeroLow;
    uint8_t readWait;
} sensorProfiles[] = {
    {60, 5}, {50, 3}, {65, 8}
};

static void OneWireWriteByte(uint8_t data)
{
    uint8_t bit;
    for (bit = 0; bit < 8u; ++bit) {
        if (data & 0x01u) {
            Sensor_ShortPulse();
            DelayUs(124);
        } else {
            Sensor_DriveLow();
            DelayUs(sensorProfiles[sensorTiming].zeroLow);
            Sensor_Release();
            DelayUs((uint16_t)(130u - sensorProfiles[sensorTiming].zeroLow));
        }
        data >>= 1;
    }
}

static uint8_t OneWireReadByte(void)
{
    uint8_t bit, data = 0;
    for (bit = 0; bit < 8u; ++bit) {
        Sensor_ShortPulse();
        if (sensorProfiles[sensorTiming].readWait)
            DelayUs(sensorProfiles[sensorTiming].readWait);
        {
            uint8_t highAtSample = PinRead(PIN_DQ);
            DelayUs(122);
            if (highAtSample)
                data |= (uint8_t)(1u << bit);
        }
    }
    return data;
}

/* Dallas/Maxim CRC8，多项式 X^8+X^5+X^4+1 */
static uint8_t Ds18b20Crc(const uint8_t *buffer, uint8_t length)
{
    uint8_t crc = 0, bit;
    while (length--) {
        crc ^= *buffer++;
        for (bit = 0; bit < 8u; ++bit)
            crc = (uint8_t)((crc >> 1) ^ ((crc & 0x01u) ? 0x8Cu : 0x00u));
    }
    return crc;
}

/* 非阻塞采样：启动转换 -> 等 750ms -> 读暂存器 */
static void TemperatureTask(uint32_t now)
{
    uint8_t scratch[9], i;
    int16_t raw;

    if (!TimeReached(now, sensorDeadline))
        return;

    if (conversionBusy) {
        conversionBusy = 0;
        if (OneWireReset()) {
            OneWireWriteByte(0xCC);      /* 跳过 ROM（总线仅一个器件） */
            OneWireWriteByte(0xBE);      /* 读暂存器                   */
            for (i = 0; i < 9u; ++i)
                scratch[i] = OneWireReadByte();
            sensorBytes[0] = scratch[0];
            sensorBytes[1] = scratch[1];
            sensorBytes[2] = scratch[8];
            raw = (int16_t)(((uint16_t)scratch[1] << 8) | scratch[0]);
            if (scratch[5] == 0xFFu && scratch[7] == 0x10u &&
                Ds18b20Crc(scratch, 8u) == scratch[8] &&
                raw >= TEMP_MIN_X16 && raw <= TEMP_MAX_X16) {
                temperatureX16 = raw;
                temperatureValid = 1;
                sensorCrcError = 0;
            } else {
                sensorCrcError = 1;
                temperatureValid = 0;
                sensorTiming = (uint8_t)((sensorTiming + 1u) %
                    (sizeof sensorProfiles / sizeof sensorProfiles[0]));
            }
        } else {
            sensorCrcError = 0;
            temperatureValid = 0;
        }
    }

    if (OneWireReset()) {
        OneWireWriteByte(0xCC);
        OneWireWriteByte(0x44);          /* 启动一次温度转换 */
        conversionBusy = 1;
        UpdateTime();
        sensorDeadline = milliseconds + CONVERSION_MS;
    } else {
        temperatureValid = 0;
        sensorDeadline = milliseconds + SENSOR_RETRY_MS;
    }
}

/*------------------------- 按键 -------------------------------------------*/
typedef struct {
    uint16_t pin;
    uint8_t  level;      /* 上一次的原始电平 */
    uint8_t  stable;     /* 消抖后的稳定状态 */
    uint32_t changed;    /* 电平变化时刻     */
} KeyState;

static KeyState keySet  = { GPIO_Pin_0, 1, 1, 0 };   /* PA0 */
static KeyState keyUp   = { GPIO_Pin_1, 1, 1, 0 };   /* PB1 */
static KeyState keyDown = { GPIO_Pin_0, 1, 1, 0 };   /* PB0 */

static uint8_t KeyRead(KeyState *key, GPIO_TypeDef *port, uint32_t now)
{
    uint8_t level = (uint8_t)(GPIO_ReadInputDataBit(port, key->pin) == Bit_RESET);  /* 按下 = 1 */
    if (level != key->level) {
        key->level = level;
        key->changed = now;
    }
    if (key->stable != level && (uint32_t)(now - key->changed) >= KEY_DEBOUNCE_MS) {
        key->stable = level;
        return level;                    /* 返回 1 表示产生一次按下事件 */
    }
    return 0;
}

static void KeyTask(uint32_t now)
{
    uint8_t setPressed = KeyRead(&keySet,  GPIOA, now);
    int     step       = (int)KeyRead(&keyUp,   GPIOB, now)
                       - (int)KeyRead(&keyDown, GPIOB, now);

    if (setPressed) {
        editMode = (editMode == SET_HIGH) ? VIEW : (EditMode)(editMode + 1);
        return;                          /* 切模式时忽略加减 */
    }
    if (step > 0) {
        if (editMode == SET_LOW && limitLow + step < limitHigh)
            limitLow += step;
        else if (editMode == SET_HIGH && limitHigh + step <= 125)
            limitHigh += step;
    } else if (step < 0) {
        if (editMode == SET_LOW && limitLow + step >= -55)
            limitLow += step;
        else if (editMode == SET_HIGH && limitHigh + step > limitLow)
            limitHigh += step;
    }
}

/*------------------------- 蜂鸣器 -----------------------------------------*/
static void BuzzerSet(uint16_t hz)
{
    uint16_t period;
    if (buzzerHz == hz)
        return;
    buzzerHz = hz;
    TIM_Cmd(TIM3, DISABLE);
    if (hz == 0u) {
        TIM_SetCompare2(TIM3, 0);        /* 占空比 0，静音 */
    } else {
        period = (uint16_t)(1000000u / hz);
        TIM_SetAutoreload(TIM3, (uint16_t)(period - 1u));
        TIM_SetCompare2(TIM3, (uint16_t)(period / 2u));   /* 50% 占空比 */
    }
    TIM_SetCounter(TIM3, 0);
    TIM_GenerateEvent(TIM3, TIM_EventSource_Update);
    TIM_Cmd(TIM3, ENABLE);
}

/*------------------------- 初始化 -----------------------------------------*/
void App_Init(void)
{
    GPIO_InitTypeDef io;
    TIM_TimeBaseInitTypeDef timeBase;
    TIM_OCInitTypeDef pwm;
    RCC_ClocksTypeDef clocks;
    uint32_t apb1TimerHz;

    SystemCoreClockUpdate();
    RCC_GetClocksFreq(&clocks);
    apb1TimerHz = clocks.PCLK1_Frequency;
    if (clocks.HCLK_Frequency != apb1TimerHz)
        apb1TimerHz *= 2u;               /* APB1 分频后定时器时钟倍频 */

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_AFIO, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2 | RCC_APB1Periph_TIM3 |
                           RCC_APB1Periph_TIM4, ENABLE);

    /* --- I2C 引脚：开漏输出，R7/R10 外部上拉 --- */
    PinHigh(PIN_SCL | PIN_SDA);
    io.GPIO_Pin   = PIN_SCL | PIN_SDA;
    io.GPIO_Mode  = GPIO_Mode_Out_OD;
    io.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &io);

    /* --- DS18B20：释放后由外部 PULLUP 拉高 --- */
    GPIO_ResetBits(GPIOB, PIN_DQ);
    io.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    io.GPIO_Pin  = PIN_DQ;
    GPIO_Init(GPIOB, &io);

    /* --- 按键：上拉输入 --- */
    io.GPIO_Mode = GPIO_Mode_IPU;
    io.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1;
    GPIO_Init(GPIOB, &io);
    io.GPIO_Pin = GPIO_Pin_0;
    GPIO_Init(GPIOA, &io);

    /* --- TIM2：1us 计数 --- */
    TIM_TimeBaseStructInit(&timeBase);
    timeBase.TIM_Prescaler = (uint16_t)(apb1TimerHz / 1000000u - 1u);
    timeBase.TIM_Period    = 0xFFFF;
    TIM_TimeBaseInit(TIM2, &timeBase);
    TIM_Cmd(TIM2, ENABLE);

    /* --- TIM3：PWM 驱动蜂鸣器（CH2 -> PA7） --- */
    timeBase.TIM_Period = 999;
    TIM_TimeBaseInit(TIM3, &timeBase);
    TIM_OCStructInit(&pwm);
    pwm.TIM_OCMode      = TIM_OCMode_PWM1;
    pwm.TIM_OutputState = TIM_OutputState_Enable;
    pwm.TIM_Pulse       = 0;
    TIM_OC2Init(TIM3, &pwm);
    TIM_Cmd(TIM3, ENABLE);

    io.GPIO_Mode  = GPIO_Mode_AF_PP;
    io.GPIO_Speed = GPIO_Speed_50MHz;
    io.GPIO_Pin   = GPIO_Pin_7;
    GPIO_Init(GPIOA, &io);

    /* --- TIM4：1ms 计数 --- */
    timeBase.TIM_Prescaler = (uint16_t)(apb1TimerHz / 1000u - 1u);
    timeBase.TIM_Period    = 0xFFFF;
    TIM_TimeBaseInit(TIM4, &timeBase);
    TIM_Cmd(TIM4, ENABLE);

    {
        TIM_ICInitTypeDef edge;
        GPIO_PinRemapConfig(GPIO_PartialRemap2_TIM2, ENABLE);
        TIM_ICStructInit(&edge);
        edge.TIM_Channel = TIM_Channel_3;
        edge.TIM_ICPolarity = TIM_ICPolarity_Falling;
        edge.TIM_ICSelection = TIM_ICSelection_DirectTI;
        TIM_ICInit(TIM2, &edge);
    }

    lastMilliTick = TIM_GetCounter(TIM4);
    TemperatureTask(milliseconds);

    oledReady = OledInit();
    OledText(0, "TEMP: --.- C");
    OledText(2, " LOW : 20 C");
    OledText(4, " HIGH: 35 C");
    OledText(6, "WAIT");
    UpdateTime();
    nextDisplay = milliseconds;
#ifdef DQ_PROBE
    {
        unsigned result;
        volatile unsigned gap;
        for (;;) {
            unsigned stuckHigh, stuckLow;
            Sensor_DriveLow();
            for (gap = 0; gap < 10000u; ++gap) {}
            stuckHigh = PinRead(PIN_DQ);
            Sensor_Release();
            for (gap = 0; gap < 10000u; ++gap) {}
            stuckLow = !PinRead(PIN_DQ);
            result = OneWireReset();
            OledText(6, stuckHigh ? "DQ STAYS HIGH" :
                        stuckLow ? "DQ STAYS LOW" :
                        result ? "SENSOR OK" : "NO RESPONSE");
            for (gap = 0; gap < 20000u; ++gap) {}
        }
    }
#endif
}

/*------------------------- 主循环 -----------------------------------------*/
void App_Run(void)
{
    uint32_t now;
    AlarmState alarm;

    UpdateTime();
    now = milliseconds;

    KeyTask(now);
    TemperatureTask(now);

    if (!temperatureValid)
        alarm = SENSOR_ERROR;
    else if (temperatureX16 < limitLow * 16)
        alarm = COLD;
    else if (temperatureX16 > limitHigh * 16)
        alarm = HOT;
    else
        alarm = NORMAL;

    BuzzerSet(alarm == COLD ? 1000u : (alarm == HOT ? 2000u : 0u));

    if (TimeReached(now, nextDisplay)) {
        DrawScreen(alarm);
        UpdateTime();
        nextDisplay = milliseconds + DISPLAY_MS;
    }
}
