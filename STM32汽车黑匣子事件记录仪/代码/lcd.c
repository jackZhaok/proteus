#include "lcd.h"
#include "stm32f10x.h"

#define LCD_DATA_MASK       0x00FFU
#define LCD_CS1_PIN         8U
#define LCD_CS2_PIN         9U
#define LCD_RS_PIN          10U
#define LCD_RW_PIN          11U
#define LCD_E_PIN           12U
static void LCD_SetPageColumn(uint8_t page, uint8_t x);

static uint8_t LCD_Font5x7(char ch, uint8_t col)
{
  static const uint8_t digits[10][5] = {
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}
  };
  static const uint8_t letters[26][5] = {
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}
  };

  if (ch >= '0' && ch <= '9')
  {
    return digits[ch - '0'][col];
  }
  if (ch >= 'a' && ch <= 'z')
  {
    ch = (char)(ch - 'a' + 'A');
  }
  if (ch >= 'A' && ch <= 'Z')
  {
    return letters[ch - 'A'][col];
  }

  switch (ch)
  {
    case '.': return (col==2)?0x60:0;
    case '+': return (uint8_t[]){0x08,0x08,0x3E,0x08,0x08}[col];
    case '-': return 0x08U;
    case ':': return (col == 1U || col == 2U) ? 0x36U : 0x00U;
    case ' ': return 0x00U;
    default: return 0x00U;
  }
}

static void LCD_Delay(void)
{
  volatile uint32_t i;

  for (i = 0U; i < 80U; i++)
  {
  }
}

static void LCD_WritePin(uint8_t pin,uint8_t state){
 GPIO_WriteBit(GPIOC,1u<<pin,state?Bit_SET:Bit_RESET);
}
static void LCD_WriteDataBus(uint8_t data){
 GPIO_Write(GPIOC,(GPIO_ReadOutputData(GPIOC)&0xff00u)|data);
}
static void LCD_SelectChip(uint8_t chip)
{
  LCD_WritePin(LCD_CS1_PIN, chip == 1U);
  LCD_WritePin(LCD_CS2_PIN, chip == 0U);
}

static void LCD_WriteByte(uint8_t chip, uint8_t is_data, uint8_t value)
{
  LCD_SelectChip(chip);
  LCD_WritePin(LCD_RS_PIN, is_data);
  LCD_WritePin(LCD_RW_PIN, 0U);
  LCD_WriteDataBus(value);

  LCD_WritePin(LCD_E_PIN, 1U);
  LCD_Delay();
  LCD_WritePin(LCD_E_PIN, 0U);
  LCD_Delay();
}

static void LCD_WriteCommand(uint8_t chip, uint8_t command)
{
  LCD_WriteByte(chip, 0U, command);
}

static void LCD_WriteDisplayData(uint8_t chip, uint8_t data)
{
  LCD_WriteByte(chip, 1U, data);
}

static void LCD_SetPageColumn(uint8_t page, uint8_t x)
{
  uint8_t chip = (x < 64U) ? 0U : 1U;
  uint8_t column = (uint8_t)(x % 64U);

  LCD_WriteCommand(chip, (uint8_t)(0xB8U | (page & 0x07U)));
  LCD_WriteCommand(chip, (uint8_t)(0x40U | column));
}

static void LCD_DrawChar(uint8_t x, uint8_t page, char ch)
{
  uint8_t col;

  LCD_SetPageColumn(page, x);
  for (col = 0U; col < 5U; col++)
  {
    uint8_t chip = ((x + col) < 64U) ? 0U : 1U;
    if ((x + col) == 64U)
    {
      LCD_SetPageColumn(page, (uint8_t)(x + col));
    }
    LCD_WriteDisplayData(chip, LCD_Font5x7(ch, col));
  }
  LCD_WriteDisplayData((x + 5U < 64U) ? 0U : 1U, 0x00U);
}

void LCD_Line(unsigned row,const char *s){
 static char last[8][21];
 unsigned i;
 for(i=0;i<21;i++){
  char c=*s?*s++:' ';
  if(last[row][i]!=c){LCD_DrawChar(i*6,row,c);last[row][i]=c;}
 }
}
void LCD_Init(void)
{
  GPIO_InitTypeDef config={0x1fff,GPIO_Speed_2MHz,GPIO_Mode_Out_PP};
  GPIO_Init(GPIOC,&config);
  GPIO_ResetBits(GPIOC,0x1fff);

  LCD_Delay();
  LCD_WriteCommand(0U, 0x3FU);
  LCD_WriteCommand(1U, 0x3FU);
  LCD_WriteCommand(0U, 0xC0U);
  LCD_WriteCommand(1U, 0xC0U);
}

void LCD_Clear(void)
{
  uint8_t page;
  uint8_t chip;
  uint8_t col;

  for (page = 0U; page < 8U; page++)
  {
    for (chip = 0U; chip < 2U; chip++)
    {
      LCD_WriteCommand(chip, (uint8_t)(0xB8U | page));
      LCD_WriteCommand(chip, 0x40U);
      for (col = 0U; col < 64U; col++)
      {
        LCD_WriteDisplayData(chip, 0x00U);
      }
    }
  }
}

