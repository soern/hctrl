#include <string.h> /* memcpy */

#include "onewire.h"
#include "ds18x20.h"
#include "homectrl.h"
#include <homectrl_common.h>
#include <protocol.h>
#include "time.h"

#ifndef OW_TEMP_H
#define OW_TEMP_H

uint8_t ow_temp_init();
void ow_temp_tick(homectrl_ctx_t *ctx);

#endif
