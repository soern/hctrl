
#define HOMECTRL_RXBUF_LEN 140

typedef struct
{
	uint8_t my_addr;
	uint8_t rxbuf[HOMECTRL_RXBUF_LEN];

	uint8_t rxbuf_len;
	uint8_t expect_len;
} homectrl_ctx_t;
