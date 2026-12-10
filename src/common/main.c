#include <stdint.h>
#include <inttypes.h>
#include "hal_cpu.h"
#include "led.h"
#include "serial.h"
#include <stdio.h>
#include "print_colour.h"
#include "hal_processor_faults.h"
#include "hal_processor_faults_test.h" //just for testing
#include "rtos.h"
#include <string.h>
#include "hal_clock_measurement_test.h" //just for testing

/*
 * Demo application, the same on every RTOS backend (src/os/include/rtos.h):
 *
 *   software timer (every TIMER_PERIOD_MS) --"Welcome to queue"--> data queue
 *   queue_receive_task   reads the string, notifies notification_task (DATA_RECEIVED)
 *   notification_task    toggles LEDs on each notification, gives the semaphore twice on DATA_RECEIVED
 *   led_blink_task       waits on the semaphore, blinks the yellow LED, notifies LED_BLINK_ON/OFF
 */

//notification bits sent to notification_task
#define LED_BLINK_ON    	0x01
#define LED_BLINK_OFF   	0x02
#define DATA_RECEIVED		0x04

#define LED_BLINK_TIME_MS 	500
#define TIMER_PERIOD_MS 	10000

//Semi hosting init function
extern void initialise_monitor_handles(void);

taskhandle_t led_blink_task_handle;
taskhandle_t notification_task_handle;
taskhandle_t queue_receive_task_handle;
queuehandle_t data_queue_handle;
semaphore_handle_t blink_semaphore_handle;

void led_blink_task(void* parameters);
void queue_receive_task(void* parameters);
void notification_task(void* parameters);

void timer_callback( timerhandle_t timer_handle );


int main(void)
{
	//Semi hosting init function
	initialise_monitor_handles();

	//enabling processor faults
	enable_processor_faults();

	//Initialize LED
	led_init();

	//Initialize USART
	serial_init();

	//Serial terminals need CR LF to start a new line; nothing translates line endings, so every string has them
	uint8_t msg[] = "Serial Init...\r\n";
	serial_transmit(msg,strlen((char *)msg));
	printf(BOLD_DARK_GRAY"%"PRIu32": Initialized\r\n",get_rtos_tick_count());
	printf("%"PRIu32": %s Initializing\r\n",get_rtos_tick_count(),get_rtos_name());

	//select with: ./build.sh DEMO=<name>, see SConstruct for the list
#if defined(DEMO_FAULT_UNDEFINED_INSTRUCTION)
	generate_undefined_instruction_usagefault();
#elif defined(DEMO_FAULT_INVALID_STATE)
	generate_invalid_state_usagefault();
#elif defined(DEMO_FAULT_DIVIDE_BY_ZERO)
	generate_divide_by_zero_usagefault();
#elif defined(DEMO_MCO2_OUTPUT)
	mco2_output();
#endif

	//stack size 760: bytes on the custom RTOS, words on FreeRTOS (see docs/notes/custom_rtos.md)
	led_blink_task_handle     = create_task(led_blink_task,760, 2);
	notification_task_handle  = create_task(notification_task,760, 2);
	queue_receive_task_handle = create_task(queue_receive_task,760, 2);
	data_queue_handle = create_queue(80,sizeof(char));
	blink_semaphore_handle = create_counting_semaphore(5,0);
	run_scheduler();

}

//Runs in the timer manager task: sends the string one char at a time, including the '\0'
void timer_callback( timerhandle_t timer_handle )
{
	uint8_t index = 0;
	char data[] = "Welcome to queue";
	printf(BOLD_PURPLE"%"PRIu32": Timer : Sending Data, length %u : %s \r\n",get_rtos_tick_count(),(unsigned)strlen(data),data);
	do
	{
		if(!send_to_queue(data_queue_handle,&data[index], 0))
		{
			printf(BOLD_PURPLE"%"PRIu32": Sending to data queue failed @ index: %d\r\n",get_rtos_tick_count(),index);
			break;
		}
	}		
	while(data[index++]!='\0');
}

#if defined(DEMO_FPU_TASKS)
//Holds a value in S16 (callee-saved, so only a context switch can change it) across a delay.
//Two tasks do this with different values; a wrong FPU context switch shows up as a mismatch or a fault.
static void fpu_demo_step(const char *name, uint32_t *count, uint32_t offset)
{
	(*count)++;
#if defined(X86_64)
	(void)name; (void)offset;
#else
	float expected = (float)(*count + offset);
	float actual;
	__asm volatile("vmov.f32 s16, %0" : : "t"(expected) : "s16");
	rtos_delay_ms(1);
	__asm volatile("vmov.f32 %0, s16" : "=t"(actual));
	if(actual == expected)
	{
		printf(BOLD_GREEN"%"PRIu32": FPU %s ok %"PRIu32"\r\n",get_rtos_tick_count(),name,(uint32_t)actual);
	}
	else
	{
		printf(BOLD_RED"%"PRIu32": FPU %s MISMATCH expected %"PRIu32" got %"PRIu32"\r\n",get_rtos_tick_count(),name,(uint32_t)expected,(uint32_t)actual);
	}
#endif
}
#endif

void led_blink_task(void* parameters)
{
#if defined(DEMO_FAULT_DIVIDE_BY_ZERO_IN_TASK)
	generate_divide_by_zero_usagefault();
#endif
#if defined(DEMO_FPU_TASKS)
	uint32_t fpu_count = 0;
#endif

	create_and_start_software_timer(TIMER_PERIOD_MS,true,timer_callback);
	while(1)
	{
		if(take_semaphore(blink_semaphore_handle,TIMER_PERIOD_MS*10))
		{
#if defined(DEMO_FPU_TASKS)
			fpu_demo_step("led_blink",&fpu_count,0);
#endif
			turn_on_led(YELLOW);
			notify_task_setbit(notification_task_handle,LED_BLINK_ON);
			rtos_delay_ms(LED_BLINK_TIME_MS);
			turn_off_led(YELLOW);
			notify_task_setbit(notification_task_handle,LED_BLINK_OFF);
			rtos_delay_ms(LED_BLINK_TIME_MS);
		}
		
	}
}

//Collects chars from the data queue until '\0', then reports the string
void queue_receive_task(void* parameters)
{

	char data[80];
	while(1)
	{
		memset(data,0,sizeof(data));
		uint8_t index = 0;
		while(1)
		{
			if(!receive_from_queue(data_queue_handle,&data[index], 20000))
			{
				data[index++]='\0';
				break;
			}
			if(data[index]=='\0')
			{
				printf(BOLD_TEAL"%"PRIu32": Received data length %d : %s \r\n",get_rtos_tick_count(),index,data);
				notify_task_setbit(notification_task_handle,DATA_RECEIVED);
				break;
			}
			index++;
		}
	}
	
}


void notification_task(void* parameters)
{
	bool red_state = false, blue_state = false;
	printf(TEAL_COLOUR"%"PRIu32": notification_task\r\n",get_rtos_tick_count());
#if defined(DEMO_FPU_TASKS)
	uint32_t fpu_count = 0;
#endif
   for( ;; )
   {
      uint32_t notification_value = 0;
      if(notify_task_wait(20000,&notification_value))
      {
#if defined(DEMO_FPU_TASKS)
      	fpu_demo_step("notify",&fpu_count,1000);
#endif

			
      	//printf("%x \r\n",notification_value);
      	/* A notification was received. See which bits were set. */
         if( ( notification_value & LED_BLINK_ON ) != 0 )
         {
         	toggle_led(RED,&red_state);
            printf(BOLD_YELLOW"%"PRIu32": Notification : LED_BLINK_ON\r\n",get_rtos_tick_count());
         }
         
         /* A notification was received. See which bits were set. */
         if( ( notification_value & LED_BLINK_OFF ) != 0 )
         {
         	toggle_led(RED,&red_state);
            printf(YELLOW_COLOUR"%"PRIu32": Notification : LED_BLINK_OFF\r\n",get_rtos_tick_count());
         }

      	/* A notification was received. See which bits were set. */
         if( ( notification_value & DATA_RECEIVED ) != 0 )
         {
         	toggle_led(BLUE,&blue_state);
            printf(BOLD_BLUE"%"PRIu32": Notification : DATA_RECEIVED\r\n",get_rtos_tick_count());
            give_semaphore(blink_semaphore_handle);
            give_semaphore(blink_semaphore_handle);
         }
         
      }
      else
      {
      	printf(TEAL_COLOUR"%"PRIu32" no notification\r\n",get_rtos_tick_count());
      }
   }
}

/**
 * @brief  This function is executed in case of error occurrence.
 * @retval None
 */
void Error_Handler(void)
{
	/* USER CODE BEGIN Error_Handler_Debug */
	/* User can add his own implementation to report the HAL error return state */
	__disable_irq();
	while (1) {
	}
	/* USER CODE END Error_Handler_Debug */
}
