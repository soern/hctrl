#include <stdint.h>
#include "light_ws2812.h"
#include "common.h"

#ifndef EFFECTS_H
#define EFFECTS_H 1
void effects_tick ();
void effects_setpixel (uint8_t idx, uint8_t r, uint8_t g, uint8_t b);
void effects_init();
void effects_mode(uint8_t mode);

#define EFFECTS_STAT_MODIFIED    0x01
#define EFFECTS_STAT_INIT_DONE   0x80

#define EFFECTS_MODE_OFF         0x00

#ifndef NPIXELS
	#define NPIXELS 18
#endif
#endif
