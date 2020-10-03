#include <stdint.h>
#include <stdlib.h>
#include "usart.h"

#include "../common/protocol.h"
#include "../common/homectrl_common.h"

#ifndef SWCTRL_DBG_H
#define SWCTRL_DBG_H
#include "homectrl.h"
void dbg_print_P (homectrl_ctx_t *ctx, const char *str);

#endif
