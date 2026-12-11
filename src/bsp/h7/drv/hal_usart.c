/*
 * drv/hal_usart.h for the board: USART1/2/3/6 and UART4/5/7/8, one driver instance each,
 * interrupt driven:
 *
 *   usart_write_op() --copy whole buffer--> ring --USARTn_IRQHandler--> 16-byte TX FIFO (TDR) --> pin
 *
 * The hardware FIFOs are on (CR1.FIFOEN). The TX FIFO interrupts when it is down to half (8 bytes)
 * and the handler fills it up again, so one interrupt sends about 8 bytes instead of one, and the
 * line keeps going while the handler is late. The RX FIFO holds 16 bytes before an overrun, so the
 * receive side can be late by 16 byte times instead of one (80 us instead of 5 us at 2 Mbit/s).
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
 * The receiver is on so that line errors are seen; until receive is written, the interrupt reads
 * every received byte from the RX FIFO and drops it (counted in rx_dropped), which also keeps
 * overrun from firing on every byte.
 *
 * Docs: docs/design/drivers.md; src/README.md "4. How a log line gets out"; docs/guides/flashing_and_debugging.md
 *       "Where output goes"; RM0433 USART chapter (CR1, CR3, BRR, ISR, ICR, RDR, TDR, "USART baud
 *       rate generation" for OVER8, "USART FIFOs and thresholds"), RCC chapter (APB1LENR/APB2ENR, APB1LRSTR/APB2RSTR), NVIC
 *       vector table (IRQ numbers); datasheet "Alternate functions" table; UM1974 "USART
 *       communication" (USART3 on PD8/PD9 to the ST-LINK); PM0253 (PRIMASK, BASEPRI, IPSR, DWT).
 */

#include "drv/hal_usart.h"
#include "stm32h743xx.h"
#include "gpio_pins.h"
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
#define USART_CR1_FIFOEN	(1UL << 29)	//the 16-byte TX and RX FIFOs
#define USART_CR3_EIE		(1UL << 0)	//interrupt on framing, overrun and noise errors
#define USART_CR3_TXFTIE	(1UL << 23)	//interrupt while the TX FIFO is at or below TXFTCFG
#define USART_CR3_TXFTCFG_HALF	(2UL << 29)	//TX FIFO threshold: 8 of 16 bytes
#define USART_ISR_PE		(1UL << 0)
#define USART_ISR_FE		(1UL << 1)
#define USART_ISR_NE		(1UL << 2)
#define USART_ISR_ORE		(1UL << 3)
#define USART_ISR_RXFNE		(1UL << 5)	//the RX FIFO holds a byte; PE/FE/NE belong to that byte
#define USART_ISR_TC		(1UL << 6)	//transmission complete: TX FIFO empty and the last stop bit out
#define USART_ISR_TXFNF		(1UL << 7)	//the TX FIFO has room for a byte
#define USART_ISR_TXFT		(1UL << 27)	//the TX FIFO is at or below its threshold
#define USART_ISR_ERRORS	(USART_ISR_PE | USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE)
//ICR clear bits PECF, FECF, NECF, ORECF are at the same positions as the ISR flags

#define CONSOLE_RING_SIZE	1024U		//power of two; the console carries every log line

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
    //set by init
    uint8_t *ring;
    uint32_t ring_size;					//power of two
    uint32_t baud_rate;
    uint32_t write_timeout_ms;			//0: no limit
    volatile uint32_t head;				//next free slot, written by usart_write_op
    volatile uint32_t tail;				//next byte to send, written by the IRQ or the polled path
    hal_usart_errors_t errors;			//written by the IRQ
} usart_t;

static usart_t *usart_of(const driver_t *drv)
{
    return drv->ctx;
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

//Bytes queued and not yet sent. head and tail only ever wrap within the ring, so the masked
//difference is right even when head has wrapped and tail hasn't. One slot always stays empty,
//so a full ring (ring_size - 1 bytes) can be told from an empty one.
static uint32_t ring_used(const usart_t *u)
{
    return (u->head - u->tail) & (u->ring_size - 1U);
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
 * the FIFOs (FIFOEN, writable only while UE is 0), the TX FIFO threshold, the directions, the
 * receive and error interrupts, OVER8 and BRR. With OVER8, BRR
 * holds USARTDIV with its low 4 bits shifted right by one and bit 3 clear.
 */
static void usart_configure(usart_t *u, uint32_t div, bool over8)
{
    SET_BIT(*u->rcc_enr, u->rcc_bit);
    u->regs->CR1 = 0;
    u->regs->CR2 = 0;
    u->regs->CR3 = USART_CR3_EIE | USART_CR3_TXFTCFG_HALF;
    u->regs->BRR = over8 ? ((div & 0xFFF0U) | ((div & 0xFU) >> 1)) : div;
    u->regs->CR1 = USART_CR1_FIFOEN | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXFNEIE | USART_CR1_PEIE |
                   (over8 ? USART_CR1_OVER8 : 0U);
    u->regs->CR1 |= USART_CR1_UE;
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
    uint8_t priority = (cfg->irq_priority != 0U) ? cfg->irq_priority : HAL_USART_DEFAULT_PRIORITY;
    if((div == 0U) || (pins == NULL) || !pin_valid(&pins->tx) || !pin_valid(&pins->rx))
    {
        return DRIVER_ERR_PARAM;
    }
    if((ring == NULL) || (ring_size < HAL_USART_MIN_BUFFER) || ((ring_size & (ring_size - 1U)) != 0U) || (priority > 15U))
    {
        return DRIVER_ERR_PARAM;
    }

    u->ring = ring;
    u->ring_size = ring_size;
    u->head = 0;
    u->tail = 0;
    u->baud_rate = baud;
    u->write_timeout_ms = cfg->write_timeout_ms;
    u->errors = (hal_usart_errors_t){0};
    cycle_counter_start();	//for write_timeout_ms
    usart_configure(u, div, cfg->oversampling_8);
    pin_init(&pins->tx);
    pin_init(&pins->rx);
    nvic_set_priority(u->irq, priority);
    return DRIVER_OK;
}

static driver_status_t usart_start_op(driver_t *drv)
{
    nvic_enable_irq(usart_of(drv)->irq);
    return DRIVER_OK;
}

/*
 * Receive side, one byte at a time until the RX FIFO is empty: PE/FE/NE in ISR describe the byte
 * at the front of the FIFO, so they are counted and cleared through ICR (left set, ORE would keep
 * the interrupt firing) before RDR takes that byte off, and it is dropped.
 * Transmit side: the TX FIFO is filled from the ring until it is full or the ring is empty; TXFTIE
 * goes off when the ring is empty, otherwise TXFT (set while the FIFO is at or below half) would
 * retrigger forever.
 */
static void usart_irq(usart_t *u)
{
    uint32_t isr = u->regs->ISR;
    while((isr & (USART_ISR_RXFNE | USART_ISR_ERRORS)) != 0U)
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
        if((isr & USART_ISR_RXFNE) != 0U)
        {
            (void)u->regs->RDR;
            u->errors.rx_dropped++;
        }
        isr = u->regs->ISR;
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

//Sends whatever is queued in the ring, then buffer, all by polling and with interrupts off.
//For callers that can't rely on the TX interrupt: handlers, critical sections, flush and stop.
//Returns once the last byte is in the TX FIFO, up to 16 bytes before it is on the line.
static void transmit_polled(usart_t *u, const uint8_t *buffer, uint32_t length)
{
    uint32_t primask = irq_save();	//keeps a lower priority USART handler from racing on tail
    tx_irq(u, false);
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
 * in total (DWT cycles, so it also works without a scheduler); then *done says how much was
 * queued. The 64-bit sum of the waited cycles doesn't wrap like CYCCNT does.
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

    const uint64_t limit = (uint64_t)u->write_timeout_ms * (SystemCoreClock / 1000U);
    uint64_t waited = 0;
    uint32_t last = DWT->CYCCNT;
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
            tx_irq(u, true);
            irq_restore(primask);
            queued += chunk;
        }
        else
        {
            irq_restore(primask);	//ring full: let the IRQ drain it, then retry
            uint32_t now = DWT->CYCCNT;
            waited += now - last;
            last = now;
            if((u->write_timeout_ms != 0U) && (waited >= limit))
            {
                *done = queued;
                return DRIVER_ERR_TIMEOUT;
            }
        }
    }
    *done = queued;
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
        default:
            return DRIVER_ERR_PARAM;
    }
}

//The state is already READY (driver.c), so no new write starts; what is queued goes out first
static driver_status_t usart_stop_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    transmit_all(u);
    nvic_disable_irq(u->irq);
    return DRIVER_OK;
}

//The pins stay in USART mode; with the USART reset the pull-up holds TX at the idle level.
//The ring isn't used after this, so a caller's buffer is free again.
static driver_status_t usart_deinit_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    SET_BIT(*u->rcc_rstr, u->rcc_bit);	//every register of the USART back to its reset value
    CLEAR_BIT(*u->rcc_rstr, u->rcc_bit);
    u->head = 0;
    u->tail = 0;
    u->ring = NULL;
    u->ring_size = 0;
    return DRIVER_OK;
}

static const driver_ops_t usart_ops =
{
    .init   = usart_init_op,
    .start  = usart_start_op,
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

//One instance: its usart_t, its driver_t and its interrupt handler. RCC bits: RM0433
//APB1LENR/APB2ENR (the RSTR registers use the same numbers). Only the console has a default
//buffer; the others use the caller's (config->tx_buffer), so an unused instance costs no ring.
#define USART_INSTANCE(var, drv_name, REGS, BUS, BIT, IRQ, HANDLER, PINS, RING, RING_SIZE) \
    static usart_t var##_ctx = { \
        .regs = (REGS), .rcc_enr = &RCC->BUS##ENR, .rcc_rstr = &RCC->BUS##RSTR, .rcc_bit = (BIT), \
        .irq = (IRQ), .default_pins = (PINS), .default_ring = (RING), \
        .default_ring_size = (RING_SIZE), \
    }; \
    DRIVER_DEFINE_CTX(var, drv_name, &usart_ops, &var##_ctx); \
    void HANDLER(void) { usart_irq(&var##_ctx); }

USART_INSTANCE(hal_usart1, "usart1", USART1, APB2,  4, IRQ_NO_USART1, USART1_IRQHandler, NULL, NULL, 0)
USART_INSTANCE(hal_usart2, "usart2", USART2, APB1L, 17, IRQ_NO_USART2, USART2_IRQHandler, NULL, NULL, 0)
USART_INSTANCE(hal_usart3, "usart3", USART3, APB1L, 18, IRQ_NO_USART3, USART3_IRQHandler, &usart3_vcp_pins, usart3_ring, sizeof(usart3_ring))
USART_INSTANCE(hal_uart4,  "uart4",  UART4,  APB1L, 19, IRQ_NO_UART4,  UART4_IRQHandler,  NULL, NULL, 0)
USART_INSTANCE(hal_uart5,  "uart5",  UART5,  APB1L, 20, IRQ_NO_UART5,  UART5_IRQHandler,  NULL, NULL, 0)
USART_INSTANCE(hal_usart6, "usart6", USART6, APB2,  5, IRQ_NO_USART6, USART6_IRQHandler, NULL, NULL, 0)
USART_INSTANCE(hal_uart7,  "uart7",  UART7,  APB1L, 30, IRQ_NO_UART7,  UART7_IRQHandler,  NULL, NULL, 0)
USART_INSTANCE(hal_uart8,  "uart8",  UART8,  APB1L, 31, IRQ_NO_UART8,  UART8_IRQHandler,  NULL, NULL, 0)

//The board's console: the USART wired to the ST-LINK. Code above the HAL only uses this name.
//To move the console to another instance, point this at it, and give that instance default
//pins and a default ring above, so log_output_init()'s NULL config still works.
driver_t *const hal_usart_console = &hal_usart3;
