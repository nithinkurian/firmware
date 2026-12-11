#ifndef STM32H743XX_USART_DRIVER_H
#define STM32H743XX_USART_DRIVER_H

/*
 * Register-level USART driver for the STM32H743. Fill a USART_Handle_t (instance + configuration,
 * values from the USART_* lists below) and call usart_init(). Used by hal_usart.c for USART3.
 *
 * Docs: RM0433 USART chapter; stm32h743xx_usart_driver.c header (what is implemented).
 */

#include <stdint.h>
#include "stm32h743xx.h"

//USART kernel clock used for the baud rate divider. hal_clock.c selects HSI (64 MHz) for USART3
//in every CLOCK= setting, so this stays valid when the bus clocks change.
#define USART_KER_CLK_PRES HSI_CLK


/*
 * Configuration structure for USART
 */
typedef struct
{
    uint8_t usart_mode;             //Possible values from @USART_MODES
    uint32_t usart_baud_rate;        //Possible values from @USART_BAUD
    uint8_t usart_parity_control;   //Possible values from @USART_PARITYCONTROL
    uint8_t usart_word_length;      //Possible values from @USART_WORDLENGTH
    uint8_t usart_stop_bit_count;   //Possible values from @USART_NOOFSTOPBITS
    uint8_t usart_hw_flow_control;  //Possible values from @USART_HWFLOWCONTROL
} USART_Config_t;

/*
 * USART handle
 */
typedef struct
{
    USART_RegDef_t *pUSARTx;
    USART_Config_t usart_config;
} USART_Handle_t;

/*
 * @USART_MODES
 * Which directions are enabled (CR1 TE/RE)
 */
#define USART_MODE_TX_ONLY              0
#define USART_MODE_RX_ONLY              1
#define USART_MODE_TXRX                 2

/*
 *@USART_BAUD
 *Bits per second. Any value works (BRR = kernel clock / baud); with the 64 MHz HSI kernel clock
 *and 16x oversampling the top usable rate is 4 Mbaud.
 */
#define USART_STD_BAUD_1200                 1200UL
#define USART_STD_BAUD_2400                 2400UL
#define USART_STD_BAUD_9600                 9600UL
#define USART_STD_BAUD_19200                19200UL
#define USART_STD_BAUD_38400                38400UL
#define USART_STD_BAUD_57600                57600UL
#define USART_STD_BAUD_115200               115200UL
#define USART_STD_BAUD_230400               230400UL
#define USART_STD_BAUD_460800               460800UL
#define USART_STD_BAUD_921600               921600UL
#define USART_STD_BAUD_2M                   2000000UL
#define USART_STD_BAUD_3M                   3000000UL
#define USART_STD_BAUD_4M                   4000000UL


/*
 *@USART_PARITYCONTROL
 *Parity bit after the data bits (CR1 PCE/PS); it takes the place of the top data bit, so
 *8 data bits + parity needs USART_9_BIT_DATA
 */

#define USART_PARITY_EN_ODD   2
#define USART_PARITY_EN_EVEN  1
#define USART_PARITY_DISABLE  0

/*
 *@USART_WORDLENGTH
 *Bits per frame, parity included (CR1 M1:M0)
 */
#define USART_8_BIT_DATA           0
#define USART_9_BIT_DATA           1
#define USART_7_BIT_DATA           2

/*
 *@USART_NOOFSTOPBITS
 *Stop bits; the values are the CR2 STOP field
 */
#define USART_1_STOP_BIT           0
#define USART_0_5_STOP_BITS        1
#define USART_2_STOP_BITS          2
#define USART_1_5_STOP_BITS        3
/*
 *@USART_HWFLOWCONTROL
 *Hardware flow control lines (CR3 CTSE/RTSE); the ST-LINK virtual COM port has neither
 */
#define USART_HW_FLOW_CTRL_NONE     0
#define USART_HW_FLOW_CTRL_CTS      1
#define USART_HW_FLOW_CTRL_RTS      2
#define USART_HW_FLOW_CTRL_CTS_RTS  3

/*****************************USART APIs******************************/
//Details of each function are above its definition in stm32h743xx_usart_driver.c.
//p_usartx is USART1..UART8; none of these check for NULL.

/*
 * peripheral clock setup
 */
//Peripheral clock on (ENABLE) or off (DISABLE)
void usart_peri_clk_control(USART_RegDef_t *p_usartx, uint8_t en_or_di);

/*
 * Init and deinit
 */
//Configures and enables the USART from p_handle->usart_config; turns its clock on itself.
//Pins and NVIC are the caller's job (see hal_usart.c).
void usart_init(USART_Handle_t *p_handle);
//Puts every register of the USART back to its reset value (RCC peripheral reset)
void usart_deinit(USART_RegDef_t *p_usartx);

/*
 * read write
 * Only usart_send_data() is implemented. The others are empty placeholders (they do nothing) for
 * receive and for interrupt, FIFO and DMA transfers; hal_usart.c sends with its own TX interrupt.
 */

//Sends length bytes by polling: waits for TXE after each byte. Blocks until the last byte is in TDR.
void usart_send_data(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);

void usart_receive_data(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_receive_data_it(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_receive_data_fifo(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_receive_data_fifo_it(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_receive_data_dma(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_receive_data_dma_it(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);

void usart_send_data_it(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_send_data_fifo(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_send_data_fifo_it(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_send_data_dma(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);
void usart_send_data_dma_it(USART_Handle_t *p_handle,uint8_t *buffer,uint16_t length);

/*
 * interrupt
 */
//NVIC enable/disable and priority, same as the GPIO driver's: irq_number is IRQ_NO_*
void usart_irq_interrupt_config(uint8_t irq_number,uint8_t en_or_di);
void usart_irq_priorityconfig(uint8_t irq_number,uint32_t irq_priority);
//Not implemented (empty): USART3_IRQHandler in hal_usart.c does the work
void usart_irq_handling(uint8_t pin_number);

/*
 * Other Peripheral Control APIs
 */

/*
 * Application callback
 */


#endif // STM32H743XX_USART_DRIVER_H
