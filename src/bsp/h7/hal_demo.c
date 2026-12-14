/*
 * Board experiments for the DEMO=<name> builds, see src/app/demo.c: deliberate faults
 * (undefined instruction, invalid state, divide by zero), the MCO2 clock output, and the FPU
 * register check. Interface: hal_demo.h.
 *
 * Docs: docs/guides/demos.md; src/bsp/h7/startup/startup.md "Faults"; ARMv7-M ARM (UsageFault
 *       causes); RM0433 RCC (MCO2); Datasheet (PC9 alternate functions).
 */

#include "hal_demo.h"
#include "rtos.h"
#include <stdint.h>
#include "stm32h743xx.h"
#include "gpio_pins.h"

//A free word in DTCM, below the task stacks (they are carved down from the top of DTCM)
#define DEMO_CODE_ADDRESS	0x20010000U

//0xFFFFFFFF is not a valid Thumb instruction: the jump runs into an undefined instruction UsageFault
bool hal_demo_fault_undefined_instruction(void)
{
	uint32_t *code = (uint32_t *)DEMO_CODE_ADDRESS;
	*code = 0xFFFFFFFF;
	void (*jump)(void) = (void (*)(void))(DEMO_CODE_ADDRESS | 1U);	//bit 0 set: Thumb
	jump();
	return true;
}

//Bit 0 clear in a branch target means "switch to ARM state", which Cortex-M doesn't have:
//INVSTATE UsageFault on the jump itself
bool hal_demo_fault_invalid_state(void)
{
	uint32_t *code = (uint32_t *)DEMO_CODE_ADDRESS;
	*code = 0xFFFFFFFF;
	void (*jump)(void) = (void (*)(void))DEMO_CODE_ADDRESS;
	jump();
	return true;
}

//Faults only because enable_processor_faults() sets CCR.DIV_0_TRP; otherwise the result is 0.
//volatile keeps the compiler from folding or removing the division.
bool hal_demo_fault_divide_by_zero(void)
{
	volatile int divisor = 0;
	// Intentional UsageFault demo (DIV_0_TRP); not a real bug
	// cppcheck-suppress zerodiv
	volatile int result = 10 / divisor;
	(void)result;
	return true;
}

//Switches SYSCLK to HSE first if you want to measure that instead of HSI
static void switch_to_hse(void) __attribute__((unused));
static void switch_to_hse(void)
{
	SET_BIT(RCC->CR,16);				//HSEON
	while(!(READ_BIT(RCC->CR,17)));		//HSERDY
	WRITE_REG(RCC->CFGR,0,0x2,0x7);		//SW = HSE
}

//SYSCLK / 8 on PC9. The pin's alternate function is set last, so it only starts toggling once the
//divider is in place.
bool hal_demo_mco2_output(void)
{
	CLEAR_BITS(RCC->CFGR,29,0x7);		//MCO2SEL = 0: system clock
	WRITE_REG(RCC->CFGR,25,0x8,0xF);	//MCO2PRE = 8: divide by 8

	//PC9 (CN8 pin 4) in alternate function 0 = MCO2, very high speed: 8 MHz with HSI, 50 MHz with PLL400
	GPIO_Handle_t mco2 = {
		.pGPIOx = GPIOC,
		.gpio_pin_config = {
			.gpio_pin_number = 9,
			.gpio_pin_mode = GPIO_MODE_ALTFN,
			.gpio_pin_speed = GPIO_OP_SPEED_HIGH,
			.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD,
			.gpio_pin_op_type = GPIO_OP_TYPE_PP,
			.gpio_pin_alt_fun_mode = 0,	//MCO2
		},
	};
	gpio_pin_init(&mco2);
	return true;
}

//S16 is callee-saved, so nothing in this task changes it across the delay; only a wrong
//context switch (S16-S31 not saved and restored by PendSV) can
bool hal_demo_fpu_check(float value)
{
	float actual;
	__asm volatile("vmov.f32 s16, %0" : : "t"(value) : "s16");
	rtos_delay_ms(1);
	__asm volatile("vmov.f32 %0, s16" : "=t"(actual));
	return actual == value;
}
