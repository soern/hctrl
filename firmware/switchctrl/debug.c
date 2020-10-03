#include "debug.h"

void dbg_print_P (homectrl_ctx_t *ctx, const char *str)
{
	uint8_t i;
	uint8_t tx_len = _HA_HDR_SIZE(homectrl_pkt_dbg_str_t);
	const uint8_t i_max = sizeof(((homectrl_pkt_dbg_str_t *) 0)->data);

	homectrl_pkt_dbg_str_t pkt;
	
	
	/* copy until end of buffer, or if \0 encountered. */
	for (i=0; i<i_max; i++)
	{
		pkt.data[i] = str[i];
		if (str[i] == '\0')
			break;
	}

	pkt.len = i;
	tx_len += i;
	homectrl_finalize_packet (ctx, (homectrl_hdr_t *) &pkt, ha_type_dbg_str);
	
	PORTC &= ~(_BV(PC3));
	for (i=0; i<tx_len; i++)
	{
		uart0_putc (((char *) &pkt)[i]);
	}
	PORTC |= (_BV(PC3));
}
