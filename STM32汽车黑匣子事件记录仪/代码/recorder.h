#ifndef RECORDER_H
#define RECORDER_H
#include <stdint.h>
typedef struct {
 uint32_t id;
 uint16_t speed;
 uint8_t time[7]; /* DS1307 BCD, seconds first */
 uint8_t event;
 uint16_t crc;
} Record;
extern volatile uint32_t ms;
void bus_init(void);
int clock_read(uint8_t *t);
int clock_set(uint8_t *t);
int restore(void);
int append_record(Record r);
int fetch(unsigned event,uint32_t id,Record *r);
uint32_t latest(unsigned event);
unsigned capacity(unsigned event);
#endif
