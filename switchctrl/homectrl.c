#include "homectrl.h"

/**** Switch config ***********
 *  --> README <--
 *
 *
 *
 */

sw_stat_t sw_stat;
uint8_t sw_prio_state = 0;
uint8_t sw_tx_serial = 0;
volatile static uint8_t rxbuf[HOMECTRL_RX_BUF_SIZE];
static uint8_t rxbuf_len = 0;
static uint8_t my_addr;

void swctrl_swstat_tx ();

void swctrl_init()
{
	uint8_t i;

	sw_prio_state = 0;
	my_addr = eeprom_read_byte (HOMECTRL_EEP_ADDR);

	for (i=0; i<sizeof(sw_stat); i++)
		sw_stat[i] = 0x00;
}

void swctrl_trigger_sw_update ()
{
	sw_prio_state = 3;
	sw_tx_serial++;
	swctrl_swstat_tx ();
}


void swctrl_swstat_set (uint8_t in_block, uint8_t in_stat)
{
	uint8_t idx = in_block >> 1;
	uint8_t new_msk = 0x0F;
	uint8_t inv_msk = 0xF0;
	uint8_t new_stat = in_stat;

	if (idx >= sizeof(sw_stat))
	{
		return;
	}

	if (in_block & 0x01)
	{
		new_msk = 0xF0;
		inv_msk = 0x0F;
		new_stat <<= 4;
	}

	if (new_stat != (sw_stat[idx] & new_msk))
	{
		sw_stat[idx] &= inv_msk;
		sw_stat[idx] |= new_stat;
		swctrl_trigger_sw_update();
	}
}


void swctrl_swstat_tx (homectrl_ctx_t *ctx)
{
	const uint8_t i_max = sizeof(sw_stat_t); 
	uint8_t i;
	homectrl_pkt_swstat_t pkt;
	pkt.sw_stat[0] = 0xaa;
	pkt.sw_stat[3] = 0xaa;

	pkt.ser = sw_tx_serial;

	for (i=0; i<i_max; i++)
	{
		pkt.sw_stat[i] = sw_stat[i];
	}

	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_type_swstat);
	homectrl_tx_packet (ctx, (uint8_t *) &pkt, sizeof(homectrl_pkt_swstat_t));
}



void swctrl_tick(homectrl_ctx_t *ctx)
{
	/* last switchstate tx */
	static uint16_t next_sw_tx = 0;
	static uint16_t last_invocation = 0;
	uint16_t time_now, time_delta;

	/* switch status transmissions within current priority period */
	static uint8_t sw_tx_packets = 0;

	time_now = time_get_ms();

	/* next second? */
	if (time_now < last_invocation)
	{
		time_now += 1000;
	}
	time_delta = time_now - last_invocation;
	last_invocation = time_get_ms();

	if (time_delta > 1000)
	{
		dbg_print_P ("/me slept 2long");
		time_delta = 1000;
	}


	/* fire status packet, set up next delta, switch prio if needed */
	if (next_sw_tx <= time_delta)
	{
		if (sw_tx_packets < HOMECTRL_NUM_SW_REPEAT)
		{
			sw_tx_packets++;
		} else if (sw_prio_state > 0)
		{
			sw_prio_state--;
			sw_tx_packets = 0;
		}
		swctrl_swstat_tx(ctx);

		switch (sw_prio_state)
		{
			case 3:
				next_sw_tx = HOMECTRL_TX_INTERVAL_P0;
			break;
			case 2:
				next_sw_tx = HOMECTRL_TX_INTERVAL_P1;
			break;
			case 1:
				next_sw_tx = HOMECTRL_TX_INTERVAL_P2;
			break;

			default:
			case 0:
				next_sw_tx = HOMECTRL_TX_INTERVAL_DFLT;
			break;
		}
	} else
	{
		next_sw_tx -= time_delta;
	}
}
