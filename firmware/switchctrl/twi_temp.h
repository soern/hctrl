#include "homectrl.h"
#include <homectrl_common.h>
#include <protocol.h>
#include <twi_master.h>
#include "time.h"

#ifndef TWI_TEMP_H
#define TWI_TEMP_H


void twi_temp_init();
void twi_temp_tick();
#endif /* ifndef TWI_TEMP_H */
