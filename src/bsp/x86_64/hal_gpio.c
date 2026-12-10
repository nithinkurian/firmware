
#include "hal_gpio.h"
#include <stdio.h>
#include "print_colour.h"


void hal_gpio_set_pin(uint8_t port_number,uint16_t value)
{
	switch(value)
	{		
		case 0:
			printf(BOLD_YELLOW"YELLOW ON\r\n");
			break;
		case 7:
			printf(BOLD_BLUE"BLUE ON\r\n");
			break;
		case 14:
			printf(BOLD_RED"RED ON\r\n");
			break;
	}
}

void hal_gpio_clear_pin(uint8_t port_number,uint16_t value)
{
	switch(value)
	{		
		case 0:
			printf(YELLOW_COLOUR"YELLOW OFF\r\n");
			break;
		case 7:
			printf(BLUE_COLOUR"BLUE OFF\r\n");
			break;
		case 14:
			printf(RED_COLOUR"RED OFF\r\n");
			break;
	}
}

void hal_gpio_init(void)
{
	//empty
}
