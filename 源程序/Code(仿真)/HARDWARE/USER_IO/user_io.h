#ifndef __USER_IO_H
#define __USER_IO_H	 
#include "sys.h"

#define RELAY_HEAT PAout(4)
#define LED PAout(5)
#define BUZZER PCout(0)

#define RELAY_HEAT_OFF (RELAY_HEAT = 0)
#define RELAY_HEAT_ON (RELAY_HEAT = 1)

#define LED_OFF (LED = 1)
#define LED_ON (LED = 0)

#define BUZZER_OFF (BUZZER = 1)
#define BUZZER_ON (BUZZER = 0)

void USER_IO_Init(void);

#endif
