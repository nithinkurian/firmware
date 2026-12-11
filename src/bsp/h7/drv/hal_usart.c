/*
 * hal_usart.h for the board: console output on USART3 (ST-LINK virtual COM port), interrupt driven:
 *
 *   usart_write_op() --copy whole buffer--> tx_ring --USART3_IRQHandler, 1 byte per TXE--> TDR
 *
 * The functions here are the driver operations of hal_usart_console; driver.c calls them only in
 * the right state (write only while RUNNING), so they don't check it again.
 *
 * A whole buffer (one log line) is copied in a few microseconds with interrupts off, so lines from
 * different tasks never mix, and tasks don't spend ~87 us per byte waiting for the UART.
 * When interrupts can't run (handler mode, PRIMASK or BASEPRI set: fault handlers, PendSV, critical
 * sections) the ring is drained and the buffer sent by polling instead, so faults still print.
 * The frame is fixed at 8 data bits, no parity, 1 stop bit, no flow control (what the ST-LINK
 * virtual COM port and scripts/uart.py expect); only the baud rate is configurable.
 *
 * Docs: docs/design/drivers.md; src/README.md "4. How a log line gets out"; docs/guides/flashing_and_debugging.md
 *       "Where output goes"; RM0433 USART chapter (CR1, BRR, ISR.TXE, CR1.TXEIE, TDR, baud rate
 *       formula), RCC chapter (APB1LENR, APB1LRSTR); UM1974 "USART communication" (USART3 on
 *       PD8/PD9 to the ST-LINK); PM0253 (PRIMASK, BASEPRI, IPSR).
 */

#include "drv/hal_usart.h"
#include "stm32h743xx.h"
#include "gpio_pins.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define TX_RING_SIZE		1024U	//power of two
#define USART3_IRQ_PRIORITY	NVIC_IRQ_PRIORITY14	//above SysTick/PendSV (15) of the custom RTOS

//Kernel clock of the baud rate divider. hal_clock.c selects HSI (64 MHz) for USART3 in every
//CLOCK= setting, so this stays valid when the bus clocks change.
#define USART_KER_CLK		HSI_CLK
#define RCC_USART3_BIT		18U			//in RCC_APB1LENR and RCC_APB1LRSTR

#define USART_CR1_UE		(1UL << 0)
#define USART_CR1_RE		(1UL << 2)
#define USART_CR1_TE		(1UL << 3)
#define USART_CR1_TXEIE		(1UL << 7)	//interrupt while TXE is set
#define USART_ISR_TXE		(1UL << 7)	//TDR empty (TXFNF with the FIFO enabled)

static uint32_t baud_rate;

static bool tx_empty(void)
{
    return (USART3->ISR & USART_ISR_TXE) != 0U;
}

//The "transmit register empty" interrupt: on while there is something to send
static void tx_irq(bool enable)
{
    if(enable)
    {
        USART3->CR1 |= USART_CR1_TXEIE;
    }
    else
    {
        USART3->CR1 &= ~USART_CR1_TXEIE;
    }
}

static uint8_t tx_ring[TX_RING_SIZE];
static volatile uint32_t tx_head;	//next free slot, written by usart_write_op
static volatile uint32_t tx_tail;	//next byte to send, written by the IRQ or the polled path

//Bytes queued and not yet sent. head and tail only ever wrap within the ring, so the masked
//difference is right even when head has wrapped and tail hasn't. One slot always stays empty,
//so a full ring (TX_RING_SIZE - 1 bytes) can be told from an empty one.
static uint32_t tx_ring_used(void)
{
    return (tx_head - tx_tail) & (TX_RING_SIZE - 1U);
}

//True in thread mode with interrupts unmasked, i.e. when USART3_IRQHandler can drain the ring
static bool tx_interrupt_usable(void)
{
    uint32_t ipsr, primask, basepri;
    __asm volatile ("MRS %0, IPSR" : "=r"(ipsr));
    __asm volatile ("MRS %0, PRIMASK" : "=r"(primask));
    __asm volatile ("MRS %0, BASEPRI" : "=r"(basepri));
    return (ipsr == 0U) && (primask == 0U) && (basepri == 0U);
}

//Waits until the transmit register is empty, then writes one byte (no interrupt needed)
static void send_byte_polled(uint8_t byte)
{
    while(!tx_empty())
    {
    }
    USART3->TDR = byte;
}

//Clock on, then the frame with UE clear (most CR bits are only writable while UE is 0).
//CR1/CR2/CR3 = 0 means 8 data bits, no parity, 1 stop bit, no flow control, no FIFO; on top
//of that only the directions and BRR (16x oversampling: BRR = kernel clock / baud).
static void usart3_configure(void)
{
    SET_BIT(RCC->APB1LENR, RCC_USART3_BIT);
    USART3->CR1 = 0;
    USART3->CR2 = 0;
    USART3->CR3 = 0;
    USART3->BRR = USART_KER_CLK / baud_rate;
    USART3->CR1 = USART_CR1_TE | USART_CR1_RE;
    USART3->CR1 |= USART_CR1_UE;
}

//USART3 on PD8 (TX) / PD9 (RX), AF7: the ST-LINK virtual COM port on the Nucleo-144.
//The USART is enabled before the pins are switched to it, so TX is already idle (high) when it
//reaches the pin. Muxing first lets the line drop low for a moment, and the PC side reads that
//as a start bit: a garbage byte before the first message.
static driver_status_t usart_init_op(driver_t *drv, const void *config)
{
    (void)drv;
    const hal_usart_config_t *usart_config = config;
    uint32_t baud = (usart_config != NULL) ? usart_config->baud_rate : HAL_USART_DEFAULT_BAUD;
    //BRR = kernel clock / baud must fit its 16 bits and be at least 16 (oversampling by 16)
    if((baud == 0U) || ((USART_KER_CLK / baud) < 16U) || ((USART_KER_CLK / baud) > 0xFFFFU))
    {
        return DRIVER_ERR_PARAM;
    }

    tx_head = 0;
    tx_tail = 0;
    baud_rate = baud;
    usart3_configure();

    GPIO_Handle_t gpio_handle;
    gpio_handle.pGPIOx = GPIOD;

    gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_ALTFN;
    //pull-up keeps the lines at the UART idle level whenever nothing drives them
    gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_PU;
    gpio_handle.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_HIGH;
    gpio_handle.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
    gpio_handle.gpio_pin_config.gpio_pin_alt_fun_mode = 7;	//USART3

    gpio_handle.gpio_pin_config.gpio_pin_number = 8;
    gpio_pin_init(&gpio_handle);
    gpio_handle.gpio_pin_config.gpio_pin_number = 9;
    gpio_pin_init(&gpio_handle);

    nvic_set_priority(IRQ_NO_USART3, USART3_IRQ_PRIORITY);
    return DRIVER_OK;
}

static driver_status_t usart_start_op(driver_t *drv)
{
    (void)drv;
    nvic_enable_irq(IRQ_NO_USART3);
    return DRIVER_OK;
}

//Sends one byte per TXE interrupt; turns TXEIE off when the ring is empty, otherwise TXE (set
//whenever TDR is empty) would retrigger forever
void USART3_IRQHandler(void)
{
    if(((USART3->CR1 & USART_CR1_TXEIE) != 0U) && tx_empty())
    {
        if(tx_tail != tx_head)
        {
            USART3->TDR = tx_ring[tx_tail];
            tx_tail = (tx_tail + 1U) & (TX_RING_SIZE - 1U);
        }
        if(tx_tail == tx_head)
        {
            tx_irq(false);
        }
    }
}

//Sends whatever is queued in the ring, then buffer, all by polling and with interrupts off.
//For callers that can't rely on the TX interrupt: handlers, critical sections, flush and stop.
static void transmit_polled(const uint8_t *buffer, uint32_t length)
{
    uint32_t primask = irq_save();	//keeps a lower priority USART3_IRQHandler from racing on tx_tail
    tx_irq(false);
    while(tx_tail != tx_head)	//queued lines first, to keep the order
    {
        send_byte_polled(tx_ring[tx_tail]);
        tx_tail = (tx_tail + 1U) & (TX_RING_SIZE - 1U);
    }
    while(length--)
    {
        send_byte_polled(*buffer++);
    }
    irq_restore(primask);
}

//Bytes are sent unchanged. A buffer that fits in the ring is queued in one piece, so lines from
//different tasks never mix.
static driver_status_t usart_write_op(driver_t *drv, const void *data, uint32_t length, uint32_t *done)
{
    (void)drv;
    const uint8_t *buffer = data;
    *done = length;
    if(!tx_interrupt_usable())
    {
        transmit_polled(buffer, length);
        return DRIVER_OK;
    }

    while(length > 0)
    {
        //A longer buffer goes in ring-sized chunks
        uint32_t chunk = (length < TX_RING_SIZE - 1U) ? length : (TX_RING_SIZE - 1U);
        uint32_t primask = irq_save();
        if((TX_RING_SIZE - 1U - tx_ring_used()) >= chunk)
        {
            for(uint32_t i = 0; i < chunk; i++)
            {
                tx_ring[tx_head] = buffer[i];
                tx_head = (tx_head + 1U) & (TX_RING_SIZE - 1U);
            }
            tx_irq(true);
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
    (void)drv;
    switch(request)
    {
        case DRIVER_IOCTL_FLUSH:
            transmit_polled(NULL, 0);
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_BAUD:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = baud_rate;
            return DRIVER_OK;
        default:
            return DRIVER_ERR_PARAM;
    }
}

//The state is already READY (driver.c), so no new write starts; what is queued goes out first
static driver_status_t usart_stop_op(driver_t *drv)
{
    (void)drv;
    transmit_polled(NULL, 0);
    nvic_disable_irq(IRQ_NO_USART3);
    return DRIVER_OK;
}

//The pins stay in USART mode; with the USART reset the pull-up holds TX at the idle level
static driver_status_t usart_deinit_op(driver_t *drv)
{
    (void)drv;
    SET_BIT(RCC->APB1LRSTR, RCC_USART3_BIT);	//every USART3 register back to its reset value
    CLEAR_BIT(RCC->APB1LRSTR, RCC_USART3_BIT);
    tx_head = 0;
    tx_tail = 0;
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

//The board's console UART (USART3 here); code above the HAL doesn't need to know which instance it is
DRIVER_DEFINE(hal_usart_console, "usart3", &usart_ops);
