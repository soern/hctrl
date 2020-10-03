#include "effects.h"


const color_t clr_red     = {255, 0, 0};
const color_t clr_green   = {0, 255, 0};
const color_t clr_blue    = {0, 0, 255};
const color_t clr_orange  = {255, 0x80, 0};
const color_t clr_white   = {255, 255, 255};
const color_t clr_black   = {0, 0, 0};
const color_t clr_yellow  = {100, 255, 0};

void effects_tick ();
void effects_setpixel (uint8_t, uint8_t, uint8_t, uint8_t);

volatile static color_t pixels[NPIXELS];

static uint8_t effects_status;
static uint8_t _effects_mode;


static void effects_update()
{
	effects_status |= EFFECTS_STAT_MODIFIED;
}


void effects_tick ()
{
	if (!(effects_status & EFFECTS_STAT_MODIFIED))
		return;

	//ws2812_sendarray ((uint8_t *) pixels, sizeof(pixels));
	ws2812_setleds ((uint8_t *) pixels, NPIXELS); 
	effects_status &= ~(EFFECTS_STAT_MODIFIED);
}
void effects_mode(uint8_t mode)
{
	uint8_t i;



	if (mode == 0x00)
	{
		for (i=0; i<NPIXELS; i++)
		{
			pixels[i][0] = 0x00;
			pixels[i][1] = 0x00;
			pixels[i][2] = 0x00;
		}
		effects_status |= EFFECTS_STAT_MODIFIED;
	}

	_effects_mode = mode;
}

void effects_setpixel (uint8_t idx, uint8_t r, uint8_t g, uint8_t b)
{
	if (_effects_mode == EFFECTS_MODE_OFF)
		return;
	/* cRGB struct order is g, r, b ... */
	pixels[idx][1] = r;
	pixels[idx][0] = g;
	pixels[idx][2] = b;

	effects_update();
}

void effects_init ()
{
	uint8_t i;
	effects_status = 0x00;

	for (i=0; i<NPIXELS; i++)
	{
		pixels[i][0] = 0;
		pixels[i][1] = 0;
		pixels[i][2] = 0;
	}

	effects_update();

}
