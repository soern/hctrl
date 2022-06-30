#include <stdint.h>
#include <stdlib.h>
#include <avr/io.h>

#include "homectrl_common.h"

#ifndef DEBUG_H
#define DEBUG_H

#include "uart.h"

#include "protocol.h"

//#include "homectrl_fw_common.h"
void dbg_print_P (const char *);

#endif /* ifdef DEBUG_H */

