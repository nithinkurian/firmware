#ifndef LL_USART_H
#define LL_USART_H

/*
 * Low-level USART helpers for the STM32H743. No state and no lifecycle: hal_usart.c owns USART3
 * and the console driver's lifecycle, and calls these. Fill a USART_Handle_t (instance +
 * configuration, values from the USART_* lists below) and call ll_usart_init(); the inline
 * functions are the per-byte transmit steps.
 *
 * Docs: RM0433 USART chapter (CR1, CR2, CR3, BRR, ISR, TDR, baud rate formula), RCC chapter
 *       (APB1LENR/APB2ENR, APB1LRSTR/APB2RSTR); docs/design/drivers.md "Layers".
 */

#include <stdbool.h>
#include <stdint.h>
#include "stm32h743xx.h"

//USART kernel clock used for the baud rate divider. hal_clock.c selects HSI (64 MHz) for USART3
//in every CLOCK= setting, so this stays valid when the bus clocks change.
#define USART_KER_CLK_PRES HSI_CLK

typedef struct
{
    uint8_t usart_mode;             //USART_MODE_*
    uint32_t usart_baud_rate;       //bits per second; BRR = USART_KER_CLK_PRES / baud must be 16..65535
    uint8_t usart_parity_control;   //USART_PARITY_*
    uint8_t usart_word_length;      //USART_*_BIT_DATA
    uint8_t usart_stop_bit_count;   //USART_*_STOP_BIT(S)
    uint8_t usart_hw_flow_control;  //USART_HW_FLOW_CTRL_*
} USART_Config_t;

typedef struct
{
    USART_RegDef_t *pUSARTx;        //USART1..UART8
    USART_Config_t usart_config;
} USART_Handle_t;

//Which directions are enabled (CR1 TE/RE)
#define USART_MODE_TX_ONLY              0
#define USART_MODE_RX_ONLY              1
#define USART_MODE_TXRX                 2

//Parity bit after the data bits (CR1 PCE/PS); it takes the place of the top data bit, so
//8 data bits + parity needs USART_9_BIT_DATA
#define USART_PARITY_DISABLE            0
#define USART_PARITY_EN_EVEN            1
#define USART_PARITY_EN_ODD             2

//Bits per frame, parity included (CR1 M1:M0)
#define USART_8_BIT_DATA                0
#define USART_9_BIT_DATA                1
#define USART_7_BIT_DATA                2

//Stop bits; the values are the CR2 STOP field
#define USART_1_STOP_BIT                0
#define USART_0_5_STOP_BITS             1
#define USART_2_STOP_BITS               2
#define USART_1_5_STOP_BITS             3

//Hardware flow control lines (CR3 CTSE/RTSE); the ST-LINK virtual COM port has neither
#define USART_HW_FLOW_CTRL_NONE         0
#define USART_HW_FLOW_CTRL_CTS          1
#define USART_HW_FLOW_CTRL_RTS          2
#define USART_HW_FLOW_CTRL_CTS_RTS      3

#define USART_ISR_TXE                   (1U << 7)   //TDR empty (TXFNF with the FIFO enabled)
#define USART_CR1_TXEIE                 (1U << 7)   //interrupt while TXE is set

//Turns the USART's clock on, configures it from handle->usart_config and enables it. Pins and
//NVIC are the caller's job. Doesn't check the config: hal_usart.c validates the baud rate.
void ll_usart_init(const USART_Handle_t *handle);
//Every register of the USART back to its reset value (RCC peripheral reset)
void ll_usart_reset(USART_RegDef_t *usart);

static inline bool ll_usart_tx_empty(const USART_RegDef_t *usart)
{
    return (usart->ISR & USART_ISR_TXE) != 0U;
}

static inline void ll_usart_write_tdr(USART_RegDef_t *usart, uint8_t byte)
{
    usart->TDR = byte;
}

//The "transmit register empty" interrupt: on while there is something to send
static inline void ll_usart_tx_irq(USART_RegDef_t *usart, bool enable)
{
    if(enable)
    {
        usart->CR1 |= USART_CR1_TXEIE;
    }
    else
    {
        usart->CR1 &= ~USART_CR1_TXEIE;
    }
}

static inline bool ll_usart_tx_irq_enabled(const USART_RegDef_t *usart)
{
    return (usart->CR1 & USART_CR1_TXEIE) != 0U;
}

#endif // LL_USART_H
