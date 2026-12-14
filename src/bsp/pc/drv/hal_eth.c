/*
 * PC stub for hal_eth.h: no Ethernet hardware. eth_init succeeds so main can create the eth
 * task; eth_poll is a no-op.
 */

#include "hal_eth.h"
#include <string.h>

bool eth_init(void)
{
	return true;
}

void eth_poll(void)
{
}

bool eth_link_is_up(void)
{
	return false;
}

void eth_get_ip(uint8_t ip[4])
{
	ip[0] = ETH_IP_A;
	ip[1] = ETH_IP_B;
	ip[2] = ETH_IP_C;
	ip[3] = ETH_IP_D;
}

void eth_get_mac(uint8_t mac[6])
{
	memset(mac, 0, 6);
}

uint32_t eth_rx_frames(void)
{
	return 0;
}

uint32_t eth_tx_frames(void)
{
	return 0;
}

uint32_t eth_http_hits(void)
{
	return 0;
}
