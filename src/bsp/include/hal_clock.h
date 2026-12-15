#ifndef HAL_CLOCK_H
#define HAL_CLOCK_H

/*
 * System clock setup. Implemented in src/bsp/h7/hal_clock.c (HSI 64 MHz or PLL 400 MHz, chosen
 * with CLOCK=) and src/bsp/pc/hal_clock.c (nothing to do).
 *
 * Docs: header of src/bsp/h7/hal_clock.c (the clock tree); RM0433 RCC chapter (PLL, prescalers),
 *       PWR chapter (voltage scaling), FLASH chapter (wait states); Datasheet (maximum frequencies).
 */

//Sets up the system clock chosen with ./build.sh CLOCK=<name> (SConstruct) and updates
//SystemCoreClock. First thing in main(): delays, SysTick and the UART baud rate depend on it.
void hal_clock_init(void);
//For the boot banner, e.g. "PLL1 400 MHz (HSI)"
const char *hal_clock_name(void);
//HSI48 on + USB kernel mux (board); no-op on PC. Used by USB CDC (CN13 / TinyUSB).
void hal_clock_usb48_enable(void);

#endif // HAL_CLOCK_H
