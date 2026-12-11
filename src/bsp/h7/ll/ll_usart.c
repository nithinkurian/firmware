/*
 * Low-level USART helpers for the STM32H743: peripheral clock and reset, frame format and baud
 * rate setup. API and option values: ll_usart.h. Transmit, receive and the interrupt handler are
 * the driver's (hal_usart.c).
 *
 * Docs: RM0433 USART chapter (CR1, CR2, CR3, BRR, baud rate formula), RCC chapter (APB1LENR,
 *       APB2ENR, APB1LRSTR, APB2RSTR).
 */

#include "ll_usart.h"
#include <stddef.h>

//Where each instance's clock enable and reset bits are: the same bit number in the ENR and RSTR
//register of its bus
typedef struct
{
    USART_RegDef_t *usart;
    __vol uint32_t *enr;
    __vol uint32_t *rstr;
    uint8_t bit;
} usart_rcc_t;

static const usart_rcc_t usart_rcc[] =
{
    {USART1, &RCC->APB2ENR,  &RCC->APB2RSTR,  4},
    {USART2, &RCC->APB1LENR, &RCC->APB1LRSTR, 17},
    {USART3, &RCC->APB1LENR, &RCC->APB1LRSTR, 18},
    {UART4,  &RCC->APB1LENR, &RCC->APB1LRSTR, 19},
    {UART5,  &RCC->APB1LENR, &RCC->APB1LRSTR, 20},
    {USART6, &RCC->APB2ENR,  &RCC->APB2RSTR,  5},
    {UART7,  &RCC->APB1LENR, &RCC->APB1LRSTR, 30},
    {UART8,  &RCC->APB1LENR, &RCC->APB1LRSTR, 31},
};

static const usart_rcc_t *find_rcc(const USART_RegDef_t *usart)
{
    for(size_t i = 0; i < sizeof(usart_rcc) / sizeof(usart_rcc[0]); i++)
    {
        if(usart_rcc[i].usart == usart)
        {
            return &usart_rcc[i];
        }
    }
    return NULL;
}

/*
 * Direction (CR1 TE/RE), word length (CR1 M1:M0), parity (CR1 PCE/PS), stop bits (CR2 STOP),
 * flow control (CR3 RTSE/CTSE) and baud rate (BRR, 16x oversampling: BRR = kernel clock / baud).
 * CR1.UE is cleared first because most of these bits are only writable while it is 0.
 * The kernel clock is USART_KER_CLK_PRES (HSI 64 MHz, see hal_clock.c), not the APB clock.
 */
void ll_usart_init(const USART_Handle_t *handle)
{
    USART_RegDef_t *usart = handle->pUSARTx;
    const USART_Config_t *config = &handle->usart_config;
    const usart_rcc_t *rcc = find_rcc(usart);
    if(rcc != NULL)
    {
        SET_BIT(*rcc->enr, rcc->bit);
    }

    CLEAR_BIT(usart->CR1, 0);   //UE

    bool tx = (config->usart_mode == USART_MODE_TX_ONLY) || (config->usart_mode == USART_MODE_TXRX);
    bool rx = (config->usart_mode == USART_MODE_RX_ONLY) || (config->usart_mode == USART_MODE_TXRX);
    WRITE_REG(usart->CR1, 3, tx ? 1U : 0U, 1);  //TE
    WRITE_REG(usart->CR1, 2, rx ? 1U : 0U, 1);  //RE

    //M1:M0 = 10 for 7 bits, 00 for 8, 01 for 9
    WRITE_REG(usart->CR1, 28, (config->usart_word_length == USART_7_BIT_DATA) ? 1U : 0U, 1);   //M1
    WRITE_REG(usart->CR1, 12, (config->usart_word_length == USART_9_BIT_DATA) ? 1U : 0U, 1);   //M0

    WRITE_REG(usart->CR1, 10, (config->usart_parity_control != USART_PARITY_DISABLE) ? 1U : 0U, 1);   //PCE
    WRITE_REG(usart->CR1, 11, (config->usart_parity_control == USART_PARITY_EN_ODD) ? 1U : 0U, 1);    //PS

    //STOP[1:0], bits 13:12 (00 = 1, 01 = 0.5, 10 = 2, 11 = 1.5)
    WRITE_REG(usart->CR2, 12, config->usart_stop_bit_count, 0x3);

    bool rts = (config->usart_hw_flow_control == USART_HW_FLOW_CTRL_RTS) || (config->usart_hw_flow_control == USART_HW_FLOW_CTRL_CTS_RTS);
    bool cts = (config->usart_hw_flow_control == USART_HW_FLOW_CTRL_CTS) || (config->usart_hw_flow_control == USART_HW_FLOW_CTRL_CTS_RTS);
    WRITE_REG(usart->CR3, 8, rts ? 1U : 0U, 1); //RTSE
    WRITE_REG(usart->CR3, 9, cts ? 1U : 0U, 1); //CTSE

    WRITE_REG(usart->BRR, 0, USART_KER_CLK_PRES / config->usart_baud_rate, 0xFFFF);

    SET_BIT(usart->CR1, 0);     //UE
}

//Set, then clear the reset bit; the clock enable bit is in another register and stays as it was
void ll_usart_reset(USART_RegDef_t *usart)
{
    const usart_rcc_t *rcc = find_rcc(usart);
    if(rcc != NULL)
    {
        SET_BIT(*rcc->rstr, rcc->bit);
        CLEAR_BIT(*rcc->rstr, rcc->bit);
    }
}
