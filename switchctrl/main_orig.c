#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>

#include "light_ws2812.h"


// F_CPU is 8... *sigh*
//#define MYUBBR ((F_CPU/16/57600)-1)
#define MYUBBR 8

typedef struct
{
	uint8_t pos;
	uint8_t len;
	char *buf; 
} uart_queue_t;

static uart_queue_t uq;

void uart_print_str (char *str, uint8_t len)
{
	uq.buf = str;
	uq.len = len-1;
}


ISR(USART_TX_vect)
{
	if (uq.pos >= uq.len)
		return;
	
	UDR0 = uq.buf[uq.pos];
	uq.pos++;
}

ISR(TIMER0_COMPA_vect)
{
	static uint8_t c = 0;
	static uint8_t s = 0;


	if (c++ < 125)
		return;
	
	c = 0;
	UDR0 = '0' + (s % 10);

	if (s++ < 60)
		return;
	
	
	UDR0 = '\n';
	s = 0;
	PORTB ^= _BV(PB5);
}

void led_activate (uint8_t id)
{
	struct cRGB loff = { .r =0, .g=0, .b =0 };
	struct cRGB lon = { .r =0, .g=0, .b =255 };
}


int main (void)
{
	char tstr[] = "Nakka!\n";

	UBRR0H = (uint8_t) (MYUBBR >> 8);
	UBRR0L = (uint8_t) (MYUBBR);
	UCSR0A = _BV(U2X0);
	UCSR0B = _BV(TXEN0) | _BV(TXCIE0);
	UCSR0C = _BV(USBS0) | _BV(UCSZ01) | _BV(UCSZ00);

	DDRB |= _BV(PB5);
	PORTB |= _BV(PB5);
	clock_prescale_set(clock_div_4);
	TCCR0A = _BV(WGM01);
	TCCR0B = _BV(CS02) | _BV(CS00); /* clk / 1024 */
	TIMSK0 = _BV(OCIE0A);
	OCR0A = 125;
	uart_print_str(tstr, 7);
	sei();

	while (42);
	return 0;
}
