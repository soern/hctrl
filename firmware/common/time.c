#include "time.h"

static volatile uint16_t time_ms;
static volatile uint8_t  time_s;
static volatile uint8_t  time_m;
static volatile uint8_t  time_h;

static volatile uint16_t uptime_h;

void time_init()
{
	/* CLK / 64 ==> 250 ticks/ms */
	TCCR0B = _BV(CS01) | _BV(CS00);
	
	/* CompA interrupt enabled */
	TIMSK0 = _BV(OCIE0A);

	OCR0A = 250;

	time_ms = 0;
	time_s = 0;
	time_m = 0;
	time_h = 0;

	uptime_h = 0;
}

uint8_t time_get_s()
{
	return time_s;
}
uint8_t time_get_qms()
{
	return (uint8_t) (time_ms >> 2);
}

uint16_t time_get_ms()
{
	return time_ms;
}

uint8_t time_get_m()
{
	return time_m;
}

uint8_t time_get_h()
{
	return time_h;
}

uint16_t time_get_uptime_h()
{
	return uptime_h;
}

ISR(TIMER0_COMPA_vect)
{
	time_ms++;
	if (time_ms < 1000)
		return;
	
	time_ms = 0;
	time_s++;

	if (time_s < 60)
		return;
	
	time_s = 0;
	time_m++;

	if (time_m < 60)
		return;
	
	time_m = 0;
	time_h++;
	uptime_h++;
}
