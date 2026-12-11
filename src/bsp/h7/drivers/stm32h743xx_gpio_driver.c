/*
 * Register-level GPIO driver for the STM32H743: port clocks, pin configuration, read/write,
 * EXTI pin interrupts and the EXTI IRQ handlers. API and option values: stm32h743xx_gpio_driver.h.
 * Used through hal_gpio.c; nothing outside src/bsp/h7 calls it directly.
 *
 * Docs: RM0433 GPIO chapter (register descriptions), EXTI chapter (FTSR1, RTSR1, CPUIMR1,
 *       CPUPR1), SYSCFG chapter (EXTICR); PM0253 NVIC (ISER, ICER, IPR).
 */

#include "stm32h743xx_gpio_driver.h"
#include "log.h"

/*****************************GPIO APIs******************************/

/*
 * gpio_peri_clk_control()
 * Turns the AHB4 clock of one GPIO port on or off (RCC_AHB4ENR).
 * A port's registers ignore writes while its clock is off, so this comes first.
 * p_gpiox: GPIOA..GPIOK. en_or_di: ENABLE or DISABLE.
 */
void gpio_peri_clk_control(GPIO_RegDef_t *p_gpiox, uint8_t en_or_di)
{
    if(en_or_di == ENABLE)
    {
        if(p_gpiox == GPIOA)
        {
            GPIOA_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOB)
        {
            GPIOB_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOC)
        {
            GPIOC_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOD)
        {
            GPIOD_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOE)
        {
            GPIOE_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOF)
        {
            GPIOF_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOG)
        {
            GPIOG_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOH)
        {
            GPIOH_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOI)
        {
            GPIOI_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOJ)
        {
            GPIOJ_PERI_CLK_EN();
        }
        else if(p_gpiox == GPIOK)
        {
            GPIOK_PERI_CLK_EN();
        }
    }
    else
    {
        if(p_gpiox == GPIOA)
        {
            GPIOA_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOB)
        {
            GPIOB_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOC)
        {
            GPIOC_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOD)
        {
            GPIOD_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOE)
        {
            GPIOE_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOF)
        {
            GPIOF_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOG)
        {
            GPIOG_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOH)
        {
            GPIOH_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOI)
        {
            GPIOI_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOJ)
        {
            GPIOJ_PERI_CLK_DI();
        }
        else if(p_gpiox == GPIOK)
        {
            GPIOK_PERI_CLK_DI();
        }
    }
}

/*
 * Init and deinit
 */

/*
 * gpio_init()
 * Configures one pin from handle->gpio_pin_config: speed, output type, pull, alternate
 * function, then the mode. For GPIO_MODE_IT_* the pin becomes an input and its EXTI line is
 * set up: edge (FTSR1/RTSR1), port select (SYSCFG_EXTICR) and unmask (CPUIMR1). The NVIC side
 * is separate: gpio_irq_interrupt_config() and gpio_irq_priorityconfig().
 * Turns the port clock on itself.
 */
void gpio_init(GPIO_Handle_t *handle)
{
    //enable GPIO peripheral clock
    gpio_peri_clk_control(handle->pGPIOx, ENABLE);

    //Output type, speed, pull and alternate function are set before MODER: the pin starts
    //driving as soon as MODER selects output/AF, so it must already have its final setup.
    //Otherwise an AF pin briefly runs on AF0, which can glitch a line such as UART TX.
    if((handle->gpio_pin_config.gpio_pin_mode == GPIO_MODE_OUT)||
        (handle->gpio_pin_config.gpio_pin_mode == GPIO_MODE_ALTFN))
    {

        //configure speed
        WRITE_REG(handle->pGPIOx->OSPEEDR,2*handle->gpio_pin_config.gpio_pin_number,handle->gpio_pin_config.gpio_pin_speed,0x3);


        //output type
        SET_BITS(handle->pGPIOx->OTYPE,handle->gpio_pin_config.gpio_pin_number,handle->gpio_pin_config.gpio_pin_op_type,0x1);
    }

    //configure pull up pull down settings
    WRITE_REG(handle->pGPIOx->PUPDR,2*handle->gpio_pin_config.gpio_pin_number,handle->gpio_pin_config.gpio_pin_pupd_control,0x3);

    //alternate function mode, AFRL/AFRH: 4 bits per pin (AF0..AF15)
    if(handle->gpio_pin_config.gpio_pin_mode == GPIO_MODE_ALTFN)
    { 
        uint8_t index,offset;
        index = handle->gpio_pin_config.gpio_pin_number/8;
        offset = 4 * (handle->gpio_pin_config.gpio_pin_number%8);
        WRITE_REG(handle->pGPIOx->AFR[index],offset,handle->gpio_pin_config.gpio_pin_alt_fun_mode,0xF);
    }

    //configure mode
    if(handle->gpio_pin_config.gpio_pin_mode <= GPIO_MODE_ANALOG)
    {
        //Non interrupt modes
        WRITE_REG(handle->pGPIOx->MODER,2*handle->gpio_pin_config.gpio_pin_number,handle->gpio_pin_config.gpio_pin_mode,0x3);
    }
    else
    {

        //Non interrupt modes
        WRITE_REG(handle->pGPIOx->MODER,2*handle->gpio_pin_config.gpio_pin_number,GPIO_MODE_IN,0x3);

        //Interrupt modes
        if(handle->gpio_pin_config.gpio_pin_mode == GPIO_MODE_IT_FT)
        {
            //configure the FTSR
            SET_BIT(EXTI->FTSR1,handle->gpio_pin_config.gpio_pin_number);
            //clear the RTSR
            CLEAR_BIT(EXTI->RTSR1,handle->gpio_pin_config.gpio_pin_number);
        }
        else if(handle->gpio_pin_config.gpio_pin_mode == GPIO_MODE_IT_RT)
        {
            //clear the FTSR
            CLEAR_BIT(EXTI->FTSR1,handle->gpio_pin_config.gpio_pin_number);
            //configure the RTSR
            SET_BIT(EXTI->RTSR1,handle->gpio_pin_config.gpio_pin_number);
        }
        else if(handle->gpio_pin_config.gpio_pin_mode == GPIO_MODE_IT_RFT)
        {
            //configure the FTSR
            SET_BIT(EXTI->FTSR1,handle->gpio_pin_config.gpio_pin_number);
            //configure the RTSR
            SET_BIT(EXTI->RTSR1,handle->gpio_pin_config.gpio_pin_number);
        }
        //configure GPIO port in SYSCFG_EXTICR
        SYSCFG_PERI_CLK_EN();
        uint8_t index,offset,port_code;
        index = handle->gpio_pin_config.gpio_pin_number/4;
        offset = (handle->gpio_pin_config.gpio_pin_number%4)*4;
        port_code = GPIO_BASEADDR_T0_CODE(handle->pGPIOx);
        WRITE_REG(SYSCFG->EXTICR[index],offset,port_code,0xF);

        //configure interrupt mask register
        SET_BIT(EXTI->CPUIMR1,handle->gpio_pin_config.gpio_pin_number);
    }

}

/*
 * gpio_deinit()
 * Puts every register of a port back to its reset value, through the port's reset bit in
 * RCC_AHB4RSTR (set then clear).
 */
void gpio_deinit(GPIO_RegDef_t *p_gpiox)
{    
    if(p_gpiox == GPIOA)
    {
        GPIOA_REG_RESET();
    }
    else if(p_gpiox == GPIOB)
    {
        GPIOB_REG_RESET();
    }
    else if(p_gpiox == GPIOC)
    {
        GPIOC_REG_RESET();
    }
    else if(p_gpiox == GPIOD)
    {
        GPIOD_REG_RESET();
    }
    else if(p_gpiox == GPIOE)
    {
        GPIOE_REG_RESET();
    }
    else if(p_gpiox == GPIOF)
    {
        GPIOF_REG_RESET();
    }
    else if(p_gpiox == GPIOG)
    {
        GPIOG_REG_RESET();
    }
    else if(p_gpiox == GPIOH)
    {
        GPIOH_REG_RESET();
    }
    else if(p_gpiox == GPIOI)
    {
        GPIOI_REG_RESET();
    }
    else if(p_gpiox == GPIOJ)
    {
        GPIOJ_REG_RESET();
    }
    else if(p_gpiox == GPIOK)
    {
        GPIOK_REG_RESET();
    }
}

/*
 * read write
 */

/*
 * gpio_pin_read()
 * Input level of one pin from IDR: 1 = high, 0 = low.
 */
uint8_t gpio_pin_read(GPIO_RegDef_t *p_gpiox,uint8_t pin_number)
{
    uint8_t value;
    value = (uint8_t) ((p_gpiox->IDR >> pin_number) & 0x00000001);
    return value;
}

/*
 * gpio_port_read()
 * All 16 input levels of a port (IDR), bit n = pin n.
 */
uint16_t gpio_port_read(GPIO_RegDef_t *p_gpiox)
{
    uint16_t value;
    value = (uint16_t) (p_gpiox->IDR);
    return value;
}

/*
 * gpio_pin_write()
 * Drives one output pin high (GPIO_PIN_SET) or low (GPIO_PIN_RESET) through BSRR.
 * BSRR sets or clears just that pin in one write, so it is safe against an interrupt changing
 * another pin of the same port (a read-modify-write of ODR is not).
 */
void gpio_pin_write(GPIO_RegDef_t *p_gpiox,uint8_t pin_number,uint8_t pin_value)
{
    if(pin_value == GPIO_PIN_SET)
    {
        p_gpiox->BSRR = (1 << pin_number);
        //SET_BIT(p_gpiox->ODR,pin_number);
    }
    else
    {
        p_gpiox->BSRR = (1 << (pin_number+16));
        //CLEAR_BIT(p_gpiox->ODR,pin_number);
    }
}

/*
 * gpio_port_write()
 * Writes all 16 outputs of a port at once (ODR).
 */
void gpio_port_write(GPIO_RegDef_t *p_gpiox,uint16_t port_value)
{
    p_gpiox->ODR = port_value;
}

/*
 * gpio_pin_toggle()
 * Inverts one output pin. Read-modify-write of ODR: not atomic, so don't use it on a port
 * whose other pins an interrupt also changes.
 */
void gpio_pin_toggle(GPIO_RegDef_t *p_gpiox,uint8_t pin_number)
{
    p_gpiox->ODR ^= (1 << pin_number );
}

/*
 * interrupt
 */

/*
 * gpio_irq_interrupt_config()
 * Enables or disables an interrupt in the NVIC (ISER/ICER). irq_number is the position in
 * the vector table after the 16 system exceptions (IRQ_NO_* in stm32h743xx.h), not a pin.
 */
void gpio_irq_interrupt_config(uint8_t irq_number,uint8_t en_or_di)
{
    if(en_or_di == ENABLE)
    {
        //ISER/ICER are write-1-to-act: a plain write, because reading ICER returns every enabled
        //interrupt and a read-modify-write would disable all of them
        NVIC->ISER[irq_number/32] = 1U << (irq_number%32);
    }
    else
    {
        NVIC->ICER[irq_number/32] = 1U << (irq_number%32);
    }
}

/*
 * gpio_irq_priorityconfig()
 * Sets an interrupt's NVIC priority. The STM32H7 implements the top 4 bits of each 8-bit
 * priority field (NO_PR_BITS_IMPLEMENTED), so irq_priority is 0 (most urgent) to 15.
 */
void gpio_irq_priorityconfig(uint8_t irq_number,uint32_t irq_priority)
{    
    //Set priority
    //One byte per IRQ (NVIC_IPRn viewed as bytes); only its top NO_PR_BITS_IMPLEMENTED bits exist
    NVIC->IP[irq_number] = (uint8_t)((irq_priority & 0xFU) << (8 - NO_PR_BITS_IMPLEMENTED));
}

/*
 * gpio_irq_handling()
 * Clears the EXTI pending flag of one line, so the interrupt doesn't fire again at once.
 * Call it from the EXTIx_IRQHandler; pin_number is the EXTI line (= pin number).
 */
void gpio_irq_handling(uint8_t pin_number)
{
    //Write-1-to-clear: a plain write. SET_BIT (|=) would write back every pending bit it read
    //and clear the other lines' interrupts too.
    if(EXTI->CPUPR1 & (1U << pin_number))
    {
        EXTI->CPUPR1 = 1U << pin_number;
    }
}



void EXTI0_IRQHandler(void)
{
    gpio_irq_handling(0);
}

void EXTI1_IRQHandler(void)
{
    gpio_irq_handling(1);
}

void EXTI2_IRQHandler(void)
{
    gpio_irq_handling(2);
}

void EXTI3_IRQHandler(void)
{
    gpio_irq_handling(3);
}

void EXTI4_IRQHandler (void)
{
    gpio_irq_handling(4);
}

//Lines 5-9 and 10-15 share one interrupt each, so the handler finds out which lines fired from
//the pending register and clears each of them (an uncleared line would re-enter at once, forever)
static void exti_handle_lines(uint8_t first, uint8_t last)
{
    uint32_t pending = EXTI->CPUPR1;
    for(uint8_t line = first; line <= last; line++)
    {
        if(pending & (1U << line))
        {
            LOG_DBG("exti", "line %u", (unsigned)line);
            gpio_irq_handling(line);
        }
    }
}

void EXTI9_5_IRQHandler(void)
{
    exti_handle_lines(5, 9);
}

//Line 13 is the user button B1 (PC13), see hal_gpio.c
void EXTI15_10_IRQHandler(void)
{
    exti_handle_lines(10, 15);
}
