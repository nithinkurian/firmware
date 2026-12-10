#include <stdint.h>
#include <inttypes.h>
#include "hal_cpu.h"
#include "led.h"
#include "serial.h"
#include "log.h"
#include "hal_board.h"
#include "hal_processor_faults.h"
#include "hal_processor_faults_test.h" //just for testing
#include "rtos.h"
#include <string.h>
#include "hal_clock_measurement_test.h" //just for testing

/*
 * Demo application, the same on every RTOS backend (src/os/include/rtos.h):
 *
 *   software timer (every TIMER_PERIOD_MS) --"Welcome to queue"--> data queue
 *   queue_receive_task   reads the string, pulses BLUE, notifies notification_task (DATA_RECEIVED)
 *   notification_task    logs each notification, gives the semaphore twice on DATA_RECEIVED
 *   led_blink_task       YELLOW heartbeat; each semaphore take adds a long blink (LED_BLINK_ON/OFF)
 *
 * LED roles are described in led.h; RED is driven by LOG_ERR and the fault handlers.
 */

//notification bits sent to notification_task
#define LED_BLINK_ON    	0x01
#define LED_BLINK_OFF   	0x02
#define DATA_RECEIVED		0x04

#define LED_BLINK_TIME_MS 	500
#define HEARTBEAT_PERIOD_MS	1000
#define HEARTBEAT_FLASH_MS	50
#define DATA_PULSE_MS		100
#define TIMER_PERIOD_MS 	5000
#define RECEIVE_TIMEOUT_MS	20000
//Each log_write needs ~0.5-1 KB of stack (line buffer, vsnprintf, _write); exception frames come on top
#define TASK_STACK_BYTES	2048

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
	led_lamp_test();

	//Initialize USART
	serial_init();

	//Boot banner: what is running (board, RTOS, build ID for './build.sh decode', git revision)
	//and why it started; an unexpected watchdog or brown-out reset shows up here
	LOG_INF("boot", "%s %s build=%08"PRIx32" git=%s (%s %s)", hal_board_name(), get_rtos_name(),
			hal_build_id(), GIT_REV, __DATE__, __TIME__);
	LOG_INF("boot", "reset cause: %s", hal_reset_cause());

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

	led_blink_task_handle     = create_task(led_blink_task,TASK_STACK_BYTES, 2);
	notification_task_handle  = create_task(notification_task,TASK_STACK_BYTES, 2);
	queue_receive_task_handle = create_task(queue_receive_task,TASK_STACK_BYTES, 2);
	data_queue_handle = create_queue(80,sizeof(char));
	blink_semaphore_handle = create_counting_semaphore(5,0);
	run_scheduler();

}

//Runs in the timer manager task: sends the string one char at a time, including the '\0'
void timer_callback( timerhandle_t timer_handle )
{
	uint8_t index = 0;
	char data[] = "Welcome to queue";
	LOG_INF("timer", "sending \"%s\" (%u bytes)", data, (unsigned)strlen(data));
	do
	{
		if(!send_to_queue(data_queue_handle,&data[index], 0))
		{
			LOG_ERR("timer", "data queue full at index %u", (unsigned)index);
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
		LOG_INF("fpu", "%s ok %"PRIu32, name, (uint32_t)actual);
	}
	else
	{
		LOG_ERR("fpu", "%s MISMATCH expected %"PRIu32" got %"PRIu32, name, (uint32_t)expected, (uint32_t)actual);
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

	LOG_INF("blink", "started");
	create_and_start_software_timer(TIMER_PERIOD_MS,true,timer_callback);
	while(1)
	{
		//No semaphore within a heartbeat period: short flash. Each give from notification_task
		//adds one long blink instead, so a received message shows as two long blinks.
		if(take_semaphore(blink_semaphore_handle,HEARTBEAT_PERIOD_MS))
		{
#if defined(DEMO_FPU_TASKS)
			fpu_demo_step("blink",&fpu_count,0);
#endif
			turn_on_led(YELLOW);
			notify_task_setbit(notification_task_handle,LED_BLINK_ON);
			rtos_delay_ms(LED_BLINK_TIME_MS);
			turn_off_led(YELLOW);
			notify_task_setbit(notification_task_handle,LED_BLINK_OFF);
			rtos_delay_ms(LED_BLINK_TIME_MS);
		}
		else
		{
			turn_on_led(YELLOW);
			rtos_delay_ms(HEARTBEAT_FLASH_MS);
			turn_off_led(YELLOW);
		}
	}
}

//Collects chars from the data queue until '\0', then reports the string
void queue_receive_task(void* parameters)
{

	char data[80];
	LOG_INF("rx", "started");
	while(1)
	{
		memset(data,0,sizeof(data));
		uint8_t index = 0;
		while(1)
		{
			if(!receive_from_queue(data_queue_handle,&data[index], RECEIVE_TIMEOUT_MS))
			{
				LOG_WRN("rx", "nothing received for %d ms", RECEIVE_TIMEOUT_MS);
				break;
			}
			if(data[index]=='\0')
			{
				LOG_INF("rx", "got \"%s\" (%u bytes)", data, (unsigned)index);
				notify_task_setbit(notification_task_handle,DATA_RECEIVED);
				turn_on_led(BLUE);
				rtos_delay_ms(DATA_PULSE_MS);
				turn_off_led(BLUE);
				break;
			}
			index++;
		}
	}
	
}


void notification_task(void* parameters)
{
	LOG_INF("notify", "started");
#if defined(DEMO_FPU_TASKS)
	uint32_t fpu_count = 0;
#endif
	for( ;; )
	{
		uint32_t notification_value = 0;
		if(!notify_task_wait(RECEIVE_TIMEOUT_MS,&notification_value))
		{
			LOG_WRN("notify", "no notification for %d ms", RECEIVE_TIMEOUT_MS);
			continue;
		}
#if defined(DEMO_FPU_TASKS)
		fpu_demo_step("notify",&fpu_count,1000);
#endif
		LOG_DBG("notify", "value 0x%08"PRIx32, notification_value);
		if( ( notification_value & LED_BLINK_ON ) != 0 )
		{
			LOG_INF("notify", "LED_BLINK_ON");
		}
		if( ( notification_value & LED_BLINK_OFF ) != 0 )
		{
			LOG_INF("notify", "LED_BLINK_OFF");
		}
		if( ( notification_value & DATA_RECEIVED ) != 0 )
		{
			LOG_INF("notify", "DATA_RECEIVED, giving the blink semaphore twice");
			give_semaphore(blink_semaphore_handle);
			give_semaphore(blink_semaphore_handle);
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
