#ifndef HAL_ETH_H
#define HAL_ETH_H

/*
 * Nucleo-H743ZI Ethernet (RMII + LAN8742A): static IPv4 and a tiny ARP/ICMP stack so a host
 * on the bench LAN can ping the board. Not full lwIP (that can replace this later).
 *
 * Board: src/bsp/h7/drv/hal_eth.c (MAC/DMA + ARP/ICMP). PC: stub.
 * Docs: docs/roadmap.md plan #3; docs/guides/bench_station.md (RJ45).
 */

#include <stdbool.h>
#include <stdint.h>

#define ETH_IP_A	192U
#define ETH_IP_B	168U
#define ETH_IP_C	1U
#define ETH_IP_D	61U

/* Bring-up: clocks, GPIO, MAC/DMA, PHY. Call once from main before the scheduler. */
bool eth_init(void);

/* Poll RX and answer ARP/ICMP. Call from a task (or after init in a loop). */
void eth_poll(void);

bool eth_link_is_up(void);
void eth_get_ip(uint8_t ip[4]);
void eth_get_mac(uint8_t mac[6]);
uint32_t eth_rx_frames(void);
uint32_t eth_tx_frames(void);

#endif /* HAL_ETH_H */
