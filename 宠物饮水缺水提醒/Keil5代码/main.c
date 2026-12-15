#include "water_hal.h"

#define LOW_LIMIT 51
#define RECOVERY_LIMIT 64

typedef enum {
    WATER_OK,
    WATER_LOW,
    WATER_ADC_ERROR
} WaterState;

static void show_state(WaterState state)
{
    switch (state) {
    case WATER_LOW:
        HAL_DisplayLine(1, "LOW WATER       ");
        break;
    case WATER_ADC_ERROR:
        HAL_DisplayLine(1, "ADC ERROR       ");
        break;
    default:
        HAL_DisplayLine(1, "WATER OK        ");
        break;
    }
}

void main(void)
{
    unsigned char sample;
    WaterState state;
    WaterState last_displayed = WATER_ADC_ERROR;
    bit display_ready = 0;
    bit low_water = 0;

    HAL_Init();
    HAL_DisplayLine(0, "PET WATER LEVEL ");

    while (1) {
        if (!HAL_ReadWaterSample(&sample)) {
            state = WATER_ADC_ERROR;
        } else {
            if (sample < LOW_LIMIT) {
                low_water = 1;
            } else if (sample >= RECOVERY_LIMIT) {
                low_water = 0;
            }
            state = low_water ? WATER_LOW : WATER_OK;
        }

        HAL_SetAlarm(state == WATER_LOW);
        if (!display_ready || state != last_displayed) {
            show_state(state);
            last_displayed = state;
            display_ready = 1;
        }
        HAL_DelayMs(50);
    }
}
