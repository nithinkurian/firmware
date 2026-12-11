#ifndef LOG_OUTPUT_H
#define LOG_OUTPUT_H

/*
 * Where log lines and printf go, chosen at build time with LOG_OUT=uart|semi|swo:
 *
 *   uart  hal_usart_console  USART3 to the ST-LINK virtual COM port   ./build.sh uart
 *   semi  hal_semihosting    through the debugger, OpenOCD prints it  ./build.sh semi <target>
 *   swo   hal_swo            ITM port 0 on the SWO pin, ST-LINK reads ./build.sh swo <target>
 *
 * All three are drivers (driver.h), so this file only picks one and starts it. On the PC all
 * three write to stdout.
 *
 *   log_write (log.c) ----\
 *                          >-- log_output_write --> driver_write(LOG_OUT driver)
 *   printf -> _write -----/   (syscalls.c on the board)
 *
 * Implemented in src/services/log_output.c.
 *
 * Docs: docs/guides/logs.md; docs/design/drivers.md; src/README.md "4. How a log line gets out";
 *       docs/guides/flashing_and_debugging.md "Where output goes".
 */

#include <stdbool.h>
#include <stdint.h>

//Initializes and starts the LOG_OUT driver. Call once from main(); output before this is dropped.
//false if it failed (semihosting without a debugger attached, for example).
bool log_output_init(void);
//Raw bytes, sent unchanged: add your own "\r\n". Dropped before log_output_init() or after a
//failed one. Any task or handler may call it.
void log_output_write(const void *buffer, uint32_t length);
//True when the log output also receives (uart: what is typed on the PC; the PC build: stdin)
bool log_output_can_read(void);
//The bytes received so far, up to length; never waits, 0 when nothing came (or semi, swo)
uint32_t log_output_read(void *buffer, uint32_t length);
//callback(arg) runs in the receive interrupt (pc: the stdin reader thread) each time new bytes
//arrived, so a task can sleep until then: e.g. notify_task_setbit_from_isr() to wake the reader.
//NULL stops it. Nothing is called with semi and swo, which don't receive.
void log_output_on_receive(void (*callback)(void *arg), void *arg);
//Sends what is still buffered, without interrupts; for stops (cpu_halt) and fault handlers
void log_output_flush(void);
//"uart", "semi" or "swo", for the boot banner
const char *log_output_name(void);
//Receive error counters of the log output (uart only), see hal_usart_errors_t in hal_usart.h
typedef struct
{
	uint32_t overrun;
	uint32_t framing;
	uint32_t noise;
	uint32_t parity;
	uint32_t dropped;	//rx_dropped: no room in the receive ring
} log_output_errors_t;
//Copies the counters into *errors; false for semi and swo, which have none
bool log_output_errors(log_output_errors_t *errors);
//All counters back to 0; false for semi and swo
bool log_output_clear_errors(void);
//The bit rate the driver was set to (uart: BAUD=, swo: SWO_FREQ), for the boot banner; 0 for semi
//or before log_output_init()
uint32_t log_output_baud(void);
//Which directions of the log output use DMA now, for the boot banner: "tx and rx" (uart with
//UART_DMA=1 on the board), "tx" or "rx" (the other went back to its interrupt after a DMA
//error), or "" (UART_DMA=0, semi, swo, the pc)
const char *log_output_dma(void);

#endif // LOG_OUTPUT_H
