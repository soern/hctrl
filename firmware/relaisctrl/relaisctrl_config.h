#pragma once

#ifndef HOMECTRL_TX_INTERVAL_DFLT
	#define HOMECTRL_TX_INTERVAL_DFLT 3701
#endif
#ifndef HOMECTRL_TX_INTERVAL_P1
	#define HOMECTRL_TX_INTERVAL_P1 131
#endif

#define UART_TX_PRE (PORTC |= (_BV(PC3)));     (PORTB |= (_BV(PB5)))
#define UART_TX_POST (PORTC &= ~(_BV(PC3)));   (PORTB &= (~(_BV(PB5))))
