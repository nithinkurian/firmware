/*
 * Nucleo-H743ZI RMII Ethernet + LAN8742A: MAC/DMA, ARP, ICMP echo, and a tiny TCP/HTTP
 * server on :80 (GET /). Polling RX (no ETH IRQ yet). Descriptors/buffers in D2 SRAM (.eth_dma).
 *
 * Docs: RM0433 ETH; UM1974 RMII pins; docs/roadmap.md (Done — Bench LAN).
 */

#include "hal_eth.h"
#include "eth_regs.h"
#include "gpio_pins.h"
#include "hal_cpu.h"
#include "log.h"
#include <string.h>

#define TAG			"eth"
#define ETH_RX_DESC_CNT		4U
#define ETH_TX_DESC_CNT		4U
#define ETH_RX_BUF_SIZE		1524U
#define ETH_PHY_ADDR		0U
#define PHY_BCR			0U
#define PHY_BSR			1U
#define PHY_ID1			2U
#define PHY_BSR_LINK		(1U << 2)
#define PHY_BCR_RESET		(1U << 15)

#define ETH_TYPE_ARP		0x0806U
#define ETH_TYPE_IP		0x0800U
#define ARP_OP_REQUEST		1U
#define ARP_OP_REPLY		2U
#define IP_PROTO_ICMP		1U
#define IP_PROTO_TCP		6U
#define ICMP_ECHO		8U
#define ICMP_ECHOREPLY		0U

#define TCP_FIN			0x01U
#define TCP_SYN			0x02U
#define TCP_RST			0x04U
#define TCP_PSH			0x08U
#define TCP_ACK			0x10U

#define ETH_MTLTQOMR_TSF	(1UL << 1)
#define ETH_MTLRQOMR_RSF	(1UL << 5)

extern uint32_t SystemCoreClock;

static uint8_t g_mac[6];
static const uint8_t g_ip[4] = { ETH_IP_A, ETH_IP_B, ETH_IP_C, ETH_IP_D };
static bool g_ready;
static bool g_link;
static uint32_t g_rx_n;
static uint32_t g_tx_n;
static uint32_t g_http_n;
static uint32_t g_tx_idx;
static uint32_t g_rx_idx;
static uint32_t g_isn;

typedef enum
{
	TCP_IDLE = 0,
	TCP_ESTAB,
	TCP_CLOSEWAIT
} tcp_state_t;

static tcp_state_t g_tcp_state;
static uint8_t g_peer_mac[6];
static uint8_t g_peer_ip[4];
static uint16_t g_peer_port;
static uint32_t g_tcp_snd_nxt;	/* next seq we send */
static uint32_t g_tcp_rcv_nxt;	/* next seq we expect */

__attribute__((section(".eth_dma"), aligned(32)))
static eth_dma_desc_t g_rx_desc[ETH_RX_DESC_CNT];
__attribute__((section(".eth_dma"), aligned(32)))
static eth_dma_desc_t g_tx_desc[ETH_TX_DESC_CNT];
__attribute__((section(".eth_dma"), aligned(32)))
static uint8_t g_rx_buf[ETH_RX_DESC_CNT][ETH_RX_BUF_SIZE];
__attribute__((section(".eth_dma"), aligned(32)))
static uint8_t g_tx_buf[ETH_TX_DESC_CNT][ETH_RX_BUF_SIZE];
/* Reply scratch in D2 SRAM — not on the eth task stack (ICMP echo can be ~1500 B). */
__attribute__((section(".eth_dma"), aligned(32)))
static uint8_t g_reply[ETH_RX_BUF_SIZE];

static uint16_t checksum16(const void *data, uint32_t len)
{
	const uint8_t *p = (const uint8_t *)data;
	uint32_t sum = 0;
	while(len > 1U)
	{
		sum += ((uint32_t)p[0] << 8) | p[1];
		p += 2;
		len -= 2U;
	}
	if(len != 0U)
	{
		sum += (uint32_t)p[0] << 8;
	}
	while((sum >> 16) != 0U)
	{
		sum = (sum & 0xFFFFU) + (sum >> 16);
	}
	return (uint16_t)~sum;
}

static void uid_mac(uint8_t mac[6])
{
	const uint32_t *uid = (const uint32_t *)0x1FF1E800UL;
	mac[0] = 0x02;	/* locally administered, unicast */
	mac[1] = (uint8_t)(uid[0] >> 0);
	mac[2] = (uint8_t)(uid[0] >> 8);
	mac[3] = (uint8_t)(uid[1] >> 0);
	mac[4] = (uint8_t)(uid[1] >> 8);
	mac[5] = (uint8_t)(uid[2] >> 0);
}

static void rmii_gpio(void)
{
	/* AF11 ETH: PA1 REF_CLK, PA2 MDIO, PA7 CRS_DV; PC1 MDC, PC4/5 RXD; PB13 TXD1; PG11 TX_EN, PG13 TXD0 */
	const GPIO_Handle_t pins[] = {
		{ GPIOA, { 1,  GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOA, { 2,  GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOA, { 7,  GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOC, { 1,  GPIO_MODE_ALTFN, GPIO_OP_SPEED_LOW,  GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOC, { 4,  GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOC, { 5,  GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOB, { 13, GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOG, { 11, GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
		{ GPIOG, { 13, GPIO_MODE_ALTFN, GPIO_OP_SPEED_HIGH, GPIO_PIN_NO_PUPD, GPIO_OP_TYPE_PP, 11 } },
	};
	for(uint32_t i = 0; i < (sizeof(pins) / sizeof(pins[0])); i++)
	{
		gpio_pin_init(&pins[i]);
	}
}

static void mdio_set_clock(void)
{
	/* MACMDIOAR CR from HCLK (≈ SystemCoreClock on this board). */
	uint32_t cr;
	if(SystemCoreClock < 35000000U)
	{
		cr = 2U;	/* /16, 20–35 MHz */
	}
	else if(SystemCoreClock < 60000000U)
	{
		cr = 3U;	/* /26, 35–60 MHz */
	}
	else if(SystemCoreClock < 100000000U)
	{
		cr = 0U;	/* /42, 60–100 MHz */
	}
	else if(SystemCoreClock < 150000000U)
	{
		cr = 1U;	/* /62, 100–150 MHz */
	}
	else
	{
		cr = 4U;	/* /102, 150–250 MHz */
	}
	uint32_t ar = ETH->MACMDIOAR;
	ar &= ~(0xFUL << ETH_MACMDIOAR_CR_Pos);
	ar |= (cr << ETH_MACMDIOAR_CR_Pos);
	ETH->MACMDIOAR = ar;
}

static bool mdio_read(uint8_t reg, uint16_t *out)
{
	uint32_t t = 0;
	while((ETH->MACMDIOAR & ETH_MACMDIOAR_MB) != 0U)
	{
		if(++t > 100000U)
		{
			return false;
		}
	}
	ETH->MACMDIOAR = (ETH->MACMDIOAR & (0xFUL << ETH_MACMDIOAR_CR_Pos))
		| ((uint32_t)ETH_PHY_ADDR << ETH_MACMDIOAR_PA_Pos)
		| ((uint32_t)reg << ETH_MACMDIOAR_RDA_Pos)
		| ETH_MACMDIOAR_MOC_READ
		| ETH_MACMDIOAR_MB;
	t = 0;
	while((ETH->MACMDIOAR & ETH_MACMDIOAR_MB) != 0U)
	{
		if(++t > 100000U)
		{
			return false;
		}
	}
	*out = (uint16_t)(ETH->MACMDIODR & 0xFFFFU);
	return true;
}

static bool mdio_write(uint8_t reg, uint16_t val)
{
	uint32_t t = 0;
	while((ETH->MACMDIOAR & ETH_MACMDIOAR_MB) != 0U)
	{
		if(++t > 100000U)
		{
			return false;
		}
	}
	ETH->MACMDIODR = val;
	ETH->MACMDIOAR = (ETH->MACMDIOAR & (0xFUL << ETH_MACMDIOAR_CR_Pos))
		| ((uint32_t)ETH_PHY_ADDR << ETH_MACMDIOAR_PA_Pos)
		| ((uint32_t)reg << ETH_MACMDIOAR_RDA_Pos)
		| ETH_MACMDIOAR_MOC_WRITE
		| ETH_MACMDIOAR_MB;
	t = 0;
	while((ETH->MACMDIOAR & ETH_MACMDIOAR_MB) != 0U)
	{
		if(++t > 100000U)
		{
			return false;
		}
	}
	return true;
}

static void desc_init(void)
{
	for(uint32_t i = 0; i < ETH_RX_DESC_CNT; i++)
	{
		g_rx_desc[i].DESC0 = (uint32_t)&g_rx_buf[i][0];
		g_rx_desc[i].DESC1 = 0;
		g_rx_desc[i].DESC2 = 0;
		g_rx_desc[i].DESC3 = ETH_DMADESC_OWN | ETH_DMARXNDESCRF_BUF1V | ETH_DMARXNDESCRF_IOC;
	}
	for(uint32_t i = 0; i < ETH_TX_DESC_CNT; i++)
	{
		g_tx_desc[i].DESC0 = 0;
		g_tx_desc[i].DESC1 = 0;
		g_tx_desc[i].DESC2 = 0;
		g_tx_desc[i].DESC3 = 0;
	}
	g_tx_idx = 0;
	g_rx_idx = 0;
}

static bool eth_tx(const uint8_t *frame, uint32_t len)
{
	if((len == 0U) || (len > ETH_RX_BUF_SIZE))
	{
		return false;
	}
	/* Pad to minimum Ethernet frame without FCS (60 B); MAC adds CRC. */
	uint32_t tx_len = len;
	if(tx_len < 60U)
	{
		tx_len = 60U;
	}
	eth_dma_desc_t *d = &g_tx_desc[g_tx_idx];
	uint32_t t = 0;
	while((d->DESC3 & ETH_DMADESC_OWN) != 0U)
	{
		if(++t > 1000000U)
		{
			LOG_ERR(TAG, "TX OWN timeout DMACSR=0x%08lx", (unsigned long)ETH->DMACSR);
			return false;
		}
	}
	memset(g_tx_buf[g_tx_idx], 0, tx_len);
	memcpy(g_tx_buf[g_tx_idx], frame, len);
	d->DESC0 = (uint32_t)&g_tx_buf[g_tx_idx][0];
	d->DESC1 = 0;
	d->DESC2 = tx_len & ETH_DMATXNDESCRF_B1L_Msk;
	/* OWN last; FL in TDES3 as Cube does (Micropython omits FL — both work for single buf). */
	__asm volatile("dsb" ::: "memory");
	d->DESC3 = ETH_DMADESC_OWN | ETH_DMATXNDESCRF_FD | ETH_DMATXNDESCRF_LD | tx_len;
	uint32_t next = g_tx_idx + 1U;
	if(next >= ETH_TX_DESC_CNT)
	{
		next = 0;
	}
	__asm volatile("dsb" ::: "memory");
	if((ETH->DMACSR & ETH_DMACSR_TBU) != 0U)
	{
		ETH->DMACSR = ETH_DMACSR_TBU;
	}
	ETH->DMACTDTPR = (uint32_t)&g_tx_desc[next];
	g_tx_idx = next;
	g_tx_n++;
	return true;
}

static uint32_t rd32be(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
		| ((uint32_t)p[2] << 8) | p[3];
}

static void wr16be(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static void wr32be(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint16_t tcp_checksum(const uint8_t sip[4], const uint8_t dip[4],
	const uint8_t *tcp, uint16_t tcp_len)
{
	uint32_t sum = 0;
	sum += ((uint32_t)sip[0] << 8) | sip[1];
	sum += ((uint32_t)sip[2] << 8) | sip[3];
	sum += ((uint32_t)dip[0] << 8) | dip[1];
	sum += ((uint32_t)dip[2] << 8) | dip[3];
	sum += IP_PROTO_TCP;
	sum += tcp_len;
	const uint8_t *p = tcp;
	uint16_t left = tcp_len;
	while(left > 1U)
	{
		sum += ((uint32_t)p[0] << 8) | p[1];
		p += 2;
		left = (uint16_t)(left - 2U);
	}
	if(left != 0U)
	{
		sum += (uint32_t)p[0] << 8;
	}
	while((sum >> 16) != 0U)
	{
		sum = (sum & 0xFFFFU) + (sum >> 16);
	}
	return (uint16_t)~sum;
}

/* Build Ethernet + IPv4 + TCP (+ optional payload) into g_reply and transmit. */
static bool tcp_send(uint8_t flags, uint32_t seq, uint32_t ack,
	const uint8_t *payload, uint16_t plen)
{
	const uint16_t tcp_hdr = 20U;
	const uint16_t ip_len = (uint16_t)(20U + tcp_hdr + plen);
	const uint32_t frame_len = 14U + ip_len;
	if(frame_len > sizeof(g_reply))
	{
		return false;
	}
	memset(g_reply, 0, frame_len);
	memcpy(&g_reply[0], g_peer_mac, 6);
	memcpy(&g_reply[6], g_mac, 6);
	g_reply[12] = 0x08;
	g_reply[13] = 0x00;
	g_reply[14] = 0x45;
	wr16be(&g_reply[14 + 2], ip_len);
	g_reply[14 + 8] = 64;	/* TTL */
	g_reply[14 + 9] = IP_PROTO_TCP;
	memcpy(&g_reply[14 + 12], g_ip, 4);
	memcpy(&g_reply[14 + 16], g_peer_ip, 4);
	g_reply[14 + 10] = 0;
	g_reply[14 + 11] = 0;
	uint16_t ip_csum = checksum16(&g_reply[14], 20U);
	wr16be(&g_reply[14 + 10], ip_csum);

	uint8_t *tcp = &g_reply[14 + 20];
	wr16be(&tcp[0], (uint16_t)ETH_HTTP_PORT);
	wr16be(&tcp[2], g_peer_port);
	wr32be(&tcp[4], seq);
	wr32be(&tcp[8], ack);
	tcp[12] = (uint8_t)((tcp_hdr / 4U) << 4);
	tcp[13] = flags;
	wr16be(&tcp[14], 1460);	/* window */
	if((payload != NULL) && (plen != 0U))
	{
		memcpy(&tcp[tcp_hdr], payload, plen);
	}
	tcp[16] = 0;
	tcp[17] = 0;
	uint16_t tsum = tcp_checksum(g_ip, g_peer_ip, tcp, (uint16_t)(tcp_hdr + plen));
	wr16be(&tcp[16], tsum);
	return eth_tx(g_reply, frame_len);
}

static void http_respond(void)
{
	static const char body[] =
		"Nucleo-H743ZI firmware\r\n"
		"static 192.168.1.61 — ARP, ICMP, HTTP GET /\r\n";
	char msg[256];
	int n = 0;
	/* snprintf may pull floats on some newlibs; build the tiny response by hand. */
	const char *hdr =
		"HTTP/1.0 200 OK\r\n"
		"Content-Type: text/plain\r\n"
		"Connection: close\r\n"
		"Content-Length: ";
	while(hdr[n] != '\0')
	{
		msg[n] = hdr[n];
		n++;
	}
	unsigned body_len = (unsigned)(sizeof(body) - 1U);
	char digits[8];
	unsigned d = 0;
	unsigned v = body_len;
	if(v == 0U)
	{
		digits[d++] = '0';
	}
	else
	{
		char rev[8];
		unsigned r = 0;
		while(v != 0U)
		{
			rev[r++] = (char)('0' + (v % 10U));
			v /= 10U;
		}
		while(r != 0U)
		{
			digits[d++] = rev[--r];
		}
	}
	for(unsigned i = 0; i < d; i++)
	{
		msg[n++] = digits[i];
	}
	msg[n++] = '\r';
	msg[n++] = '\n';
	msg[n++] = '\r';
	msg[n++] = '\n';
	for(unsigned i = 0; i < body_len; i++)
	{
		msg[n++] = body[i];
	}
	if(tcp_send((uint8_t)(TCP_ACK | TCP_PSH | TCP_FIN), g_tcp_snd_nxt, g_tcp_rcv_nxt,
		(const uint8_t *)msg, (uint16_t)n))
	{
		g_tcp_snd_nxt += (uint32_t)n + 1U;	/* payload + FIN */
		g_tcp_state = TCP_CLOSEWAIT;
		g_http_n++;
		LOG_INF(TAG, "HTTP 200 (%u bytes)", (unsigned)n);
	}
}

static void handle_tcp(const uint8_t *frame, uint32_t len, uint8_t ihl)
{
	uint32_t tcp_off = 14U + ihl;
	if(tcp_off + 20U > len)
	{
		return;
	}
	const uint8_t *tcp = &frame[tcp_off];
	uint16_t sport = (uint16_t)(((uint16_t)tcp[0] << 8) | tcp[1]);
	uint16_t dport = (uint16_t)(((uint16_t)tcp[2] << 8) | tcp[3]);
	if(dport != ETH_HTTP_PORT)
	{
		return;
	}
	uint32_t seq = rd32be(&tcp[4]);
	uint32_t ack = rd32be(&tcp[8]);
	uint8_t doff = (uint8_t)((tcp[12] >> 4) * 4U);
	uint8_t flags = tcp[13];
	if((doff < 20U) || ((tcp_off + doff) > len))
	{
		return;
	}
	uint16_t ip_total = (uint16_t)(((uint16_t)frame[14 + 2] << 8) | frame[14 + 3]);
	if(ip_total < (ihl + doff))
	{
		return;
	}
	uint16_t plen = (uint16_t)(ip_total - ihl - doff);
	const uint8_t *payload = &tcp[doff];

	if((flags & TCP_RST) != 0U)
	{
		g_tcp_state = TCP_IDLE;
		return;
	}

	/* New connection: SYN (ignore if we already have one — reset and accept). */
	if(((flags & TCP_SYN) != 0U) && ((flags & TCP_ACK) == 0U))
	{
		memcpy(g_peer_mac, &frame[6], 6);
		memcpy(g_peer_ip, &frame[14 + 12], 4);
		g_peer_port = sport;
		g_isn += 0x1000U;
		g_tcp_snd_nxt = g_isn;
		g_tcp_rcv_nxt = seq + 1U;
		if(tcp_send((uint8_t)(TCP_SYN | TCP_ACK), g_tcp_snd_nxt, g_tcp_rcv_nxt, NULL, 0))
		{
			g_tcp_snd_nxt++;	/* SYN consumes one seq */
			g_tcp_state = TCP_ESTAB;
			LOG_DBG(TAG, "TCP SYN-ACK :%u", (unsigned)sport);
		}
		return;
	}

	if(g_tcp_state == TCP_IDLE)
	{
		return;
	}
	/* Drop segments that are not for the current peer/port. */
	if((sport != g_peer_port)
	   || (memcmp(g_peer_ip, &frame[14 + 12], 4) != 0))
	{
		return;
	}

	if(g_tcp_state == TCP_CLOSEWAIT)
	{
		if((flags & TCP_ACK) != 0U)
		{
			g_tcp_state = TCP_IDLE;
			LOG_DBG(TAG, "TCP closed");
		}
		return;
	}

	/* ESTAB: advance rcv_nxt over payload / FIN, serve GET, ACK FINs. */
	if(seq != g_tcp_rcv_nxt)
	{
		/* Simple stack: ignore out-of-order; peer will retransmit. */
		(void)ack;
		return;
	}
	g_tcp_rcv_nxt += plen;
	if((flags & TCP_FIN) != 0U)
	{
		g_tcp_rcv_nxt++;
		(void)tcp_send(TCP_ACK, g_tcp_snd_nxt, g_tcp_rcv_nxt, NULL, 0);
		g_tcp_state = TCP_IDLE;
		return;
	}
	if(plen == 0U)
	{
		return;
	}
	/* Look for an HTTP request line. */
	bool is_get = false;
	if((plen >= 3U) && (payload[0] == 'G') && (payload[1] == 'E') && (payload[2] == 'T'))
	{
		is_get = true;
	}
	if(is_get)
	{
		http_respond();
	}
	else
	{
		(void)tcp_send(TCP_ACK, g_tcp_snd_nxt, g_tcp_rcv_nxt, NULL, 0);
	}
}

static void handle_icmp(uint8_t *frame, uint32_t len, uint8_t ihl)
{
	uint32_t icmp_off = 14U + ihl;
	if((icmp_off + 8U > len) || (frame[icmp_off] != ICMP_ECHO))
	{
		return;
	}
	if(len > sizeof(g_reply))
	{
		return;
	}
	memcpy(g_reply, frame, len);
	memcpy(&g_reply[0], &frame[6], 6);
	memcpy(&g_reply[6], g_mac, 6);
	memcpy(&g_reply[14 + 16], &frame[14 + 12], 4);
	memcpy(&g_reply[14 + 12], g_ip, 4);
	g_reply[14 + 10] = 0;
	g_reply[14 + 11] = 0;
	uint16_t ip_csum = checksum16(&g_reply[14], ihl);
	g_reply[14 + 10] = (uint8_t)(ip_csum >> 8);
	g_reply[14 + 11] = (uint8_t)ip_csum;
	g_reply[icmp_off] = ICMP_ECHOREPLY;
	g_reply[icmp_off + 2] = 0;
	g_reply[icmp_off + 3] = 0;
	uint16_t icmp_len = (uint16_t)(len - icmp_off);
	uint16_t icmp_csum = checksum16(&g_reply[icmp_off], icmp_len);
	g_reply[icmp_off + 2] = (uint8_t)(icmp_csum >> 8);
	g_reply[icmp_off + 3] = (uint8_t)icmp_csum;
	(void)eth_tx(g_reply, len);
	LOG_DBG(TAG, "ICMP echo reply");
}

static void handle_frame(uint8_t *frame, uint32_t len)
{
	if(len < 34U)
	{
		return;
	}
	uint16_t etype = (uint16_t)(((uint16_t)frame[12] << 8) | frame[13]);
	if((etype == ETH_TYPE_ARP) && (len >= 42U))
	{
		uint16_t op = (uint16_t)(((uint16_t)frame[20] << 8) | frame[21]);
		if((op == ARP_OP_REQUEST)
		   && (frame[38] == g_ip[0]) && (frame[39] == g_ip[1])
		   && (frame[40] == g_ip[2]) && (frame[41] == g_ip[3]))
		{
			uint8_t out[42];
			memcpy(&out[0], &frame[6], 6);
			memcpy(&out[6], g_mac, 6);
			out[12] = 0x08;
			out[13] = 0x06;
			out[14] = 0x00;
			out[15] = 0x01;
			out[16] = 0x08;
			out[17] = 0x00;
			out[18] = 6;
			out[19] = 4;
			out[20] = 0;
			out[21] = (uint8_t)ARP_OP_REPLY;
			memcpy(&out[22], g_mac, 6);
			memcpy(&out[28], g_ip, 4);
			memcpy(&out[32], &frame[6], 6);
			memcpy(&out[38], &frame[28], 4);
			(void)eth_tx(out, sizeof(out));
			LOG_DBG(TAG, "ARP reply");
		}
		return;
	}
	if(etype != ETH_TYPE_IP)
	{
		return;
	}
	uint8_t ihl = (uint8_t)((frame[14] & 0x0FU) * 4U);
	if((ihl < 20U) || ((14U + ihl) > len))
	{
		return;
	}
	if((frame[14 + 16] != g_ip[0]) || (frame[14 + 17] != g_ip[1])
	   || (frame[14 + 18] != g_ip[2]) || (frame[14 + 19] != g_ip[3]))
	{
		return;
	}
	uint8_t proto = frame[14 + 9];
	if(proto == IP_PROTO_ICMP)
	{
		handle_icmp(frame, len, ihl);
	}
	else if(proto == IP_PROTO_TCP)
	{
		handle_tcp(frame, len, ihl);
	}
}

/* Announce our IP so hosts that miss unicast ARP replies (e.g. Wi‑Fi isolation) still learn us. */
static void eth_gratuitous_arp(void)
{
	uint8_t out[42];
	memset(out, 0xFF, 6);			/* broadcast dest */
	memcpy(&out[6], g_mac, 6);
	out[12] = 0x08;
	out[13] = 0x06;
	out[14] = 0x00;
	out[15] = 0x01;
	out[16] = 0x08;
	out[17] = 0x00;
	out[18] = 6;
	out[19] = 4;
	out[20] = 0;
	out[21] = (uint8_t)ARP_OP_REQUEST;	/* gratuitous: SPA == TPA */
	memcpy(&out[22], g_mac, 6);
	memcpy(&out[28], g_ip, 4);
	memset(&out[32], 0, 6);
	memcpy(&out[38], g_ip, 4);
	(void)eth_tx(out, sizeof(out));
}

void eth_poll(void)
{
	if(!g_ready)
	{
		return;
	}
	uint16_t bsr = 0;
	if(mdio_read(PHY_BSR, &bsr))
	{
		bool up = (bsr & PHY_BSR_LINK) != 0U;
		if(up != g_link)
		{
			g_link = up;
			LOG_INF(TAG, "link %s", up ? "up" : "down");
			if(up)
			{
				eth_gratuitous_arp();
			}
		}
	}
	for(uint32_t n = 0; n < ETH_RX_DESC_CNT; n++)
	{
		eth_dma_desc_t *d = &g_rx_desc[g_rx_idx];
		if((d->DESC3 & ETH_DMADESC_OWN) != 0U)
		{
			break;
		}
		uint32_t desc3 = d->DESC3;
		uint32_t plen = desc3 & ETH_DMARXNDESCWBF_PL_Msk;
		if(((desc3 & ETH_DMARXNDESCWBF_ES) == 0U)
		   && ((desc3 & ETH_DMARXNDESCWBF_FD) != 0U)
		   && ((desc3 & ETH_DMARXNDESCWBF_LD) != 0U)
		   && (plen >= 14U) && (plen <= ETH_RX_BUF_SIZE))
		{
			g_rx_n++;
			handle_frame(g_rx_buf[g_rx_idx], plen);
		}
		d->DESC0 = (uint32_t)&g_rx_buf[g_rx_idx][0];
		d->DESC1 = 0;
		d->DESC2 = 0;
		d->DESC3 = ETH_DMADESC_OWN | ETH_DMARXNDESCRF_BUF1V | ETH_DMARXNDESCRF_IOC;
		uint32_t next = g_rx_idx + 1U;
		if(next >= ETH_RX_DESC_CNT)
		{
			next = 0;
		}
		ETH->DMACRDTPR = (uint32_t)&g_rx_desc[next];
		g_rx_idx = next;
	}
}

bool eth_init(void)
{
	uid_mac(g_mac);
	rmii_gpio();

	SYSCFG_PERI_CLK_EN();
	(void)ETH->MACCR;
	uint32_t pmcr = SYSCFG->PMCR;
	pmcr &= ~(7UL << SYSCFG_PMCR_EPIS_SEL_Pos);
	pmcr |= SYSCFG_PMCR_EPIS_SEL_RMII;
	SYSCFG->PMCR = pmcr;
	(void)SYSCFG->PMCR;

	RCC->AHB1ENR |= RCC_AHB1ENR_ETH1MACEN | RCC_AHB1ENR_ETH1TXEN | RCC_AHB1ENR_ETH1RXEN;
	(void)RCC->AHB1ENR;

	ETH->DMAMR |= ETH_DMAMR_SWR;
	uint32_t t = 0;
	while((ETH->DMAMR & ETH_DMAMR_SWR) != 0U)
	{
		if(++t > 1000000U)
		{
			LOG_ERR(TAG, "DMA soft reset timeout");
			return false;
		}
	}

	mdio_set_clock();
	(void)mdio_write(PHY_BCR, PHY_BCR_RESET);
	busy_delay_ms(50);
	uint16_t id1 = 0;
	if(!mdio_read(PHY_ID1, &id1))
	{
		LOG_ERR(TAG, "PHY MDIO read failed");
		return false;
	}
	LOG_INF(TAG, "PHY ID1=0x%04x MAC=%02x:%02x:%02x:%02x:%02x:%02x",
		id1, g_mac[0], g_mac[1], g_mac[2], g_mac[3], g_mac[4], g_mac[5]);

	ETH->MACA0HR = ((uint32_t)g_mac[5] << 8) | g_mac[4];
	ETH->MACA0LR = ((uint32_t)g_mac[3] << 24) | ((uint32_t)g_mac[2] << 16)
		| ((uint32_t)g_mac[1] << 8) | g_mac[0];

	ETH->MACPFR = ETH_MACPFR_PR;
	/* Keep reset TQS/RQS; only set store-and-forward (writing the whole reg zeroes queue size). */
	ETH->MTLTQOMR |= ETH_MTLTQOMR_TSF;
	ETH->MTLRQOMR |= ETH_MTLRQOMR_RSF;

	desc_init();
	ETH->DMASBMR |= ETH_DMASBMR_AAL;
	ETH->DMACCR = 0;	/* contiguous descriptors (DSL = 0) */
	ETH->DMACTDRLR = ETH_TX_DESC_CNT - 1U;
	ETH->DMACRDRLR = ETH_RX_DESC_CNT - 1U;
	ETH->DMACTDLAR = (uint32_t)&g_tx_desc[0];
	ETH->DMACRDLAR = (uint32_t)&g_rx_desc[0];
	ETH->DMACTDTPR = (uint32_t)&g_tx_desc[0];
	ETH->DMACRDTPR = (uint32_t)&g_rx_desc[ETH_RX_DESC_CNT - 1U];
	ETH->DMACRCR = (ETH_RX_BUF_SIZE << ETH_DMACRCR_RBSZ_Pos);

	/* Speed/duplex defaults; TE/RE last (same order as Micropython / Oryx). */
	ETH->MACCR = ETH_MACCR_DM | ETH_MACCR_FES | ETH_MACCR_ACS | ETH_MACCR_CST;
	ETH->MACCR |= ETH_MACCR_TE | ETH_MACCR_RE;
	ETH->DMACTCR |= ETH_DMACTCR_ST;
	ETH->DMACRCR |= ETH_DMACRCR_SR;

	g_ready = true;
	g_link = false;
	g_tcp_state = TCP_IDLE;
	g_http_n = 0;
	g_isn = (uint32_t)g_mac[5] << 24;
	LOG_INF(TAG, "up at %u.%u.%u.%u/24 (ARP+ICMP+HTTP :%u)",
		g_ip[0], g_ip[1], g_ip[2], g_ip[3], (unsigned)ETH_HTTP_PORT);
	return true;
}

bool eth_link_is_up(void)
{
	return g_link;
}

void eth_get_ip(uint8_t ip[4])
{
	memcpy(ip, g_ip, 4);
}

void eth_get_mac(uint8_t mac[6])
{
	memcpy(mac, g_mac, 6);
}

uint32_t eth_rx_frames(void)
{
	return g_rx_n;
}

uint32_t eth_tx_frames(void)
{
	return g_tx_n;
}

uint32_t eth_http_hits(void)
{
	return g_http_n;
}
