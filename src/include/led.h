#ifndef LED_H
#define LED_H

#include <stdint.h> 
#include <stdbool.h>

//Board LED roles, kept the same in every demo:
//  YELLOW  heartbeat: flashes while led_blink_task runs; stops if the scheduler or that task is stuck
//  BLUE    data path: short pulse for every message received from the queue
//  RED     errors only: turned on by LOG_ERR and stays on; blinks a code in fault handlers
//All three light up briefly at reset (led_lamp_test).
typedef enum
{
	YELLOW,
	BLUE,
	RED
} led_t;

void led_init();
void turn_on_led(led_t led);
void turn_off_led(led_t led);
void toggle_led(led_t led,bool * current_state);
void turn_off_all_leds(void);
void led_lamp_test(void);

#endif // LED_H
