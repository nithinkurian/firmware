# SCons script for the board support library of the STM32H743 Nucleo-144 (libbsp.a for h7-rtos
# and h7-free). Called by SConstruct; built into build/scons/libs/bsp/h7.
#   drv/        this board's drivers (src/bsp/include/drv/hal_*.h): a driver_t each, with the
#               driver.h lifecycle
#   usb/        TinyUSB port + descriptors for CN13 OTG FS CDC
#   hal_*.c     this board's HAL services (src/bsp/include/hal_*.h): plain functions, no lifecycle
#   gpio_pins.c pin setup shared by the drivers and hal_demo.c: no state, not part of the HAL
#   dma_stream.c DMA1/DMA2 stream setup for the drivers (drv/hal_usart.c): not part of the HAL
#   include/    register definitions: the STM32H743 (stm32h743xx.h) and the Cortex-M7 core
#   startup/    vector table and Reset_Handler; syscalls.c and the linker script stm32_ls.ld are
#               not in this library: target_h7.py uses them directly
#   gdb/        templates for the generated flash/debug GDB scripts (target_h7.py)
#
# Docs: src/walkthrough.md "Folders"; docs/reference/scons/scons-user.pdf (Object, Library, CPPPATH, '#' = top dir).
import os
from Environments import *

#Inline asm / IT blocks break under -fprofile-arcs; keep these uninstrumented when COVERAGE=1
no_coverage = ['hal_cpu.c', 'hal_processor_faults.c']

source = []
source.append('hal_board.c')
source.append('hal_clock.c')
source.append('hal_demo.c')
source.append('hal_watchdog.c')
source.append('gpio_pins.c')
source.append('dma_stream.c')
source.append('drv/hal_gpio.c')
source.append('drv/hal_usart.c')
source.append('drv/hal_semihosting.c')
source.append('drv/hal_swo.c')
source.append('drv/hal_eth.c')
source.append('drv/hal_usb_cdc.c')
source.append('hal_usb.c')
source.append('usb/usb_board.c')
source.append('usb/usb_descriptors.c')
source.append('startup/stm32_startup.c')

#TinyUSB device + CDC + DWC2 (vendored under third_party/tinyusb)
tiny_root = '#third_party/tinyusb/src'
tiny_sources = [
	tiny_root + '/tusb.c',
	tiny_root + '/common/tusb_fifo.c',
	tiny_root + '/device/usbd.c',
	tiny_root + '/device/usbd_control.c',
	tiny_root + '/class/cdc/cdc_device.c',
	tiny_root + '/portable/synopsys/dwc2/dcd_dwc2.c',
]

#CLOCK= choice from SConstruct (CLOCK_HSI or CLOCK_PLL400), used by hal_clock.c
Import('bsp_defines')

common_path = ['#src/services/include','#src/bsp/include','#src/os/include','#src/bsp/h7/include','#src/bsp/h7',
	'#src/bsp/h7/usb', tiny_root]

env = get_stm32_env()
append_coverage_flags(env)
env.Append(CPPDEFINES=bsp_defines + ['CFG_TUSB_MCU=OPT_MCU_STM32H7'])
env.Append(CPPPATH=common_path)

env_plain = get_stm32_env()
env_plain.Append(CPPDEFINES=bsp_defines + ['CFG_TUSB_MCU=OPT_MCU_STM32H7'])
env_plain.Append(CPPPATH=common_path)

#TinyUSB without coverage instrumentation
env_tusb = get_stm32_env()
env_tusb.Append(CPPDEFINES=bsp_defines + ['CFG_TUSB_MCU=OPT_MCU_STM32H7'])
env_tusb.Append(CPPPATH=common_path)

source_obj = env.Object(source) + env_plain.Object(no_coverage) + env_tusb.Object(tiny_sources)
env.Library('bsp', source_obj)
