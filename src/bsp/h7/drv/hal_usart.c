/*
 * drv/hal_usart.h for the board: USART1/2/3/6 and UART4/5/7/8, one driver instance each,
 * interrupt driven:
 *
 *   usart_write_op() --copy whole buffer--> ring --USARTn_IRQHandler, 1 byte per TXE--> TDR
 *
 * Every instance has its own usart_t (registers, RCC bits, IRQ, default pins, ring, state),
 * reached through drv->ctx, so the operations below serve all of them. driver.c calls them only
 * in the right state (write only while RUNNING), so they don't check it again.
 *
 * A whole buffer (one log line) is copied in a few microseconds with interrupts off, so lines from
 * different tasks never mix, and tasks don't spend ~87 us per byte waiting for the UART.
 * When interrupts can't run (handler mode, PRIMASK or BASEPRI set: fault handlers, PendSV, critical
 * sections) the ring is drained and the buffer sent by polling instead, so faults still print.
 * The frame is fixed at 8 data bits, no parity, 1 stop bit, no flow control (what the ST-LINK
 * virtual COM port and scripts/uart.py expect); the baud rate and the pins are configurable.
 *
 * Docs: docs/design/drivers.md; src/README.md "4. How a log line gets out"; docs/guides/flashing_and_debugging.md
 *       "Where output goes"; RM0433 USART chapter (CR1, BRR, ISR.TXE, CR1.TXEIE, TDR, baud rate
 *       formula), RCC chapter (APB1LENR/APB2ENR, APB1LRSTR/APB2RSTR), NVIC vector table (IRQ
 *       numbers); datasheet "Alternate functions" table; UM1974 "USART communication" (USART3
 *       on PD8/PD9 to the ST-LINK); PM0253 (PRIMASK, BASEPRI, IPSR).
 */

#include "drv/hal_usart.h"
#include "stm32h743xx.h"
#include "gpio_pins.h"
#include <stdbool.h>
#include <stddef.h>

#define USART_IRQ_PRIORITY	NVIC_IRQ_PRIORITY14	//above SysTick/PendSV (15) of the custom RTOS

//Kernel clock of the baud rate divider. hal_clock.c selects HSI (64 MHz) for every USART/UART
//in every CLOCK= setting, so this stays valid when the bus clocks change.
#define USART_KER_CLK		HSI_CLK

#define USART_CR1_UE		(1UL << 0)
#define USART_CR1_RE		(1UL << 2)
#define USART_CR1_TE		(1UL << 3)
#define USART_CR1_TXEIE		(1UL << 7)	//interrupt while TXE is set
#define USART_ISR_TXE		(1UL << 7)	//TDR empty (TXFNF with the FIFO enabled)

//Transmit ring sizes, powers of two: the console carries every log line, the others start small
#define CONSOLE_RING_SIZE	1024U
#define PORT_RING_SIZE		256U

typedef struct
{
    USART_RegDef_t *const regs;
    __vol uint32_t *const rcc_enr;		//RCC_APB1LENR or RCC_APB2ENR
    __vol uint32_t *const rcc_rstr;		//RCC_APB1LRSTR or RCC_APB2RSTR: same bit number
    const uint8_t rcc_bit;
    const uint8_t irq;					//IRQ_NO_*
    const hal_usart_pins_t *const default_pins;	//NULL: driver_init needs config->pins
    uint8_t *const ring;
    const uint32_t ring_size;			//power of two
    volatile uint32_t head;				//next free slot, written by usart_write_op
    volatile uint32_t tail;				//next byte to send, written by the IRQ or the polled path
    uint32_t baud_rate;
} usart_t;

static usart_t *usart_of(const driver_t *drv)
{
    return drv->ctx;
}

static bool tx_empty(const usart_t *u)
{
    return (u->regs->ISR & USART_ISR_TXE) != 0U;
}

//The "transmit register empty" interrupt: on while there is something to send
static void tx_irq(usart_t *u, bool enable)
{
    if(enable)
    {
        u->regs->CR1 |= USART_CR1_TXEIE;
    }
    else
    {
        u->regs->CR1 &= ~USART_CR1_TXEIE;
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

//Waits until the transmit register is empty, then writes one byte (no interrupt needed)
static void send_byte_polled(usart_t *u, uint8_t byte)
{
    while(!tx_empty(u))
    {
    }
    u->regs->TDR = byte;
}

//Clock on, then the frame with UE clear (most CR bits are only writable while UE is 0).
//CR1/CR2/CR3 = 0 means 8 data bits, no parity, 1 stop bit, no flow control, no FIFO; on top
//of that only the directions and BRR (16x oversampling: BRR = kernel clock / baud).
static void usart_configure(usart_t *u)
{
    SET_BIT(*u->rcc_enr, u->rcc_bit);
    u->regs->CR1 = 0;
    u->regs->CR2 = 0;
    u->regs->CR3 = 0;
    u->regs->BRR = USART_KER_CLK / u->baud_rate;
    u->regs->CR1 = USART_CR1_TE | USART_CR1_RE;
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
    usart_t *u = usart_of(drv);
    const hal_usart_config_t *usart_config = config;
    uint32_t baud = (usart_config != NULL) ? usart_config->baud_rate : HAL_USART_DEFAULT_BAUD;
    const hal_usart_pins_t *pins = ((usart_config != NULL) && (usart_config->pins != NULL)) ? usart_config->pins : u->default_pins;
    //BRR = kernel clock / baud must fit its 16 bits and be at least 16 (oversampling by 16)
    if((baud == 0U) || ((USART_KER_CLK / baud) < 16U) || ((USART_KER_CLK / baud) > 0xFFFFU))
    {
        return DRIVER_ERR_PARAM;
    }
    if((pins == NULL) || !pin_valid(&pins->tx) || !pin_valid(&pins->rx))
    {
        return DRIVER_ERR_PARAM;
    }

    u->head = 0;
    u->tail = 0;
    u->baud_rate = baud;
    usart_configure(u);
    pin_init(&pins->tx);
    pin_init(&pins->rx);
    nvic_set_priority(u->irq, USART_IRQ_PRIORITY);
    return DRIVER_OK;
}

static driver_status_t usart_start_op(driver_t *drv)
{
    nvic_enable_irq(usart_of(drv)->irq);
    return DRIVER_OK;
}

//Sends one byte per TXE interrupt; turns TXEIE off when the ring is empty, otherwise TXE (set
//whenever TDR is empty) would retrigger forever
static void usart_irq(usart_t *u)
{
    if(((u->regs->CR1 & USART_CR1_TXEIE) != 0U) && tx_empty(u))
    {
        if(u->tail != u->head)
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

//Bytes are sent unchanged. A buffer that fits in the ring is queued in one piece, so lines from
//different tasks never mix.
static driver_status_t usart_write_op(driver_t *drv, const void *data, uint32_t length, uint32_t *done)
{
    usart_t *u = usart_of(drv);
    const uint8_t *buffer = data;
    *done = length;
    if(!tx_interrupt_usable())
    {
        transmit_polled(u, buffer, length);
        return DRIVER_OK;
    }

    uint32_t capacity = u->ring_size - 1U;
    while(length > 0)
    {
        //A longer buffer goes in ring-sized chunks
        uint32_t chunk = (length < capacity) ? length : capacity;
        uint32_t primask = irq_save();
        if((capacity - ring_used(u)) >= chunk)
        {
            for(uint32_t i = 0; i < chunk; i++)
            {
                u->ring[u->head] = buffer[i];
                u->head = (u->head + 1U) & (u->ring_size - 1U);
            }
            tx_irq(u, true);
            irq_restore(primask);
            buffer += chunk;
            length -= chunk;
        }
        else
        {
            irq_restore(primask);	//ring full: let the IRQ drain it, then retry
        }
    }
    return DRIVER_OK;
}

static driver_status_t usart_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
    usart_t *u = usart_of(drv);
    switch(request)
    {
        case DRIVER_IOCTL_FLUSH:
            transmit_polled(u, NULL, 0);
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_BAUD:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = u->baud_rate;
            return DRIVER_OK;
        default:
            return DRIVER_ERR_PARAM;
    }
}

//The state is already READY (driver.c), so no new write starts; what is queued goes out first
static driver_status_t usart_stop_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    transmit_polled(u, NULL, 0);
    nvic_disable_irq(u->irq);
    return DRIVER_OK;
}

//The pins stay in USART mode; with the USART reset the pull-up holds TX at the idle level
static driver_status_t usart_deinit_op(driver_t *drv)
{
    usart_t *u = usart_of(drv);
    SET_BIT(*u->rcc_rstr, u->rcc_bit);	//every register of the USART back to its reset value
    CLEAR_BIT(*u->rcc_rstr, u->rcc_bit);
    u->head = 0;
    u->tail = 0;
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

//One instance: its ring, its usart_t, its driver_t and its interrupt handler. RCC bits: RM0433
//APB1LENR/APB2ENR (the RSTR registers use the same numbers).
#define USART_INSTANCE(var, drv_name, REGS, BUS, BIT, IRQ, HANDLER, RING_SIZE, PINS) \
    _Static_assert(((RING_SIZE) & ((RING_SIZE) - 1U)) == 0U, "ring size must be a power of two"); \
    static uint8_t var##_ring[RING_SIZE]; \
    static usart_t var##_ctx = { \
        .regs = (REGS), .rcc_enr = &RCC->BUS##ENR, .rcc_rstr = &RCC->BUS##RSTR, .rcc_bit = (BIT), \
        .irq = (IRQ), .default_pins = (PINS), .ring = var##_ring, .ring_size = (RING_SIZE), \
    }; \
    DRIVER_DEFINE_CTX(var, drv_name, &usart_ops, &var##_ctx); \
    void HANDLER(void) { usart_irq(&var##_ctx); }

USART_INSTANCE(hal_usart1, "usart1", USART1, APB2,  4, IRQ_NO_USART1, USART1_IRQHandler, PORT_RING_SIZE, NULL)
USART_INSTANCE(hal_usart2, "usart2", USART2, APB1L, 17, IRQ_NO_USART2, USART2_IRQHandler, PORT_RING_SIZE, NULL)
USART_INSTANCE(hal_usart3, "usart3", USART3, APB1L, 18, IRQ_NO_USART3, USART3_IRQHandler, CONSOLE_RING_SIZE, &usart3_vcp_pins)
USART_INSTANCE(hal_uart4,  "uart4",  UART4,  APB1L, 19, IRQ_NO_UART4,  UART4_IRQHandler,  PORT_RING_SIZE, NULL)
USART_INSTANCE(hal_uart5,  "uart5",  UART5,  APB1L, 20, IRQ_NO_UART5,  UART5_IRQHandler,  PORT_RING_SIZE, NULL)
USART_INSTANCE(hal_usart6, "usart6", USART6, APB2,  5, IRQ_NO_USART6, USART6_IRQHandler, PORT_RING_SIZE, NULL)
USART_INSTANCE(hal_uart7,  "uart7",  UART7,  APB1L, 30, IRQ_NO_UART7,  UART7_IRQHandler,  PORT_RING_SIZE, NULL)
USART_INSTANCE(hal_uart8,  "uart8",  UART8,  APB1L, 31, IRQ_NO_UART8,  UART8_IRQHandler,  PORT_RING_SIZE, NULL)

//The board's console: the USART wired to the ST-LINK. Code above the HAL only uses this name.
//To move the console to another instance, point this at it, and give that instance default
//pins and CONSOLE_RING_SIZE above, so log_output_init()'s NULL config still works.
driver_t *const hal_usart_console = &hal_usart3;
