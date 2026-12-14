/*
 * Linker script for STM32H743ZI: where code, constants, initialised and zeroed data go, and the
 * symbols (_sdata, _la_data, _sbss, end...) that stm32_startup.c and _sbrk in syscalls.c use.
 * ENTRY only marks the ELF entry point (used by GDB 'load' and the debugger);
 * the hardware starts from the vector table at 0x08000000.
 *
 * Docs: src/bsp/h7/startup/startup.md "Memory regions in the linker script"; RM0433 "Memory
 *       map" (address of each RAM); 'info ld' or the GNU ld manual (MEMORY, SECTIONS, AT>, KEEP).
 *       See the result in build/scons/<target>/firmware.map.
 */
ENTRY(Reset_Handler)

/* Regions of the H743 memory map. Only FLASH and SRAM (AXI, D1 domain) are used below;
   DTCM is used directly by address for the custom RTOS stacks (task_scheduler.h). */
MEMORY
{
  ITCMRAM (xrw)  : ORIGIN = 0x00000000, LENGTH = 64K   /*0x0001 0000*/
  FLASH (rx)     : ORIGIN = 0x08000000, LENGTH = 2048K /*0x0820 0000*/
  DTCMRAM (xrw)  : ORIGIN = 0x20000000, LENGTH = 128K  /*0x2002 0000*/
  SRAM (xrw)     : ORIGIN = 0x24000000, LENGTH = 512K  /*0x2408 0000*/
  /*SRAM1 (xrw)  : ORIGIN = 0x30000000, LENGTH = 128K  /*0x3002 0000*/
  /*SRAM2 (xrw)  : ORIGIN = 0x30020000, LENGTH = 128K  /*0x3004 0000*/
  /*SRAM3 (xrw)  : ORIGIN = 0x30040000, LENGTH = 32K   /*0x3004 8000*/
  SRAM123 (xrw)  : ORIGIN = 0x30000000, LENGTH = 288K  /*0x3004 8000*/
  SRAM4 (xrw)    : ORIGIN = 0x38000000, LENGTH = 64K   /*0x3801 0000*/
}

SECTIONS
{
	/* Code and constants in flash. .isr-vector must be first: the core reads the vector table at 0x08000000. */
	.text : 
	{
		*(.isr-vector)
		*(.text)
		*(.text.*)
		*(.init)
		*(.fini)
		*(.rodata)
		*(.rodata.*)
		. = ALIGN(4);
		_etext = .;
	}> FLASH
	/* GNU build ID (linked with --build-id): a hash of the image, printed in fault dumps so
	   './build.sh decode' picks the ELF that matches the firmware actually running. */
	.note.gnu.build-id :
	{
		__build_id_start = .;
		KEEP(*(.note.gnu.build-id))
	}> FLASH
	/* C constructors (and gcov __gcov_init): __libc_init_array walks these symbols. Without
	   KEEP + start/end, .init_array.* is orphaned and coverage never registers → empty dump. */
	.preinit_array :
	{
		PROVIDE_HIDDEN(__preinit_array_start = .);
		KEEP(*(.preinit_array*))
		PROVIDE_HIDDEN(__preinit_array_end = .);
	}> FLASH
	.init_array :
	{
		PROVIDE_HIDDEN(__init_array_start = .);
		KEEP(*(SORT(.init_array.*)))
		KEEP(*(.init_array*))
		PROVIDE_HIDDEN(__init_array_end = .);
	}> FLASH
	.fini_array :
	{
		PROVIDE_HIDDEN(__fini_array_start = .);
		KEEP(*(SORT(.fini_array.*)))
		KEEP(*(.fini_array*))
		PROVIDE_HIDDEN(__fini_array_end = .);
	}> FLASH
	/* Initialised data: runs from SRAM (VMA) but its initial values are stored in flash (LMA, "AT> FLASH").
	   Reset_Handler copies _la_data.. to _sdata.._edata. */
	_la_data = LOADADDR(.data);
	.data :
	{
		_sdata = .;
		*(.data)
		*(.data.*)
		. = ALIGN(4);
		_edata = .;
	}> SRAM AT> FLASH

	/* Zero-initialised data: takes no flash space, Reset_Handler clears _sbss.._ebss.
	   __bss_start__/__bss_end__ are the names newlib expects; 'end' is where _sbrk starts the heap. */
	.bss :
	{
		_sbss = .;
		__bss_start__ = _sbss;
		*(.bss)
		*(.bss.*)
		*(COMMON)
		. = ALIGN(4);
		_ebss = .;
		__bss_end__ = _ebss;
		. = ALIGN(4);
		end = .;
		__end__ = .;
	}> SRAM

	/* ETH DMA descriptors and frame buffers (D2 SRAM1/2/3). Owned by drv/hal_eth.c. */
	.eth_dma (NOLOAD) :
	{
		. = ALIGN(32);
		*(.eth_dma)
		. = ALIGN(32);
	}> SRAM123
}

