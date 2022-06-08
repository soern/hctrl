#include <avr/io.h>

int main(void)
{
	DDRD &= ~(_BV(PD6) | _BV(PD5) | _BV(PD4) | _BV(PD3));
	PORTD|= (_BV(PD6) | _BV(PD5) | _BV(PD4) | _BV(PD3));

	DDRB |= _BV(PB5);

	while(1)
	{
		if (PIND & _BV(PD6))
			PORTB |= _BV(PB5);
		else
			PORTB &= ~(_BV(PB5));
	}
}
