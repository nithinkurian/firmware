#ifndef HAL_CLOCK_H
#define HAL_CLOCK_H

//Sets up the system clock chosen with ./build.sh CLOCK=<name> (SConstruct) and updates
//SystemCoreClock. First thing in main(): delays, SysTick and the UART baud rate depend on it.
void hal_clock_init(void);
//For the boot banner, e.g. "PLL1 400 MHz (HSI)"
const char *hal_clock_name(void);

#endif // HAL_CLOCK_H
