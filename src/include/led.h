#ifndef LED_H
#define LED_H

#include <stdint.h>
#include <stdbool.h>

//Board LED roles, kept the same in every demo:
//  YELLOW  heartbeat: flashes while led_blink_task runs; stops if the scheduler or that task is stuck
//  BLUE    data path: short pulse for every message received from the queue
//  RED     errors only: turned on by LOG_ERR and stays on; blinks a code in fault handlers
//All three light up briefly at reset (led_lamp_test).
//On the PC there are no LEDs: changes are logged at debug level (LOG=dbg).
typedef enum
{
	YELLOW,
	BLUE,
	RED,
	LED_COUNT	//number of LEDs, not an LED
} led_t;

void led_init(void);
void turn_on_led(led_t led);
void turn_off_led(led_t led);
void turn_off_all_leds(void);
//All on for a moment, then all off. Busy wait: works before the scheduler and in fault handlers.
void led_lamp_test(void);

#endif // LED_H
