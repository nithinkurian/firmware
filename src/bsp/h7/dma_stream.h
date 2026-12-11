#ifndef DMA_STREAM_H
#define DMA_STREAM_H

/*
 * One DMA1/DMA2 stream, for the board's drivers (not part of the HAL): set it up for a peripheral
 * request once, then start, watch and stop transfers. No state of its own; the driver that owns
 * the stream keeps track of what it is doing.
 *
 * How a transfer runs (RM0433 "DMA" and "DMAMUX" chapters):
 *   - The peripheral raises a request line when it can take (or has) a data item, e.g. USART3 TX
 *     while its TX FIFO has room (CR3.DMAT on). DMAMUX1 routes that line (a request number, here
 *     46 = usart3_tx_dma) to one stream: DMAMUX1 channel x feeds DMA1 stream x.
 *   - For each request the stream copies one item from memory (M0AR, incremented: MINC) to the
 *     peripheral register (PAR, fixed), and NDTR counts down. At 0 the stream sets TCIF (transfer
 *     complete), clears EN by itself and, with TCIE, interrupts.
 *   - Direct mode (FCR = 0, the default here): no DMA FIFO, every item goes straight through.
 *     Fine for a UART, which needs one byte at a time anyway.
 *   - EN = 0 while running stops the stream after the item in flight; NDTR then says how many
 *     were not transferred. Registers other than CR.EN may only be written while EN reads 0, and
 *     the stream's flags must be clear before EN is set again.
 *
 * What a stream can reach: DMA1/DMA2 sit in the D2 domain and reach AXI SRAM (0x2400_0000, where
 * .data/.bss are), SRAM1-3 and the peripherals, but NOT the DTCM (0x2000_0000, the custom RTOS
 * task stacks) or the ITCM: a transfer from there ends in TEIF (transfer error). dma_reachable()
 * checks a buffer. With the D-cache on (it is off on this board), the CPU's writes would have to
 * be cleaned from the cache before a transfer reads them (SCB_CleanDCache_by_Addr), or the buffer
 * put in a non-cacheable MPU region; nothing here does that.
 *
 * Docs: docs/design/dma.md; RM0433 "DMA registers" (SxCR, SxNDTR, SxPAR, SxM0AR, SxFCR, LISR/HISR,
 *       LIFCR/HIFCR), "DMAMUX1 mapping" (request numbers), "System architecture" (bus matrix: which
 *       master reaches which memory).
 */

#include "stm32h743xx.h"
#include <stdbool.h>
#include <stdint.h>

//SxCR bits (RM0433 "DMA stream x configuration register")
#define DMA_SXCR_EN			(1UL << 0)	//stream on; cleared by hardware at the end of a transfer
#define DMA_SXCR_TEIE		(1UL << 2)	//interrupt on a transfer error
#define DMA_SXCR_HTIE		(1UL << 3)	//interrupt when half the items are transferred
#define DMA_SXCR_TCIE		(1UL << 4)	//interrupt on transfer complete
#define DMA_SXCR_DIR_P2M	(0UL << 6)	//peripheral to memory
#define DMA_SXCR_DIR_M2P	(1UL << 6)	//memory to peripheral
#define DMA_SXCR_CIRC		(1UL << 8)	//circular: at NDTR 0, reload it and start again at M0AR
#define DMA_SXCR_MINC		(1UL << 10)	//memory address +1 item after each item
#define DMA_SXCR_PL_MEDIUM	(1UL << 16)	//priority among this DMA's streams
#define DMA_SXCR_TRBUFF		(1UL << 20)	//bufferable transfers: must be set for a UART stream

//A stream's flags, as dma_stream_flags() returns them (the same bits for every stream)
#define DMA_FLAG_FE			(1UL << 0)	//FIFO error (not used: direct mode)
#define DMA_FLAG_DME		(1UL << 2)	//direct mode error
#define DMA_FLAG_TE			(1UL << 3)	//transfer error: bus error, e.g. a memory the DMA can't reach
#define DMA_FLAG_HT			(1UL << 4)	//half the items transferred
#define DMA_FLAG_TC			(1UL << 5)	//all items transferred
#define DMA_FLAGS_ALL		(DMA_FLAG_FE | DMA_FLAG_DME | DMA_FLAG_TE | DMA_FLAG_HT | DMA_FLAG_TC)

typedef struct
{
	DMA_RegDef_t *dma;		//DMA1 or DMA2
	uint8_t stream;			//0..7
	uint8_t irq;			//IRQ_NO_* of this stream
} dma_stream_t;

/*
 * Clock on, stream stopped and its flags cleared, then DMAMUX routes request (RM0433 "DMAMUX1
 * mapping") to it, PAR = peripheral register, CR = cr (without EN), direct mode. The DMAMUX
 * channel is the stream's own: DMA1 stream x is channel x, DMA2 stream x channel 8 + x.
 */
void dma_stream_init(const dma_stream_t *s, uint8_t request, volatile void *peripheral, uint32_t cr);

//Transfers count items from memory (1..65535). The stream must be stopped (EN 0); its flags are cleared first.
void dma_stream_start(const dma_stream_t *s, const void *memory, uint32_t count);

//Stops the stream, waits until EN reads 0, clears its flags; returns the items not transferred
uint32_t dma_stream_stop(const dma_stream_t *s);

//DMA_FLAG_* of this stream, and clearing some of them
uint32_t dma_stream_flags(const dma_stream_t *s);
void dma_stream_clear(const dma_stream_t *s, uint32_t flags);

static inline bool dma_stream_running(const dma_stream_t *s)
{
	return (s->dma->S[s->stream].CR & DMA_SXCR_EN) != 0U;
}

//Items not transferred yet (NDTR). Circular mode: counts down to 0 and is reloaded, so the stream
//is at index (count - remaining) % count of its buffer.
static inline uint32_t dma_stream_remaining(const dma_stream_t *s)
{
	return s->dma->S[s->stream].NDTR;
}

//True if DMA1/DMA2 can read and write length bytes at address: not in the ITCM or DTCM
bool dma_reachable(const void *address, uint32_t length);

#endif // DMA_STREAM_H
