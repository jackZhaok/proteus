#include "stm32f1xx_hal.h"
void Display_WritePin(uint16_t pin, unsigned high)
{
    HAL_GPIO_WritePin(GPIOB, pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

#include "stm32f1xx_ll_gpio.h"

void Sensor_DriveLow(void)
{
    /* PB10 latch is initialized low and remains low throughout 1-Wire. */
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_10,
                      LL_GPIO_MODE_OUTPUT_2MHz | LL_GPIO_OUTPUT_OPENDRAIN);
}

void Sensor_Release(void)
{
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_10, LL_GPIO_MODE_FLOATING);
}

/* Keep the two mode writes adjacent, without an application call between them. */
#if defined(__CC_ARM)
#pragma push
#pragma O3
#endif
void Sensor_ShortPulse(void)
{
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_10,
                      LL_GPIO_MODE_OUTPUT_2MHz | LL_GPIO_OUTPUT_OPENDRAIN);
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_10, LL_GPIO_MODE_FLOATING);
}
#if defined(__CC_ARM)
#pragma pop
#endif
