/*
 * DMA1/DMA2 stream helpers, see dma_stream.h.
 * Docs: docs/design/dma.md; RM0433 "DMA registers", "DMAMUX registers", RCC AHB1ENR (DMA1EN, DMA2EN).
 */

#include "dma_stream.h"
#include <stddef.h>

#define RCC_AHB1ENR_DMA1EN	(1UL << 0)
#define RCC_AHB1ENR_DMA2EN	(1UL << 1)
#define ITCM_END			0x00010000U
#define DTCM_END			(DTCMRAM_BASEADDR + 0x20000U)

/*
 * Streams 0-3 have their flags in LISR/LIFCR, 4-7 in HISR/HIFCR, at the same four positions in
 * each: 0, 6, 16 and 22 (RM0433 "DMA low interrupt status register").
 */
static const uint8_t flag_shift[4] = { 0, 6, 16, 22 };

static __vol uint32_t *status_register(const dma_stream_t *s)
{
	return (s->stream < 4U) ? &s->dma->LISR : &s->dma->HISR;
}

static __vol uint32_t *clear_register(const dma_stream_t *s)
{
	return (s->stream < 4U) ? &s->dma->LIFCR : &s->dma->HIFCR;
}

uint32_t dma_stream_flags(const dma_stream_t *s)
{
	return (*status_register(s) >> flag_shift[s->stream % 4U]) & DMA_FLAGS_ALL;
}

void dma_stream_clear(const dma_stream_t *s, uint32_t flags)
{
	*clear_register(s) = (flags & DMA_FLAGS_ALL) << flag_shift[s->stream % 4U];
}

uint32_t dma_stream_stop(const dma_stream_t *s)
{
	DMA_Stream_RegDef_t *regs = &s->dma->S[s->stream];
	regs->CR &= ~DMA_SXCR_EN;
	while((regs->CR & DMA_SXCR_EN) != 0U)	//the item in flight finishes first
	{
	}
	dma_stream_clear(s, DMA_FLAGS_ALL);
	return regs->NDTR;
}

void dma_stream_init(const dma_stream_t *s, uint8_t request, volatile void *peripheral, uint32_t cr)
{
	RCC->AHB1ENR |= (s->dma == DMA1) ? RCC_AHB1ENR_DMA1EN : RCC_AHB1ENR_DMA2EN;
	(void)RCC->AHB1ENR;	//read back: the clock is on before the first DMA register write
	(void)dma_stream_stop(s);
	DMAMUX1->CCR[((s->dma == DMA1) ? 0U : 8U) + s->stream] = request;
	DMA_Stream_RegDef_t *regs = &s->dma->S[s->stream];
	regs->PAR = (uint32_t)peripheral;
	regs->FCR = 0;	//direct mode
	regs->CR = cr & ~DMA_SXCR_EN;
}

void dma_stream_start(const dma_stream_t *s, const void *memory, uint32_t count)
{
	DMA_Stream_RegDef_t *regs = &s->dma->S[s->stream];
	dma_stream_clear(s, DMA_FLAGS_ALL);
	regs->M0AR = (uint32_t)memory;
	regs->NDTR = count;
	//The buffer's bytes are written by the CPU before this: they must be in memory, not still in
	//the core's write buffer, when the stream reads them
	__asm volatile ("dsb" ::: "memory");
	regs->CR |= DMA_SXCR_EN;
}

bool dma_reachable(const void *address, uint32_t length)
{
	uint32_t start = (uint32_t)address;
	uint32_t end = start + length;	//one past the last byte
	bool in_itcm = start < ITCM_END;
	bool in_dtcm = (end > DTCMRAM_BASEADDR) && (start < DTCM_END);
	return (address != NULL) && !in_itcm && !in_dtcm;
}
