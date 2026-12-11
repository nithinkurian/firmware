/*
 * drv/hal_usart.h for the board: USART1/2/3/6 and UART4/5/7/8, one driver instance each,
 * interrupt driven, or with DMA (config tx_dma, rx_dma; USART3 only):
 *
 *   usart_write_op() --copy whole buffer--> tx ring --USARTn_IRQHandler--> 16-byte TX FIFO (TDR) --> pin
 *   usart_write_op() --copy whole buffer--> tx ring --DMA1 stream 0-------> 16-byte TX FIFO (TDR) --> pin
 *   pin --> 16-byte RX FIFO (RDR) --USARTn_IRQHandler (FIFO half full, or the line quiet)--> rx ring --> usart_read_op()
 *   pin --> 16-byte RX FIFO (RDR) --DMA1 stream 1, circular, every byte---------------------> rx ring --> usart_read_op()
 *
 * With rx_dma the stream copies each byte into the ring as it arrives and never stops (circular
 * mode). rx_head is not stored by anyone: it is read from the stream's NDTR (rx_dma_update). The
 * half ring, full ring and receiver timeout interrupts call on_receive.
 *
 * With tx_dma the CPU doesn't move the bytes: the USART asks the DMA for one (CR3.DMAT) whenever
 * its TX FIFO has room, and the stream copies the next byte of the ring into TDR. A transfer
 * covers the bytes from tail up to head, or up to the end of the ring when head has wrapped;
 * its transfer complete interrupt moves tail on and starts the next piece. So one interrupt per
 * piece (a log line, or several queued together) instead of one per 8 bytes.
 *
 * The hardware FIFOs are on (CR1.FIFOEN). The TX FIFO interrupts when it is down to half (8 bytes)
 * and the handler fills it up again, so one interrupt sends about 8 bytes instead of one, and the
 * line keeps going while the handler is late. The RX FIFO holds 16 bytes before an overrun, so the
 * receive side can be late by 16 byte times instead of one (80 us instead of 5 us at 2 Mbit/s).
 * The RX interrupt comes when the RX FIFO is half full, or when the line has been quiet for
 * RX_TIMEOUT_BITS after a byte (the receiver timeout), so a short message doesn't wait in the FIFO.
 *
 * Every instance has its own usart_t (registers, RCC bits, IRQ, default pins and buffer, ring,
 * state, error counters), reached through drv->ctx, so the operations below serve all of them.
 * driver.c calls them only in the right state (write only while RUNNING), so they don't check
 * it again.
 *
 * A whole buffer (one log line) is copied in a few microseconds with interrupts off, so lines from
 * different tasks never mix, and tasks don't spend ~87 us per byte waiting for the UART.
 * When interrupts can't run (handler mode, PRIMASK or BASEPRI set: fault handlers, PendSV, critical
 * sections) the ring is drained and the buffer sent by polling instead, so faults still print.
 * The frame is fixed at 8 data bits, no parity, 1 stop bit, no flow control (what the ST-LINK
 * virtual COM port and scripts/uart.py expect).
 *
 * Received bytes go into the instance's rx ring; with no room, or no rx ring, they are dropped
 * and counted (rx_dropped). Line errors are counted (hal_usart_errors_t) and the byte kept.
 *
 * Docs: docs/design/drivers.md; docs/design/dma.md (tx_dma); src/README.md "4. How a log line gets out"; docs/guides/flashing_and_debugging.md
 *       "Where output goes"; RM0433 USART chapter (CR1, CR2, CR3, BRR, RTOR, ISR, ICR, RDR, TDR, "USART baud
 *       rate generation" for OVER8, "USART FIFOs and thresholds"), RCC chapter (APB1LENR/APB2ENR, APB1LRSTR/APB2RSTR), NVIC
 *       vector table (IRQ numbers); datasheet "Alternate functions" table; UM1974 "USART
 *       communication" (USART3 on PD8/PD9 to the ST-LINK); PM0253 (PRIMASK, BASEPRI, IPSR, DWT).
 */

#include "drv/hal_usart.h"
#include "stm32h743xx.h"
#include "gpio_pins.h"
#include "dma_stream.h"
#include <stdbool.h>
#include <stddef.h>

extern uint32_t SystemCoreClock;

//Kernel clock of the baud rate divider. hal_clock.c selects HSI (64 MHz) for every USART/UART
//in every CLOCK= setting, so this stays valid when the bus clocks change.
#define USART_KER_CLK		HSI_CLK

#define USART_CR1_UE		(1UL << 0)
#define USART_CR1_RE		(1UL << 2)
#define USART_CR1_TE		(1UL << 3)
#define USART_CR1_RXFNEIE	(1UL << 5)	//interrupt while the RX FIFO isn't empty (or ORE is set)
#define USART_CR1_PEIE		(1UL << 8)	//interrupt on a parity error
#define USART_CR1_OVER8		(1UL << 15)	//oversampling by 8 instead of 16
#define USART_CR1_RTOIE		(1UL << 26)	//interrupt on the receiver timeout
#define USART_CR1_FIFOEN	(1UL << 29)	//the 16-byte TX and RX FIFOs
#define USART_CR2_RTOEN		(1UL << 23)	//receiver timeout on (RTOR.RTO bit times after a byte)
#define USART_CR3_EIE		(1UL << 0)	//interrupt on framing, overrun and noise errors
#define USART_CR3_DMAR		(1UL << 6)	//DMA request while the RX FIFO holds a byte
#define USART_CR3_DMAT		(1UL << 7)	//DMA request while the TX FIFO has room
#define USART_CR3_TXFTIE	(1UL << 23)	//interrupt while the TX FIFO is at or below TXFTCFG
#define USART_CR3_RXFTCFG_HALF	(2UL << 25)	//RX FIFO threshold: 8 of 16 bytes
#define USART_CR3_RXFTIE	(1UL << 28)	//interrupt while the RX FIFO is at or above RXFTCFG
#define USART_CR3_TXFTCFG_HALF	(2UL << 29)	//TX FIFO threshold: 8 of 16 bytes
#define USART_ISR_PE		(1UL << 0)
#define USART_ISR_FE		(1UL << 1)
#define USART_ISR_NE		(1UL << 2)
#define USART_ISR_ORE		(1UL << 3)
#define USART_ISR_RXFNE		(1UL << 5)	//the RX FIFO holds a byte; PE/FE/NE belong to that byte
#define USART_ISR_TC		(1UL << 6)	//transmission complete: TX FIFO empty and the last stop bit out
#define USART_ISR_TXFNF		(1UL << 7)	//the TX FIFO has room for a byte
#define USART_ISR_RTOF		(1UL << 11)	//receiver timeout: the line quiet for RTOR.RTO bits
#define USART_ISR_TXFT		(1UL << 27)	//the TX FIFO is at or below its threshold
#define USART_ISR_ERRORS	(USART_ISR_PE | USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE)
//ICR clear bits PECF, FECF, NECF, ORECF, RTOCF are at the same positions as the ISR flags

#define CONSOLE_RING_SIZE	1024U		//power of two; the console carries every log line
#define CONSOLE_RX_RING_SIZE	256U	//power of two; typed lines, read by a task every few ms
#define RX_TIMEOUT_BITS		20U			//receiver timeout: two characters' time of quiet line

//The DMA streams an instance can use, and the DMAMUX1 request numbers of its TX and RX
typedef struct
{
    dma_stream_t tx;
    uint8_t tx_request;
    dma_stream_t rx;
    uint8_t rx_request;
} usart_dma_t;

typedef struct
{
    USART_RegDef_t *const regs;
    __vol uint32_t *const rcc_enr;		//RCC_APB1LENR or RCC_APB2ENR
    __vol uint32_t *const rcc_rstr;		//RCC_APB1LRSTR or RCC_APB2RSTR: same bit number
    const uint8_t rcc_bit;
    const uint8_t irq;					//IRQ_NO_*
    const hal_usart_pins_t *const default_pins;	//NULL: driver_init needs config->pins
    uint8_t *const default_ring;		//NULL: driver_init needs config->tx_buffer
    const uint32_t default_ring_size;
    uint8_t *const default_rx_ring;		//NULL: no receive unless config->rx_buffer
    const uint32_t default_rx_ring_size;
    const usart_dma_t *const dma;		//NULL: config->tx_dma and rx_dma not possible
    //set by init
    bool tx_dma;						//transmit by DMA instead of the TX FIFO interrupt
    bool rx_dma;						//receive by DMA (circular) instead of the RX FIFO interrupt
    volatile uint32_t dma_count;		//bytes in the running TX DMA transfer, from tail; 0: stream idle
    uint8_t *ring;
    uint32_t ring_size;					//power of two
    uint32_t baud_rate;
    uint32_t write_timeout_ms;			//0: no limit
    volatile uint32_t head;				//next free slot, written by usart_write_op
    volatile uint32_t tail;				//next byte to send, written by the IRQ or the polled path
    uint8_t *rx_ring;					//NULL: no receive, bytes dropped
    uint32_t rx_ring_size;				//power of two
    uint32_t read_timeout_ms;			//0: read never waits
    void (*on_receive)(void *arg);		//NULL: no callback
    void *on_receive_arg;
    volatile uint32_t rx_head;			//next free slot, written by rx_drain (rx_dma: from the stream's NDTR)
    volatile uint32_t rx_tail;			//next byte to read, written by usart_read_op
    hal_usart_errors_t errors;			//written by the IRQ
} usart_t;

static usart_t *usart_of(const driver_t *drv)
{
    return drv->ctx;
}

//The instance's DMA streams; only for an instance with u->dma
static const dma_stream_t *tx_stream(const usart_t *u)
{
    return &u->dma->tx;
}

static const dma_stream_t *rx_stream(const usart_t *u)
{
    return &u->dma->rx;
}

static bool tx_fifo_has_room(const usart_t *u)
{
    return (u->regs->ISR & USART_ISR_TXFNF) != 0U;
}

//The "TX FIFO down to half" interrupt: on while there is something to send
static void tx_irq(usart_t *u, bool enable)
{
    if(enable)
    {
        u->regs->CR3 |= USART_CR3_TXFTIE;
    }
    else
    {
        u->regs->CR3 &= ~USART_CR3_TXFTIE;
    }
}

/*
 * DMA transmit, called with interrupts off (or from the DMA interrupt): if the stream is idle and
 * the ring has bytes, one transfer from tail to head, or to the end of the ring if head has
 * wrapped (a transfer reads consecutive addresses; the bytes from index 0 on are the next one).
 * tail only moves when the transfer is over, so usart_write_op doesn't overwrite the bytes the
 * stream is still reading: they count as used in ring_used().
 */
static void tx_dma_kick(usart_t *u)
{
    if((u->dma_count != 0U) || (u->tail == u->head))
    {
        return;
    }
    uint32_t count = (u->head > u->tail) ? (u->head - u->tail) : (u->ring_size - u->tail);
    u->dma_count = count;
    dma_stream_start(tx_stream(u), &u->ring[u->tail], count);
}

//The transfer is over (or stopped): tail moves past the bytes the stream sent
static void tx_dma_done(usart_t *u, uint32_t not_sent)
{
    u->tail = (u->tail + u->dma_count - not_sent) & (u->ring_size - 1U);
    u->dma_count = 0;
}

//New bytes in the ring: start sending them, by DMA or by the TX FIFO interrupt
static void tx_start(usart_t *u)
{
    if(u->tx_dma)
    {
        tx_dma_kick(u);
    }
    else
    {
        tx_irq(u, true);
    }
}

//Bytes queued and not yet sent. head and tail only ever wrap within the ring, so the masked
//difference is right even when head has wrapped and tail hasn't. One slot always stays empty,
//so a full ring (ring_size - 1 bytes) can be told from an empty one.
static uint32_t ring_used(const usart_t *u)
{
    return (u->head - u->tail) & (u->ring_size - 1U);
}

static uint32_t rx_ring_used(const usart_t *u)
{
    return (u->rx_head - u->rx_tail) & (u->rx_ring_size - 1U);
}

//A wait limit in DWT cycles, and how much of it has passed: write and read waits work the same
//with or without a scheduler. The 64-bit sum doesn't wrap like CYCCNT does.
typedef struct
{
    uint64_t limit;
    uint64_t waited;
    uint32_t last;
} wait_t;

static wait_t wait_start(uint32_t timeout_ms)
{
    return (wait_t){ .limit = (uint64_t)timeout_ms * (SystemCoreClock / 1000U), .waited = 0, .last = DWT->CYCCNT };
}

static bool wait_over(wait_t *w)
{
    uint32_t now = DWT->CYCCNT;
    w->waited += now - w->last;
    w->last = now;
    return w->waited >= w->limit;
}

//True in thread mode with interrupts unmasked, i.e. when the USART's handler can drain the ring
static bool tx_interrupt_usable(void)
{
    uint32_t ipsr, primask, basepri;
    __asm volatile ("MRS %0, IPSR" : "=r"(ipsr));
    __asm volatile ("MRS %0, PRIMASK" : "=r"(primask));
    __asm volatile ("MRS %0, BASEPRI" : "=r"(basepri));
    return (ipsr == 0U) && (primask == 0U) && (basepri == 0U);
}

//Waits until the TX FIFO has room, then writes one byte (no interrupt needed)
static void send_byte_polled(usart_t *u, uint8_t byte)
{
    while(!tx_fifo_has_room(u))
    {
    }
    u->regs->TDR = byte;
}

/*
 * USARTDIV = kernel clock / baud (by 16) or 2 * kernel clock / baud (by 8), rounded to the
 * nearest, so the baud rate error is at most half a step. It must be 16..65535 either way.
 * Returns 0 when the baud rate is out of range.
 */
static uint32_t usart_div(uint32_t baud, bool over8)
{
    uint32_t clock = over8 ? (2U * USART_KER_CLK) : USART_KER_CLK;
    uint32_t div = (clock + (baud / 2U)) / baud;
    return ((div >= 16U) && (div <= 0xFFFFU)) ? div : 0U;
}

/*
 * Clock on, then the frame with UE clear (most CR bits are only writable while UE is 0).
 * CR1/CR2/CR3 = 0 means 8 data bits, no parity, 1 stop bit, no flow control; on top of that
 * the FIFOs (FIFOEN, writable only while UE is 0), the FIFO thresholds, the receiver timeout, the
 * transmitter, the receive (RX FIFO threshold, timeout) and error interrupts, OVER8 and BRR. The
 * receiver (RE) is turned on by usart_init_op once the RX pin is connected. With OVER8, BRR
 * holds USARTDIV with its low 4 bits shifted right by one and bit 3 clear.
 */
static void usart_configure(usart_t *u, uint32_t div, bool over8)
{
    SET_BIT(*u->rcc_enr, u->rcc_bit);
    u->regs->CR1 = 0;
    u->regs->CR2 = USART_CR2_RTOEN;
    //rx_dma: the stream takes the bytes from RDR (DMAR), so no RX FIFO interrupt; the receiver
    //timeout and the error interrupts stay
    u->regs->CR3 = USART_CR3_EIE | USART_CR3_TXFTCFG_HALF | USART_CR3_RXFTCFG_HALF |
                   (u->rx_dma ? USART_CR3_DMAR : USART_CR3_RXFTIE) |
                   (u->tx_dma ? USART_CR3_DMAT : 0U);
    u->regs->RTOR = RX_TIMEOUT_BITS;
    u->regs->BRR = over8 ? ((div & 0xFFF0U) | ((div & 0xFU) >> 1)) : div;
    u->regs->CR1 = USART_CR1_FIFOEN | USART_CR1_TE | USART_CR1_RTOIE | USART_CR1_PEIE |
                   (over8 ? USART_CR1_OVER8 : 0U);
    u->regs->CR1 |= USART_CR1_UE;
}

static bool ring_size_valid(uint32_t size)
{
    return (size >= HAL_USART_MIN_BUFFER) && ((size & (size - 1U)) == 0U);
}

static bool pin_valid(const hal_usart_pin_t *pin)
{
    return (pin->port <= PORT_K) && (pin->pin <= 15U) && (pin->af <= 15U);
}

static void pin_init(const hal_usart_pin_t *pin)
{
    GPIO_Handle_t gpio_handle = {
        .pGPIOx = GPIO_PORT(pin->port),
        .gpio_pin_config = {
            .gpio_pin_number = pin->pin,
            .gpio_pin_mode = GPIO_MODE_ALTFN,
            .gpio_pin_speed = GPIO_OP_SPEED_HIGH,
            //pull-up keeps the lines at the UART idle level whenever nothing drives them
            .gpio_pin_pupd_control = GPIO_PIN_PU,
            .gpio_pin_op_type = GPIO_OP_TYPE_PP,
            .gpio_pin_alt_fun_mode = pin->af,
        },
    };
    gpio_pin_init(&gpio_handle);
}

//The USART is enabled before the pins are switched to it, so TX is already idle (high) when it
//reaches the pin. Muxing first lets the line drop low for a moment, and the PC side reads that
//as a start bit: a garbage byte before the first message.
//The receiver the other way round: RE only once RX is on the pin. Before that the USART's RX
//input is low, which it takes as a start bit: a 0x00 byte with a framing error in front of the
//first line typed (the shell showed it as "?help").
static driver_status_t usart_init_op(driver_t *drv, const void *config)
{
    static const hal_usart_config_t defaults = {0};
    usart_t *u = usart_of(drv);
    const hal_usart_config_t *cfg = (config != NULL) ? config : &defaults;

    uint32_t baud = (cfg->baud_rate != 0U) ? cfg->baud_rate : HAL_USART_DEFAULT_BAUD;
    uint32_t div = usart_div(baud, cfg->oversampling_8);
    const hal_usart_pins_t *pins = (cfg->pins != NULL) ? cfg->pins : u->default_pins;
    uint8_t *ring = (cfg->tx_buffer != NULL) ? cfg->tx_buffer : u->default_ring;
    uint32_t ring_size = (cfg->tx_buffer != NULL) ? cfg->tx_buffer_size : u->default_ring_size;
    uint8_t *rx_ring = (cfg->rx_buffer != NULL) ? cfg->rx_buffer : u->default_rx_ring;
    uint32_t rx_ring_size = (cfg->rx_buffer != NULL) ? cfg->rx_buffer_size : u->default_rx_ring_size;
    uint8_t priority = (cfg->irq_priority != 0U) ? cfg->irq_priority : HAL_USART_DEFAULT_PRIORITY;
    if((div == 0U) || (pins == NULL) || !pin_valid(&pins->tx) || !pin_valid(&pins->rx))
    {
        return DRIVER_ERR_PARAM;
    }
    if((ring == NULL) || !ring_size_valid(ring_size) || ((rx_ring != NULL) && !ring_size_valid(rx_ring_size)) ||
       (priority > 15U))
    {
        return DRIVER_ERR_PARAM;
    }
    //The stream reads the ring itself, so the ring must be where DMA1 can reach (not the DTCM)
    if(cfg->tx_dma && ((u->dma == NULL) || !dma_reachable(ring, ring_size)))
    {
        return DRIVER_ERR_PARAM;
    }
    //The same for the receive ring, which also has to exist: the stream writes into it all the
    //time. NDTR is 16 bits, so at most 32 KB (a power of two).
    if(cfg->rx_dma && ((u->dma == NULL) || (rx_ring == NULL) || !dma_reachable(rx_ring, rx_ring_size) ||
                       (rx_ring_size > 32768U)))
    {
        return DRIVER_ERR_PARAM;
    }

    u->ring = ring;
    u->ring_size = ring_size;
    u->head = 0;
    u->tail = 0;
    u->rx_ring = rx_ring;
    u->rx_ring_size = rx_ring_size;
    u->rx_head = 0;
    u->rx_tail = 0;
    u->read_timeout_ms = cfg->read_timeout_ms;
    u->on_receive = cfg->on_receive;
    u->on_receive_arg = cfg->on_receive_arg;
    u->baud_rate = baud;
    u->write_timeout_ms = cfg->write_timeout_ms;
    u->errors = (hal_usart_errors_t){0};
    u->tx_dma = cfg->tx_dma;
    u->rx_dma = cfg->rx_dma;
    u->dma_count = 0;
    cycle_counter_start();	//for write_timeout_ms
    if(u->rx_dma)
    {
        //RDR (fixed) to the receive ring (address +1), circular: at the end of the ring NDTR
        //reloads and the stream starts again at index 0, so it never stops. Interrupts at half
        //and at the end of the ring, so the driver looks at least twice per lap. Started by
        //usart_start_op; until then bytes wait in the RX FIFO.
        dma_stream_init(rx_stream(u), u->dma->rx_request, &u->regs->RDR,
                        DMA_SXCR_DIR_P2M | DMA_SXCR_MINC | DMA_SXCR_CIRC | DMA_SXCR_HTIE | DMA_SXCR_TCIE |
                        DMA_SXCR_TEIE | DMA_SXCR_PL_MEDIUM | DMA_SXCR_TRBUFF);
        nvic_set_priority(rx_stream(u)->irq, priority);
    }
    if(u->tx_dma)
    {
        //Memory (the ring, one byte per item, address +1) to TDR (fixed), an interrupt at the
        //end of each transfer and on a bus error. Ready before the USART raises its first request.
        dma_stream_init(tx_stream(u), u->dma->tx_request, &u->regs->TDR,
                        DMA_SXCR_DIR_M2P | DMA_SXCR_MINC | DMA_SXCR_TCIE | DMA_SXCR_TEIE |
                        DMA_SXCR_PL_MEDIUM | DMA_SXCR_TRBUFF);
        //The same priority as the USART interrupt: neither interrupts the other, so they
        //never race on tail
        nvic_set_priority(tx_stream(u)->irq, priority);
    }
    usart_configure(u, div, cfg->oversampling_8);
    pin_init(&pins->tx);
    pin_init(&pins->rx);
    u->regs->CR1 |= USART_CR1_RE;	//RE and TE may change while UE is set
    nvic_set_priority(u->irq, priority);
    return DRIVER_OK;
}

static driver_status_t usart_start_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    if(u->tx_dma)
    {
        nvic_enable_irq(tx_stream(u)->irq);
    }
    //Only the first start: stop leaves the stream running, so bytes keep landing in the ring
    if(u->rx_dma && !dma_stream_running(rx_stream(u)))
    {
        u->rx_head = 0;	//the stream starts writing at index 0
        u->rx_tail = 0;
        dma_stream_start(rx_stream(u), u->rx_ring, u->rx_ring_size);
    }
    if(u->rx_dma)
    {
        nvic_enable_irq(rx_stream(u)->irq);
    }
    nvic_enable_irq(u->irq);
    return DRIVER_OK;
}

/*
 * Empties the RX FIFO into the rx ring, one byte at a time: PE/FE/NE in ISR describe the byte at
 * the front of the FIFO, so they are counted and cleared through ICR (left set, ORE would keep
 * the interrupt firing) before RDR takes that byte off. RTOF is cleared first, so a timeout that
 * brought us here doesn't fire again. Called by the IRQ and, with interrupts off, by read.
 * Returns the ISR value after the FIFO is empty.
 */
//Counts the line error flags in isr and clears them through ICR
static void count_errors(usart_t *u, uint32_t isr)
{
    uint32_t errors = isr & USART_ISR_ERRORS;
    if(errors != 0U)
    {
        u->errors.parity  += (errors & USART_ISR_PE) ? 1U : 0U;
        u->errors.framing += (errors & USART_ISR_FE) ? 1U : 0U;
        u->errors.noise   += (errors & USART_ISR_NE) ? 1U : 0U;
        u->errors.overrun += (errors & USART_ISR_ORE) ? 1U : 0U;
        u->regs->ICR = errors;
    }
}

static uint32_t rx_drain(usart_t *u)
{
    uint32_t isr = u->regs->ISR;
    if((isr & USART_ISR_RTOF) != 0U)
    {
        u->regs->ICR = USART_ISR_RTOF;
    }
    while((isr & (USART_ISR_RXFNE | USART_ISR_ERRORS)) != 0U)
    {
        count_errors(u, isr);
        if((isr & USART_ISR_RXFNE) != 0U)
        {
            uint8_t byte = (uint8_t)u->regs->RDR;
            uint32_t next = (u->rx_head + 1U) & (u->rx_ring_size - 1U);
            if((u->rx_ring != NULL) && (next != u->rx_tail))
            {
                u->rx_ring[u->rx_head] = byte;
                u->rx_head = next;
            }
            else
            {
                u->errors.rx_dropped++;
            }
        }
        isr = u->regs->ISR;
    }
    return isr;
}

/*
 * rx_dma: the stream writes the ring by itself, so rx_head is wherever it has got to: NDTR counts
 * down from rx_ring_size and reloads at 0, so it is at index rx_ring_size - NDTR (0 when NDTR
 * has just reloaded). Called with interrupts off or from the interrupts.
 *
 * The stream doesn't know about rx_tail: when nobody reads, it writes over the oldest unread
 * bytes. That shows here as more than rx_ring_size - 1 bytes unread; the overwritten ones are
 * counted as rx_dropped and rx_tail moves to the oldest byte still there. (The interrupt path
 * drops the newest bytes instead; here the newest are kept.) The half and full ring interrupts
 * make sure this runs at least every half ring, so a lap isn't missed; a whole lap between two
 * calls (interrupts off for 128 byte times at the console's 256 bytes) can't be seen.
 */
static void rx_dma_update(usart_t *u)
{
    uint32_t mask = u->rx_ring_size - 1U;
    uint32_t head = (u->rx_ring_size - dma_stream_remaining(rx_stream(u))) & mask;
    uint32_t arrived = (head - u->rx_head) & mask;
    uint32_t unread = rx_ring_used(u) + arrived;
    if(unread > mask)
    {
        u->errors.rx_dropped += unread - mask;
        u->rx_tail = (head + 1U) & mask;
    }
    u->rx_head = head;
}

/*
 * rx_dma, in the USART interrupt: the receiver timeout (the line went quiet: a short message is
 * complete, but may not have reached a half/full ring interrupt) and line errors. The bytes
 * themselves are already in the ring; the error flags are counted and cleared, and RDR is not
 * touched (that would take a byte from the stream).
 */
static uint32_t rx_dma_events(usart_t *u)
{
    uint32_t isr = u->regs->ISR;
    if((isr & USART_ISR_RTOF) != 0U)
    {
        u->regs->ICR = USART_ISR_RTOF;
    }
    count_errors(u, isr);
    rx_dma_update(u);
    return isr;
}

//Brings rx_head up to date: from the RX FIFO, or from the DMA stream
static void rx_update(usart_t *u)
{
    if(u->rx_dma)
    {
        rx_dma_update(u);
    }
    else
    {
        (void)rx_drain(u);
    }
}

/*
 * Receive side: rx_drain (or with rx_dma the receiver timeout and errors), then on_receive if
 * new bytes arrived (bytes taken by usart_read_op's own drain, or dropped, don't call it).
 * Transmit side: the TX FIFO is filled from the ring until it is full or
 * the ring is empty; TXFTIE goes off when the ring is empty, otherwise TXFT (set while the FIFO
 * is at or below half) would retrigger forever.
 */
static void usart_irq(usart_t *u)
{
    uint32_t rx_head = u->rx_head;
    uint32_t isr = u->rx_dma ? rx_dma_events(u) : rx_drain(u);
    if((u->rx_head != rx_head) && (u->on_receive != NULL))
    {
        u->on_receive(u->on_receive_arg);
    }
    if(((u->regs->CR3 & USART_CR3_TXFTIE) != 0U) && ((isr & USART_ISR_TXFT) != 0U))
    {
        while((u->tail != u->head) && tx_fifo_has_room(u))
        {
            u->regs->TDR = u->ring[u->tail];
            u->tail = (u->tail + 1U) & (u->ring_size - 1U);
        }
        if(u->tail == u->head)
        {
            tx_irq(u, false);
        }
    }
}

/*
 * The TX stream's interrupt: transfer complete (TC), or a transfer error (TE, a bus error: the
 * stream has stopped by itself). Either way tail moves past what was sent and the next piece
 * starts. After an error the instance goes back to the TX FIFO interrupt for good rather than
 * fail again on every line. No flag set: transmit_polled() stopped the stream and already
 * cleared them, but the interrupt was pending by then.
 */
static void usart_tx_dma_irq(usart_t *u)
{
    uint32_t flags = dma_stream_flags(tx_stream(u));
    if((flags & (DMA_FLAG_TC | DMA_FLAG_TE)) == 0U)
    {
        return;
    }
    dma_stream_clear(tx_stream(u), flags);
    tx_dma_done(u, dma_stream_remaining(tx_stream(u)));
    if((flags & DMA_FLAG_TE) != 0U)
    {
        u->tx_dma = false;
        u->regs->CR3 &= ~USART_CR3_DMAT;
    }
    if(u->tail != u->head)
    {
        tx_start(u);
    }
}

/*
 * The RX stream's interrupt: half the ring or all of it written (HT, TC; the stream carries on
 * by itself in circular mode), or a transfer error (TE: the stream has stopped). New bytes:
 * on_receive. After an error the instance goes back to the RX FIFO interrupt.
 */
static void usart_rx_dma_irq(usart_t *u)
{
    uint32_t flags = dma_stream_flags(rx_stream(u));
    dma_stream_clear(rx_stream(u), flags);
    uint32_t rx_head = u->rx_head;
    rx_dma_update(u);
    if((flags & DMA_FLAG_TE) != 0U)
    {
        u->rx_dma = false;
        u->regs->CR3 = (u->regs->CR3 & ~USART_CR3_DMAR) | USART_CR3_RXFTIE;
    }
    if((u->rx_head != rx_head) && (u->on_receive != NULL))
    {
        u->on_receive(u->on_receive_arg);
    }
}

//Sends whatever is queued in the ring, then buffer, all by polling and with interrupts off.
//For callers that can't rely on the TX interrupt: handlers, critical sections, flush and stop.
//A running DMA transfer is stopped first: the stream finishes the byte in flight, NDTR says
//how many it didn't get to, and polling carries on from there, so the order stays.
//Returns once the last byte is in the TX FIFO, up to 16 bytes before it is on the line.
static void transmit_polled(usart_t *u, const uint8_t *buffer, uint32_t length)
{
    uint32_t primask = irq_save();	//keeps a lower priority USART handler from racing on tail
    tx_irq(u, false);
    if(u->dma_count != 0U)
    {
        tx_dma_done(u, dma_stream_stop(tx_stream(u)));
    }
    while(u->tail != u->head)	//queued lines first, to keep the order
    {
        send_byte_polled(u, u->ring[u->tail]);
        u->tail = (u->tail + 1U) & (u->ring_size - 1U);
    }
    while(length--)
    {
        send_byte_polled(u, *buffer++);
    }
    irq_restore(primask);
}

//Everything queued, the TX FIFO included, out on the line: before a halt, a reset or deinit
static void transmit_all(usart_t *u)
{
    transmit_polled(u, NULL, 0);
    while((u->regs->ISR & USART_ISR_TC) == 0U)
    {
    }
}

/*
 * Bytes are sent unchanged. A buffer that fits in the ring is queued in one piece, so lines from
 * different tasks never mix. While the ring has no room the call waits, at most write_timeout_ms
 * in total (wait_t); then *done says how much was queued.
 */
static driver_status_t usart_write_op(driver_t *drv, const void *data, uint32_t length, uint32_t *done)
{
    usart_t *u = usart_of(drv);
    const uint8_t *buffer = data;
    if(!tx_interrupt_usable())
    {
        transmit_polled(u, buffer, length);
        *done = length;
        return DRIVER_OK;
    }

    wait_t wait = wait_start(u->write_timeout_ms);
    uint32_t capacity = u->ring_size - 1U;
    uint32_t queued = 0;
    while(queued < length)
    {
        //A longer buffer goes in ring-sized chunks
        uint32_t chunk = ((length - queued) < capacity) ? (length - queued) : capacity;
        uint32_t primask = irq_save();
        if((capacity - ring_used(u)) >= chunk)
        {
            for(uint32_t i = 0; i < chunk; i++)
            {
                u->ring[u->head] = buffer[queued + i];
                u->head = (u->head + 1U) & (u->ring_size - 1U);
            }
            tx_start(u);
            irq_restore(primask);
            queued += chunk;
        }
        else
        {
            irq_restore(primask);	//ring full: let the IRQ drain it, then retry
            if((u->write_timeout_ms != 0U) && wait_over(&wait))
            {
                *done = queued;
                return DRIVER_ERR_TIMEOUT;
            }
        }
    }
    *done = queued;
    return DRIVER_OK;
}

/*
 * Copies what has arrived, up to length. The RX FIFO is emptied here too (interrupts off), so the
 * bytes still below the FIFO threshold come along, and read works in handlers and critical
 * sections where the IRQ can't run (rx_dma: rx_head is read from the stream instead). With read_timeout_ms it waits for the first byte by polling:
 * fine without a scheduler, but it keeps the CPU busy, so a task rather reads with timeout 0 and
 * sleeps between reads.
 */
static driver_status_t usart_read_op(driver_t *drv, void *data, uint32_t length, uint32_t *done)
{
    usart_t *u = usart_of(drv);
    uint8_t *buffer = data;
    if(u->rx_ring == NULL)
    {
        return DRIVER_ERR_UNSUPPORTED;
    }
    wait_t wait = wait_start(u->read_timeout_ms);
    uint32_t got = 0;
    while(1)
    {
        uint32_t primask = irq_save();
        rx_update(u);
        while((got < length) && (u->rx_tail != u->rx_head))
        {
            buffer[got++] = u->rx_ring[u->rx_tail];
            u->rx_tail = (u->rx_tail + 1U) & (u->rx_ring_size - 1U);
        }
        irq_restore(primask);
        if((got > 0U) || (length == 0U) || (u->read_timeout_ms == 0U))
        {
            break;
        }
        if(wait_over(&wait))
        {
            *done = 0;
            return DRIVER_ERR_TIMEOUT;
        }
    }
    *done = got;
    return DRIVER_OK;
}

static driver_status_t usart_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
    usart_t *u = usart_of(drv);
    uint32_t primask;
    switch(request)
    {
        case DRIVER_IOCTL_FLUSH:
            transmit_all(u);
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_BAUD:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = u->baud_rate;
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_ERRORS:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            primask = irq_save();	//a consistent snapshot: the IRQ updates several counters
            *(hal_usart_errors_t *)arg = u->errors;
            irq_restore(primask);
            return DRIVER_OK;
        case HAL_USART_IOCTL_CLEAR_ERRORS:
            primask = irq_save();
            u->errors = (hal_usart_errors_t){0};
            irq_restore(primask);
            return DRIVER_OK;
        case HAL_USART_IOCTL_RX_AVAILABLE:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            primask = irq_save();
            rx_update(u);
            *(uint32_t *)arg = (u->rx_ring != NULL) ? rx_ring_used(u) : 0U;
            irq_restore(primask);
            return DRIVER_OK;
        case HAL_USART_IOCTL_DMA:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = (u->tx_dma ? HAL_USART_DMA_TX : 0U) | (u->rx_dma ? HAL_USART_DMA_RX : 0U);
            return DRIVER_OK;
        default:
            return DRIVER_ERR_PARAM;
    }
}

//The state is already READY (driver.c), so no new write starts; what is queued goes out first.
//The RX stream keeps running (only its interrupt goes off), so bytes still land in the ring
//until deinit, as the RX FIFO keeps them for read without the interrupt.
static driver_status_t usart_stop_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    transmit_all(u);	//the TX stream is stopped too
    nvic_disable_irq(u->irq);
    if(u->tx_dma)
    {
        nvic_disable_irq(tx_stream(u)->irq);
    }
    if(u->rx_dma)
    {
        nvic_disable_irq(rx_stream(u)->irq);
    }
    return DRIVER_OK;
}

//The pins stay in USART mode; with the USART reset the pull-up holds TX at the idle level.
//The ring isn't used after this, so a caller's buffer is free again.
static driver_status_t usart_deinit_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    if(u->tx_dma)
    {
        (void)dma_stream_stop(tx_stream(u));	//idle after stop; DMA1 itself stays clocked
        u->tx_dma = false;
        u->dma_count = 0;
    }
    if(u->rx_dma)
    {
        (void)dma_stream_stop(rx_stream(u));	//before the ring is handed back to the caller
        u->rx_dma = false;
    }
    SET_BIT(*u->rcc_rstr, u->rcc_bit);	//every register of the USART back to its reset value
    CLEAR_BIT(*u->rcc_rstr, u->rcc_bit);
    u->head = 0;
    u->tail = 0;
    u->ring = NULL;
    u->ring_size = 0;
    u->rx_head = 0;
    u->rx_tail = 0;
    u->rx_ring = NULL;
    u->rx_ring_size = 0;
    u->on_receive = NULL;
    return DRIVER_OK;
}

static const driver_ops_t usart_ops =
{
    .init   = usart_init_op,
    .start  = usart_start_op,
    .read   = usart_read_op,
    .write  = usart_write_op,
    .ioctl  = usart_ioctl_op,
    .stop   = usart_stop_op,
    .deinit = usart_deinit_op,
};

//USART3 on PD8 (TX) / PD9 (RX), AF7: the ST-LINK virtual COM port on the Nucleo-144
static const hal_usart_pins_t usart3_vcp_pins = {
    .tx = {PORT_D, 8, 7},
    .rx = {PORT_D, 9, 7},
};
static uint8_t usart3_ring[CONSOLE_RING_SIZE];
static uint8_t usart3_rx_ring[CONSOLE_RX_RING_SIZE];

//The console's streams: TX on DMA1 stream 0 (DMAMUX1 channel 0, request 46 = usart3_tx_dma),
//RX on DMA1 stream 1 (channel 1, request 45 = usart3_rx_dma); RM0433 "DMAMUX1 mapping". Their
//handlers are DMA_STR0_IRQHandler and DMA_STR1_IRQHandler below.
static const usart_dma_t usart3_dma = {
    .tx = { .dma = DMA1, .stream = 0, .irq = IRQ_NO_DMA1_STR0 }, .tx_request = 46,
    .rx = { .dma = DMA1, .stream = 1, .irq = IRQ_NO_DMA1_STR0 + 1U }, .rx_request = 45,
};

//One instance: its usart_t, its driver_t and its interrupt handler. RCC bits: RM0433
//APB1LENR/APB2ENR (the RSTR registers use the same numbers). Only the console has default
//buffers; the others use the caller's (config->tx_buffer, rx_buffer), so an unused instance
//costs no ring. Only the console has DMA streams (DMA NULL: config->tx_dma, rx_dma are refused).
#define USART_INSTANCE(var, drv_name, REGS, BUS, BIT, IRQ, HANDLER, PINS, RING, RING_SIZE, RX_RING, RX_RING_SIZE, DMA) \
    static usart_t var##_ctx = { \
        .regs = (REGS), .rcc_enr = &RCC->BUS##ENR, .rcc_rstr = &RCC->BUS##RSTR, .rcc_bit = (BIT), \
        .irq = (IRQ), .default_pins = (PINS), .default_ring = (RING), \
        .default_ring_size = (RING_SIZE), .default_rx_ring = (RX_RING), \
        .default_rx_ring_size = (RX_RING_SIZE), .dma = (DMA), \
    }; \
    DRIVER_DEFINE_CTX(var, drv_name, &usart_ops, &var##_ctx); \
    void HANDLER(void) { usart_irq(&var##_ctx); }

USART_INSTANCE(hal_usart1, "usart1", USART1, APB2,  4, IRQ_NO_USART1, USART1_IRQHandler, NULL, NULL, 0, NULL, 0, NULL)
USART_INSTANCE(hal_usart2, "usart2", USART2, APB1L, 17, IRQ_NO_USART2, USART2_IRQHandler, NULL, NULL, 0, NULL, 0, NULL)
USART_INSTANCE(hal_usart3, "usart3", USART3, APB1L, 18, IRQ_NO_USART3, USART3_IRQHandler, &usart3_vcp_pins, usart3_ring, sizeof(usart3_ring), usart3_rx_ring, sizeof(usart3_rx_ring), &usart3_dma)
USART_INSTANCE(hal_uart4,  "uart4",  UART4,  APB1L, 19, IRQ_NO_UART4,  UART4_IRQHandler,  NULL, NULL, 0, NULL, 0, NULL)
USART_INSTANCE(hal_uart5,  "uart5",  UART5,  APB1L, 20, IRQ_NO_UART5,  UART5_IRQHandler,  NULL, NULL, 0, NULL, 0, NULL)
USART_INSTANCE(hal_usart6, "usart6", USART6, APB2,  5, IRQ_NO_USART6, USART6_IRQHandler, NULL, NULL, 0, NULL, 0, NULL)
USART_INSTANCE(hal_uart7,  "uart7",  UART7,  APB1L, 30, IRQ_NO_UART7,  UART7_IRQHandler,  NULL, NULL, 0, NULL, 0, NULL)
USART_INSTANCE(hal_uart8,  "uart8",  UART8,  APB1L, 31, IRQ_NO_UART8,  UART8_IRQHandler,  NULL, NULL, 0, NULL, 0, NULL)

void DMA_STR0_IRQHandler(void)
{
    usart_tx_dma_irq(&hal_usart3_ctx);
}

void DMA_STR1_IRQHandler(void)
{
    usart_rx_dma_irq(&hal_usart3_ctx);
}

//The board's console: the USART wired to the ST-LINK. Code above the HAL only uses this name.
//To move the console to another instance, point this at it, and give that instance default
//pins and default rings above, so log_output_init()'s config still works.
driver_t *const hal_usart_console = &hal_usart3;
