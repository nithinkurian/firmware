/*
 * Low-level GPIO and EXTI helpers for the STM32H743: port clocks, pin configuration, pin
 * read/write, EXTI lines. API and option values: ll_gpio.h. The EXTI interrupt handlers are in
 * hal_gpio.c, which knows which pin each line belongs to.
 *
 * Docs: RM0433 GPIO chapter (register descriptions), EXTI chapter (FTSR1, RTSR1, CPUIMR1,
 *       CPUPR1), SYSCFG chapter (EXTICR), RCC chapter (AHB4ENR).
 */

#include "ll_gpio.h"

void ll_gpio_clock_enable(GPIO_RegDef_t *port)
{
    SET_BIT(RCC->AHB4ENR, GPIO_PORT_INDEX(port));
}

/*
 * Speed, output type, pull and alternate function first, then the mode. For GPIO_MODE_IT_* the
 * pin becomes an input and its EXTI line is set up: edge (FTSR1/RTSR1), port select
 * (SYSCFG_EXTICR) and unmask (CPUIMR1).
 */
void ll_gpio_init(const GPIO_Handle_t *handle)
{
    GPIO_RegDef_t *port = handle->pGPIOx;
    const GPIO_PinConfig_t *config = &handle->gpio_pin_config;
    uint8_t pin = config->gpio_pin_number;

    ll_gpio_clock_enable(port);

    //Output type, speed, pull and alternate function are set before MODER: the pin starts
    //driving as soon as MODER selects output/AF, so it must already have its final setup.
    //Otherwise an AF pin briefly runs on AF0, which can glitch a line such as UART TX.
    if((config->gpio_pin_mode == GPIO_MODE_OUT) || (config->gpio_pin_mode == GPIO_MODE_ALTFN))
    {
        WRITE_REG(port->OSPEEDR, 2 * pin, config->gpio_pin_speed, 0x3);
        WRITE_REG(port->OTYPE, pin, config->gpio_pin_op_type, 0x1);
    }

    WRITE_REG(port->PUPDR, 2 * pin, config->gpio_pin_pupd_control, 0x3);

    //AFRL/AFRH: 4 bits per pin (AF0..AF15)
    if(config->gpio_pin_mode == GPIO_MODE_ALTFN)
    {
        WRITE_REG(port->AFR[pin / 8], 4 * (pin % 8), config->gpio_pin_alt_fun_mode, 0xF);
    }

    if(config->gpio_pin_mode <= GPIO_MODE_ANALOG)
    {
        WRITE_REG(port->MODER, 2 * pin, config->gpio_pin_mode, 0x3);
        return;
    }

    WRITE_REG(port->MODER, 2 * pin, GPIO_MODE_IN, 0x3);
    bool falling = (config->gpio_pin_mode == GPIO_MODE_IT_FT) || (config->gpio_pin_mode == GPIO_MODE_IT_RFT);
    bool rising  = (config->gpio_pin_mode == GPIO_MODE_IT_RT) || (config->gpio_pin_mode == GPIO_MODE_IT_RFT);
    WRITE_REG(EXTI->FTSR1, pin, falling ? 1U : 0U, 0x1);
    WRITE_REG(EXTI->RTSR1, pin, rising ? 1U : 0U, 0x1);

    //Route this port's pin to the EXTI line: 4 bits per line in SYSCFG_EXTICR1..4
    SYSCFG_PERI_CLK_EN();
    WRITE_REG(SYSCFG->EXTICR[pin / 4], 4 * (pin % 4), GPIO_PORT_INDEX(port), 0xF);

    SET_BIT(EXTI->CPUIMR1, pin);
}

bool ll_gpio_pin_read(GPIO_RegDef_t *port, uint8_t pin)
{
    return ((port->IDR >> pin) & 1U) != 0U;
}

//BSRR sets or clears just that pin in one write, so it is safe against an interrupt changing
//another pin of the same port (a read-modify-write of ODR is not)
void ll_gpio_pin_write(GPIO_RegDef_t *port, uint8_t pin, bool high)
{
    port->BSRR = high ? (1U << pin) : (1U << (pin + 16U));
}

void ll_exti_disable(uint8_t line)
{
    CLEAR_BIT(EXTI->CPUIMR1, line);
    CLEAR_BIT(EXTI->FTSR1, line);
    CLEAR_BIT(EXTI->RTSR1, line);
}

uint32_t ll_exti_pending(void)
{
    return EXTI->CPUPR1;
}

//Write-1-to-clear: a plain write. SET_BIT (|=) would write back every pending bit it read
//and clear the other lines' interrupts too.
void ll_exti_clear(uint8_t line)
{
    EXTI->CPUPR1 = 1U << line;
}

uint8_t ll_exti_irq_number(uint8_t line)
{
    if(line <= 4U)
    {
        return (uint8_t)(IRQ_NO_EXTI0 + line);
    }
    return (line <= 9U) ? IRQ_NO_EXTI9_5 : IRQ_NO_EXTI15_10;
}
