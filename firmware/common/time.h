#include <avr/interrupt.h>
#include <avr/io.h>

#ifndef TIME_H
#define TIME_H

/*
struct time_task_ctx_s;
typedef void (*time_task_t) (struct *time_task_ctx_s);
typedef struct time_task_ctx_s
{
	time_task_t task;
	// next execution?
} time_task_ctx_t;
*/
void time_init();
uint16_t time_get_ms();
uint8_t time_get_qms();
uint8_t time_get_s();
uint8_t time_get_m();
uint8_t time_get_h();

uint16_t time_get_uptime_h();

#endif
