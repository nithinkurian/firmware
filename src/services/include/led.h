#ifndef LED_H
#define LED_H

/*
 * The board's three user LEDs, by role rather than by pin. Implemented in src/services/led.c on
 * top of hal_gpio.h, so the same calls work on the board and on the PC.
 *
 * Docs: docs/guides/console.md "LEDs"; src/walkthrough.md "7. When something goes wrong"; UM1974 "LEDs".
 */

#include <stdint.h>
#include <stdbool.h>

//Board LED roles, kept the same in every demo:
//  YELLOW  heartbeat: flashes while led_blink_task runs; stops if the scheduler or that task is stuck
//  BLUE    data path: short pulse for every message received from the queue
//  RED     errors only: turned on by LOG_ERR and stays on; blinks a code in fault handlers
//All three light up briefly at reset (led_lamp_test).
//On the PC there are no LEDs: changes are logged at debug level (hidden with LOG=inf).
typedef enum
{
	YELLOW,
	BLUE,
	RED,
	LED_COUNT	//number of LEDs, not an LED
} led_t;

//Initializes and starts the GPIO driver with the board pin table in led.c: LED pins (all off) and
//the user button (presses are logged at debug level). Call once at startup; LED calls before it
//do nothing. false if the driver failed.
bool led_init(void);
//Switch one LED; values outside led_t are ignored. Safe from tasks, main() and fault handlers.
void turn_on_led(led_t led);
void turn_off_led(led_t led);
void turn_off_all_leds(void);
//All on for a moment, then all off. Busy wait: works before the scheduler and in fault handlers.
void led_lamp_test(void);

#endif // LED_H
