#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <assert.h>

#include "../host/common/debug.h"
#include "../common/homectrl_common.h"

static int _test_out_file;
#define tpf(f, a...) dprintf (_test_out_file, "%*s:%04i:\t" f "\n", 25, __func__, __LINE__, ##a)

void dump_packet (int len, uint8_t *pkt);
void dump_packet (int len, uint8_t *pkt)
{
	int i;

	dprintf (_test_out_file, "%25s:\t[", __func__);
	for (i=0; i<len; i++)
	{
		dprintf (_test_out_file, "%02x%c", pkt[i],
			(i == len-1) ? ']' : ',');
	}
	dprintf (_test_out_file, "\n");
}

int test_rx_fillbuf (homectrl_ctx_t *c)
{
	homectrl_ctx_t orig_ctx, new_ctx;
	uint8_t tvect[2][5] = {{0xAA, 0xFE, 0x11, 0x39, 0x91}, {0x39, 0x92, 0x01, 0xff, 0xAA}};
	uint8_t *tvect2 = malloc(sizeof(c->rxbuf));
	int i;

	memcpy (&orig_ctx, c, sizeof(homectrl_ctx_t));
	memcpy (&new_ctx, c, sizeof(homectrl_ctx_t));
	tpf("filling %zu bytes", sizeof(tvect));
	homectrl_rx_fillbuf (&new_ctx, tvect[0], sizeof(tvect[0]));
	homectrl_rx_fillbuf (&new_ctx, tvect[1], sizeof(tvect[1]));
	tpf ("start len: %u, fina len: %u", orig_ctx.rxbuf_len, new_ctx.rxbuf_len);
	assert (orig_ctx.rxbuf_len + sizeof(tvect) == new_ctx.rxbuf_len);

	tpf("overflowing rxbuf");
	homectrl_rx_fillbuf (&new_ctx, tvect2, sizeof(c->rxbuf));
	homectrl_rx_fillbuf (&new_ctx, tvect2, 2);
	homectrl_rx_fillbuf (&new_ctx, tvect2, sizeof(c->rxbuf));
	assert (new_ctx.rxbuf_len == sizeof(new_ctx.rxbuf));

	tpf("filling 0");
	homectrl_rx_fillbuf (&new_ctx, tvect2, 0);
	assert (new_ctx.rxbuf_len == sizeof(new_ctx.rxbuf));

	tpf("done");
	return 0;
}

int test_rxhandler (homectrl_ctx_t *c)
{
	homectrl_ctx_t old_ctx;
	homectrl_pkt_dbg_echo_t pkt_echo;
	homectrl_pkt_swstat_t   pkt_swstat =
		{
			.hdr = { .pre = HOMECTRL_PREAMBLE, .id = 0xca, .type = ha_type_swstat, .crc = 0xf2 },
			.ser = 0x52,
			.sw_stat = { 0xff, 0xff, 0xff, 0xff }
		};
	uint8_t all_predata[16];
	uint8_t pkt_rq_crc[] = {0xaa, 0xe7, 0xbc, 0x45, 0xf0, 0x90};
	uint8_t garbage[] = {0x92, 0x11, 0xAA, 0x81, 0x83, 0x00, 0x91, 0x15, 0x44, 0x33, 0x77, 0x01, 0x02, 0x03, 0x04, 0x05};
	int i;

	memset (all_predata, HOMECTRL_PREAMBLE, sizeof(all_predata));
	memset ((uint8_t *) &pkt_echo,  0xE0, sizeof(pkt_echo));
	memcpy (&old_ctx, c, sizeof(homectrl_ctx_t));

	tpf ("rxlen current: %u, inserting broken echo frame...", c->rxbuf_len);
	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_echo, sizeof(pkt_echo));
	homectrl_rx_handler (c);
	assert (old_ctx.rxbuf_len == c->rxbuf_len);

	tpf ("inserting 3x swstat packet");
	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_swstat, sizeof(pkt_swstat));
	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_swstat, sizeof(pkt_swstat));
	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_swstat, sizeof(pkt_swstat));
	tpf ("processing one swstat packet -> should call rxhandler_local()");
	homectrl_rx_handler (c);
	assert (old_ctx.rxbuf_len + 2*sizeof(pkt_swstat) == c->rxbuf_len);

	tpf ("processing one swstat packet -> should call rxhandler_local()");
	homectrl_rx_handler (c);
	assert (old_ctx.rxbuf_len + sizeof(pkt_swstat) == c->rxbuf_len);
	
	tpf ("adding garbage data");
	homectrl_rx_fillbuf (c, garbage, sizeof(garbage));
	tpf ("calling rx_handler");
	homectrl_rx_handler (c);
	homectrl_rx_handler (c);
	assert(c->rxbuf_len == 0);

	tpf("packet corruption test");
	for (i=0; i<sizeof(pkt_swstat); i++)
	{
		homectrl_rx_fillbuf (c, (uint8_t *) &pkt_swstat, sizeof(pkt_swstat));
		c->rxbuf[i] ^= 0x05;
		dump_packet (c->rxbuf_len, c->rxbuf);
		homectrl_rx_handler (c);
	}
	tpf ("post rx_handler buffer len: %i", c->rxbuf_len);


	tpf ("adding all-preamble data + broken packet + swstat");
	homectrl_rx_fillbuf (c, all_predata, sizeof(all_predata)/2);
	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_echo, sizeof(pkt_echo));
	homectrl_rx_fillbuf (c, all_predata, sizeof(all_predata)/2);

	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_swstat, sizeof(pkt_swstat));
	dump_packet (c->rxbuf_len, c->rxbuf);
	/* buffer holds 16x preambles, followed by swstat */
	for (int i=0; i<=sizeof(all_predata); i++)
	{
		homectrl_rx_handler (c);
		tpf("size after handling = %u", c->rxbuf_len);
		dump_packet (c->rxbuf_len, c->rxbuf);
	}

	tpf ("processing one swstat packet -> should call rxhandler_local()");
	homectrl_rx_handler (c);
	assert (old_ctx.rxbuf_len == c->rxbuf_len);
	
	tpf ("adding crc check packet -> should call rxhandler_local");
	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_rq_crc, sizeof(pkt_rq_crc));
	homectrl_rx_handler (c);
	assert (old_ctx.rxbuf_len == c->rxbuf_len);

	homectrl_rx_fillbuf (c, (uint8_t *) &pkt_swstat, sizeof(pkt_swstat));
	tpf ("rxlen current: %u", c->rxbuf_len);
	homectrl_rx_handler (c);
	tpf ("rxlen new: %u", c->rxbuf_len);

	return 0;
}

// src ca, serial 52, data ff ff ff ff, chk: f2
// swstat packet: src ca, serial 55, data ff ff bf ff, chk: 5d [ ok ] 

extern void homectrl_rx_handler_local (homectrl_ctx_t *ctx);
void homectrl_rx_handler_local (homectrl_ctx_t *ctx)
{
	tpf("called with rxbuf_len = %u", ctx->rxbuf_len);
	dump_packet (ctx->rxbuf_len, ctx->rxbuf);
}

int main (int ac, char *av[])
{
	homectrl_ctx_t ctx;
	_test_out_file = 0;

	test_rx_fillbuf (&ctx);
	test_rxhandler (&ctx);
	
	/* if no assert() killed us, we have passed all tests */
	printf("tests completed successfully\n");
	return 0;
}
