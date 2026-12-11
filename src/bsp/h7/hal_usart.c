/*
 * hal_usart.h for the board: console output on USART3 (ST-LINK virtual COM port), interrupt driven:
 *
 *   hal_usart_transmit() --copy whole buffer--> tx_ring --USART3_IRQHandler, 1 byte per TXE--> TDR
 *
 * A whole buffer (one log line) is copied in a few microseconds with interrupts off, so lines from
 * different tasks never mix, and tasks don't spend ~87 us per byte waiting for the UART.
 * When interrupts can't run (handler mode, PRIMASK or BASEPRI set: fault handlers, PendSV, critical
 * sections) the ring is drained and the buffer sent by polling instead, so faults still print.
 * The register-level setup (baud rate, frame format, NVIC) is in stm32h743xx_usart_driver.c.
 *
 * Docs: src/README.md "4. How a log line gets out"; docs/notes/flash_debug_semihosting.md
 *       "Where output goes"; RM0433 USART chapter (ISR.TXE, CR1.TXEIE, TDR); UM1974 "USART
 *       communication" (USART3 on PD8/PD9 to the ST-LINK); PM0253 (PRIMASK, BASEPRI, IPSR).
 */

#include "hal_usart.h"
#include "hal_gpio.h"
#include "stm32h743xx.h"
#include "stm32h743xx_gpio_driver.h"
#include "stm32h743xx_usart_driver.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define TX_RING_SIZE		1024U	//power of two
#define USART3_IRQ_PRIORITY	NVIC_IRQ_PRIORITY14	//above SysTick/PendSV (15) of the custom RTOS

#define USART_ISR_TXE		(1U << 7)	//TXE (TXFNF with FIFO enabled)
#define USART_CR1_TXEIE		(1U << 7)	//interrupt while TXE is set

USART_Handle_t usart3_handle;
//false until hal_usart_init(): earlier output is dropped (the pins aren't set up yet)
static bool usart3_ready = false;

static uint8_t tx_ring[TX_RING_SIZE];
static volatile uint32_t tx_head;	//next free slot, written by hal_usart_transmit
static volatile uint32_t tx_tail;	//next byte to send, written by the IRQ or the polled path

//Bytes queued and not yet sent. head and tail only ever wrap within the ring, so the masked
//difference is right even when head has wrapped and tail hasn't. One slot always stays empty,
//so a full ring (TX_RING_SIZE - 1 bytes) can be told from an empty one.
static uint32_t tx_ring_used(void)
{
    return (tx_head - tx_tail) & (TX_RING_SIZE - 1U);
}

//Interrupts off, returning the old PRIMASK. Unlike disable_interrupt() it doesn't touch the
//critical section count, so it is safe in handlers and inside a critical section.
static uint32_t irq_save(void)
{
    uint32_t primask;
    __asm volatile ("MRS %0, PRIMASK" : "=r"(primask));
    __asm volatile ("cpsid i" : : : "memory");
    return primask;
}

//Puts back the PRIMASK irq_save() returned: interrupts come back on only if they were on before
static void irq_restore(uint32_t primask)
{
    __asm volatile ("MSR PRIMASK, %0" : : "r"(primask) : "memory");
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
    while(!(USART3->ISR & USART_ISR_TXE))
    {
    }
    USART3->TDR = byte;
}

//USART3 on PD8 (TX) / PD9 (RX), AF7: the ST-LINK virtual COM port on the Nucleo-144.
//The USART is enabled before the pins are switched to it, so TX is already idle (high) when it
//reaches the pin. Muxing first lets the line drop low for a moment, and the PC side reads that
//as a start bit: a garbage byte before the first message.
void hal_usart_init(void)
{
    usart3_handle.pUSARTx = USART3;

    usart3_handle.usart_config.usart_mode = USART_MODE_TXRX;
    usart3_handle.usart_config.usart_baud_rate = USART_STD_BAUD_115200;
    usart3_handle.usart_config.usart_parity_control = USART_PARITY_DISABLE;
    usart3_handle.usart_config.usart_word_length = USART_8_BIT_DATA;
    usart3_handle.usart_config.usart_stop_bit_count = USART_1_STOP_BIT;
    usart3_handle.usart_config.usart_hw_flow_control = USART_HW_FLOW_CTRL_NONE;
    usart_init(&usart3_handle);

    GPIO_Handle_t gpio_handle;
    gpio_handle.pGPIOx = GPIOD;

    gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_ALTFN;
    //pull-up keeps the lines at the UART idle level whenever nothing drives them
    gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_PU;
    gpio_handle.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_HIGH;
    gpio_handle.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
    gpio_handle.gpio_pin_config.gpio_pin_alt_fun_mode = GPIO_ALT_FN_7;

    gpio_handle.gpio_pin_config.gpio_pin_number = 8;
    gpio_init(&gpio_handle);
    gpio_handle.gpio_pin_config.gpio_pin_number = 9;
    gpio_init(&gpio_handle);

    usart_irq_priorityconfig(IRQ_NO_USART3, USART3_IRQ_PRIORITY);
    usart_irq_interrupt_config(IRQ_NO_USART3, ENABLE);

    usart3_ready = true;

}

//Sends one byte per TXE interrupt; turns TXEIE off when the ring is empty, otherwise TXE (set
//whenever TDR is empty) would retrigger forever
void USART3_IRQHandler(void)
{
    if((USART3->CR1 & USART_CR1_TXEIE) && (USART3->ISR & USART_ISR_TXE))
    {
        if(tx_tail != tx_head)
        {
            USART3->TDR = tx_ring[tx_tail];
            tx_tail = (tx_tail + 1U) & (TX_RING_SIZE - 1U);
        }
        if(tx_tail == tx_head)
        {
            USART3->CR1 &= ~USART_CR1_TXEIE;
        }
    }
}

//Sends whatever is queued in the ring, then buffer, all by polling and with interrupts off.
//For callers that can't rely on the TX interrupt: handlers, critical sections, hal_usart_flush.
static void transmit_polled(const uint8_t *buffer, uint32_t length)
{
    uint32_t primask = irq_save();	//keeps a lower priority USART3_IRQHandler from racing on tx_tail
    USART3->CR1 &= ~USART_CR1_TXEIE;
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

//Sends whatever is still queued, by polling; for stops where interrupts won't run again
void hal_usart_flush(void)
{
    if(usart3_ready)
    {
        transmit_polled(NULL, 0);
    }
}

//The board's console UART (USART3 here); code above the HAL doesn't need to know which instance it is.
//Also the target of newlib's _write (syscalls.c), so printf and log_write end up here.
//Output before hal_usart_init() is dropped. Bytes are sent unchanged.
void hal_usart_transmit(uint8_t *buffer,uint16_t length)
{
    if(!usart3_ready)
    {
        return;
    }
    if(!tx_interrupt_usable())
    {
        transmit_polled(buffer, length);
        return;
    }

    while(length > 0)
    {
        //A buffer that fits is queued in one piece; a longer one goes in ring-sized chunks
        uint32_t chunk = (length < TX_RING_SIZE - 1U) ? length : (TX_RING_SIZE - 1U);
        uint32_t primask = irq_save();
        if((TX_RING_SIZE - 1U - tx_ring_used()) >= chunk)
        {
            for(uint32_t i = 0; i < chunk; i++)
            {
                tx_ring[tx_head] = buffer[i];
                tx_head = (tx_head + 1U) & (TX_RING_SIZE - 1U);
            }
            USART3->CR1 |= USART_CR1_TXEIE;
            irq_restore(primask);
            buffer += chunk;
            length -= chunk;
        }
        else
        {
            irq_restore(primask);	//ring full: let the IRQ drain it, then retry
        }
    }
}
