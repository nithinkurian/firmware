/*
 * Pin setup for the STM32H743: port clock and pin configuration. API and option values:
 * gpio_pins.h. Reading, writing and EXTI interrupts are the GPIO driver's (drv/hal_gpio.c).
 *
 * Docs: RM0433 GPIO chapter (register descriptions), RCC chapter (AHB4ENR).
 */

#include "gpio_pins.h"

void gpio_port_clock_enable(GPIO_RegDef_t *port)
{
    SET_BIT(RCC->AHB4ENR, GPIO_PORT_INDEX(port));
}

void gpio_pin_init(const GPIO_Handle_t *handle)
{
    GPIO_RegDef_t *port = handle->pGPIOx;
    const GPIO_PinConfig_t *config = &handle->gpio_pin_config;
    uint8_t pin = config->gpio_pin_number;

    gpio_port_clock_enable(port);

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

    WRITE_REG(port->MODER, 2 * pin, config->gpio_pin_mode, 0x3);
}
