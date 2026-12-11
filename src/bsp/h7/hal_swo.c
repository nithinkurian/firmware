/*
 * hal_swo.h for the board: ITM stimulus port 0 out on the SWO pin.
 *
 *   ITM port 0 --> SWTF (trace funnel, slave port 0 = CM7) --> SWO unit (UART/NRZ, prescaler) --> PB3
 *
 * The firmware sets up the whole path itself, so it doesn't depend on what the debugger
 * configures (OpenOCD's HLA/ST-LINK mode sets up no SWO unit on the H7, it only captures).
 * The SWO prescaler assumes the trace clock is the CPU clock (SystemCoreClock); this driver
 * hasn't been run on hardware yet, so check the rate there first if the output is garbage.
 *
 * Docs: docs/design/drivers.md; RM0433 "Debug infrastructure" (DBGMCU_CR, SWO: CODR, SPPR, LAR;
 *       SWTF: CTRL); ARMv7-M ARM "ITM" (STIM, TER, TCR, LAR) and "Debug" (DEMCR.TRCENA);
 *       OpenOCD scripts/target/stm32h7x.cfg (the same DBGMCU and SWTF bits); UM1974 (SWO = PB3).
 */
#include "hal_swo.h"
#include "stm32h743xx.h"
#include "stm32h743xx_gpio_driver.h"
#include <stdbool.h>

extern uint32_t SystemCoreClock;

#define REG(address)		(*(volatile uint32_t *)(address))
#define CORESIGHT_UNLOCK	0xC5ACCE55U		//written to a CoreSight unit's LAR to allow register writes

//DBGMCU: debug clocks of the D1 and D3 domains and the trace clock
#define DBGMCU_CR			REG(0x5C001004U)
#define DBGMCU_CR_TRACECLKEN	(1U << 20)
#define DBGMCU_CR_D1DBGCKEN		(1U << 21)
#define DBGMCU_CR_D3DBGCKEN		(1U << 22)

//SWO unit (asynchronous trace output)
#define SWO_CODR			REG(0x5C003010U)	//prescaler: pin rate = trace clock / (CODR + 1)
#define SWO_SPPR			REG(0x5C0030F0U)	//pin protocol
#define SWO_LAR				REG(0x5C003FB0U)
#define SWO_SPPR_NRZ		2U					//UART encoding (1 = Manchester)

//SWTF: funnel between the trace sources and the SWO unit
#define SWTF_CTRL			REG(0x5C004000U)
#define SWTF_LAR			REG(0x5C004FB0U)
#define SWTF_CTRL_ENS0		(1U << 0)			//slave port 0: the Cortex-M7

//Core debug and ITM (Cortex-M private peripheral bus)
#define DEMCR				REG(0xE000EDFCU)
#define DEMCR_TRCENA		(1U << 24)			//powers the ITM, DWT and trace units
#define ITM_STIM0			REG(0xE0000000U)	//read: bit 0 = ready for another write
#define ITM_TER				REG(0xE0000E00U)	//one enable bit per stimulus port
#define ITM_TPR				REG(0xE0000E40U)	//0: unprivileged code may write the ports too
#define ITM_TCR				REG(0xE0000E80U)
#define ITM_LAR				REG(0xE0000FB0U)
#define ITM_TCR_ITMENA		(1U << 0)
#define ITM_TCR_SYNCENA		(1U << 2)			//sync packets, so the decoder can find packet starts
#define ITM_TCR_TRACEBUSID	(1U << 16)			//trace source ID 1 for the funnel

#define SWO_PIN				3U					//PB3, AF0 = TRACESWO
#define READY_WAIT_LOOPS	100000U				//~1 ms at 400 MHz; a byte takes 5 us at 2 MHz

static uint32_t swo_baud;

static bool itm_port0_enabled(void)
{
	return (ITM_TCR & ITM_TCR_ITMENA) && (ITM_TER & 1U);
}

//false if the ITM didn't become ready in time (trace switched off, or the trace clock stopped)
static bool wait_ready(void)
{
	for(uint32_t i = 0; i < READY_WAIT_LOOPS; i++)
	{
		if(ITM_STIM0 & 1U)
		{
			return true;
		}
	}
	return false;
}

static uint32_t irq_save(void)
{
	uint32_t primask;
	__asm volatile ("MRS %0, PRIMASK" : "=r"(primask));
	__asm volatile ("cpsid i" : : : "memory");
	return primask;
}

static void irq_restore(uint32_t primask)
{
	__asm volatile ("MSR PRIMASK, %0" : : "r"(primask) : "memory");
}

static void swo_pin(uint8_t mode)
{
	GPIO_Handle_t gpio_handle;
	gpio_handle.pGPIOx = GPIOB;
	gpio_handle.gpio_pin_config.gpio_pin_number = SWO_PIN;
	gpio_handle.gpio_pin_config.gpio_pin_mode = mode;
	gpio_handle.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_HIGH;
	gpio_handle.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
	gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	gpio_handle.gpio_pin_config.gpio_pin_alt_fun_mode = GPIO_ALT_FN_0;
	gpio_init(&gpio_handle);
}

static driver_status_t swo_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	const hal_swo_config_t *swo_config = config;
	uint32_t baud = (swo_config != NULL) ? swo_config->baud_rate : HAL_SWO_DEFAULT_BAUD;
	//The prescaler is a whole number: a rate that doesn't divide the clock would be off
	if((baud == 0U) || (SystemCoreClock % baud) != 0U || (SystemCoreClock / baud) > 0x2000U)
	{
		return DRIVER_ERR_PARAM;
	}
	swo_baud = baud;

	DBGMCU_CR |= DBGMCU_CR_TRACECLKEN | DBGMCU_CR_D1DBGCKEN | DBGMCU_CR_D3DBGCKEN;
	swo_pin(GPIO_MODE_ALTFN);

	SWO_LAR = CORESIGHT_UNLOCK;
	SWO_CODR = (SystemCoreClock / baud) - 1U;
	SWO_SPPR = SWO_SPPR_NRZ;

	SWTF_LAR = CORESIGHT_UNLOCK;
	SWTF_CTRL |= SWTF_CTRL_ENS0;

	DEMCR |= DEMCR_TRCENA;
	ITM_LAR = CORESIGHT_UNLOCK;
	ITM_TCR = ITM_TCR_TRACEBUSID | ITM_TCR_SYNCENA | ITM_TCR_ITMENA;
	ITM_TPR = 0U;
	ITM_TER = 0U;	//port 0 comes on with start
	return DRIVER_OK;
}

static driver_status_t swo_start_op(driver_t *drv)
{
	(void)drv;
	ITM_TER |= 1U;
	return DRIVER_OK;
}

//Interrupts stay off for the whole buffer, so another task's line can't land in the middle
static driver_status_t swo_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	const uint8_t *bytes = buffer;
	driver_status_t status = DRIVER_OK;
	uint32_t sent = 0;
	uint32_t primask = irq_save();
	while(sent < length)
	{
		//A debugger can switch the ITM off at any time; drop the rest rather than wait forever
		if(!itm_port0_enabled() || !wait_ready())
		{
			status = DRIVER_ERR_TIMEOUT;
			break;
		}
		*(volatile uint8_t *)&ITM_STIM0 = bytes[sent++];
	}
	irq_restore(primask);
	*done = sent;
	return status;
}

static driver_status_t swo_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	switch(request)
	{
		case DRIVER_IOCTL_FLUSH:
			//The ITM has a one-entry buffer: ready again means the last byte went to the funnel
			return (!itm_port0_enabled() || wait_ready()) ? DRIVER_OK : DRIVER_ERR_TIMEOUT;
		case HAL_SWO_IOCTL_GET_BAUD:
			if(arg == NULL)
			{
				return DRIVER_ERR_PARAM;
			}
			*(uint32_t *)arg = swo_baud;
			return DRIVER_OK;
		default:
			return DRIVER_ERR_PARAM;
	}
}

static driver_status_t swo_stop_op(driver_t *drv)
{
	(void)drv;
	(void)wait_ready();
	ITM_TER &= ~1U;
	return DRIVER_OK;
}

//The trace clocks and the funnel stay on: a debugger may be using them
static driver_status_t swo_deinit_op(driver_t *drv)
{
	(void)drv;
	ITM_TCR &= ~ITM_TCR_ITMENA;
	swo_pin(GPIO_MODE_ANALOG);
	return DRIVER_OK;
}

static const driver_ops_t swo_ops =
{
	.init   = swo_init_op,
	.start  = swo_start_op,
	.write  = swo_write_op,
	.ioctl  = swo_ioctl_op,
	.stop   = swo_stop_op,
	.deinit = swo_deinit_op,
};

DRIVER_DEFINE(hal_swo, "swo", &swo_ops);
