#include <stdint.h>
#include <avr/io.h>

#pragma once

#define UART_TX_PRE (PORTC |= (_BV(PC3)));     (PORTB |= (_BV(PB5)))
#define UART_TX_POST (PORTC &= ~(_BV(PC3)));   (PORTB &= (~(_BV(PB5))))

#ifndef COMMON_H
#define COMMON_H 1


typedef uint8_t color_t[3];
#endif
