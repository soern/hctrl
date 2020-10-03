#include "uart.h"

static volatile uint8_t _ulib_bytes_remaining;
static volatile uint8_t *_ulib_txdata;
static volatile uint8_t _ulib_txbuf[UART_TXSIZE];
static volatile uint8_t _ulib_tx_byte_num;


void uart_init(void)
{
	UBRR0H = (uint8_t) (MYUBRR >> 8);
	UBRR0L = (uint8_t) (MYUBRR);
	//UCSR0A = _BV(U2X0);
	UCSR0B = _BV(TXEN0) | _BV(TXCIE0);
	UCSR0C = _BV(USBS0) | _BV(UCSZ01) | _BV(UCSZ00);

	_ulib_bytes_remaining = 0;
	_ulib_tx_byte_num = 0;
	_ulib_txdata = _ulib_txbuf;
}

static void _ulib_start_tx ()
{
	UART_TX_PRE;
	uart_tx_byte();	
	UCSR0B |= (_BV(TXEN0) | _BV(TXCIE0));
}

static void _ulib_stop_tx ()
{
	//UCSR0B &= ~(_BV(TXEN0) | _BV(TXCIE0));
	UART_TX_POST;
}


void uart_send_data (uint8_t *d, uint8_t len)
{
	uint8_t i, k = 0;

	i = _ulib_tx_byte_num + _ulib_bytes_remaining;

	for (; i<UART_TXSIZE && k < len; i++, k++)
	{
		_ulib_txbuf[i] = d[k];
	}
	_ulib_bytes_remaining += len;
	
	if (_ulib_bytes_remaining == len)
		_ulib_start_tx();
}

// NOTE: May be called by INT
void uart_tx_byte ()
{
	UDR0 = _ulib_txdata[_ulib_tx_byte_num];

	_ulib_bytes_remaining--;
	_ulib_tx_byte_num++;
}

void uart_print_x8 (uint8_t u)
{
	static uint8_t tx_str[2] = {'0', '0'};
	
	if (u & 0xF0 < 0xA0)
		tx_str[1] = '0' + (u>>4);
	else
		tx_str[1] = 'A' + ((u>>4) - 10);
	

	if ((u & 0x0F) < 0x0A)
		tx_str[0] = '0' + (u & 0x0F);
	else
		tx_str[0] = 'A' + ((u & 0x0F) - 10);
	
	uart_send_data(tx_str, 2);
}
void uart_print_u8 (uint8_t u)
{
	static uint8_t tx_str[3] = {'0', '0', '0'};
	
	tx_str[2] = '0' + (u%10);
	tx_str[1] = '0' + ((u/10)%10);
	tx_str[0] = '0' + (u/100);

	uart_send_data(tx_str, 3);
}


ISR(USART_TX_vect)
{
	if (_ulib_bytes_remaining == 0)
	{
		_ulib_tx_byte_num = 0;
		_ulib_stop_tx();
		return;
	}
	
	uart_tx_byte();	
}
