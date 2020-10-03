#include <avr/io.h>
#include <stdint.h>
#include <avr/interrupt.h>

#include "common.h"

#ifndef UARTLIB_H
#define UARTLIB_H

#ifndef UARTLIB_BAUDRATE
#define UARTLIB_BAUDRATE 57600L

#define MYUBRR ((uint16_t) ((unsigned long) ((F_CPU/16L)/UARTLIB_BAUDRATE)-1))

#define UART_TXSIZE 32 

#ifndef UART_TX_PRE
	#warning NIL Uart TX PRE def ************************************
	#define UART_TX_PRE
#endif
#ifndef UART_TX_POST
	#warning NIL Uart TX Post def
	#define UART_TX_POST
#endif
#endif

void uart_init();
void uart_tx_byte(); 

void uart_send_data (uint8_t *d, uint8_t len);
#define uart_print_strn(a,b) uart_send_data ((uint8_t *) a, b)
#define uart_print_str(a) uart_send_data ((uint8_t *) a, sizeof((a))-1)

void uart_print_u8 (uint8_t u);
void uart_print_x8 (uint8_t u);

#endif
