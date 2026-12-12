# Memory map and startup (STM32H743ZI)

Code: `src/bsp/h7/startup/stm32_ls.ld` and `stm32_startup.c`.

## Memory regions in the linker script
| Region | Address | Size | Used for |
|---|---|---|---|
| ITCM RAM | `0x00000000` | 64K | unused |
| Flash | `0x08000000` | 2M | `.isr-vector`, `.text`, `.rodata`, `.data` load image |
| DTCM RAM | `0x20000000` | 128K | custom RTOS stacks (see [scheduler.md](../../os/rtos/scheduler.md)), fault demo writes `0x20010000` |
| AXI SRAM | `0x24000000` | 512K | `.data`, `.bss`, newlib heap (`_sbrk` starts at `end`), initial MSP `0x24080000` |
| SRAM1-3 (D2) | `0x30000000` | 288K | unused |
| SRAM4 (D3) | `0x38000000` | 64K | unused |

Only `FLASH` and `SRAM` (AXI) are used by the sections. The FreeRTOS heap (`heap_4.c`, 22K `configTOTAL_HEAP_SIZE`) is a static array, so it sits in `.bss` in AXI SRAM.

## Vector table
`uint32_t vectors[]` in `stm32_startup.c`, placed in `.isr-vector` at the start of flash:
- word 0: initial MSP = `0x24080000` (end of AXI SRAM)
- word 1: `Reset_Handler`
- the rest: system exceptions and IRQs, all weak aliases of `Default_Handler` (`while(1)`). Any handler defined elsewhere replaces its alias, for example the fault handlers in `hal_processor_faults.c`, or SysTick and PendSV in the custom RTOS. FreeRTOS maps its port handlers to these names in `FreeRTOSConfig.h`.

## Reset_Handler
1. `SystemInit()`: enables full access to the FPU (CP10/CP11 in CPACR) and resets the RCC configuration. No PLL is set up, so the core runs on the **64 MHz HSI** (`SystemCoreClock = HSI_CLK`).
2. Copy `.data` from its flash load address (`_la_data`) to SRAM (`_sdata`..`_edata`).
3. Zero `.bss` (`_sbss`..`_ebss`).
4. `__libc_init_array()` runs the newlib/C++ constructors (and gcov `__gcov_init` when `COVERAGE=1`). The linker script must KEEP `.init_array*` and define `__init_array_start` / `__init_array_end` or those constructors never run.
5. `main()`.

## Faults
`enable_processor_faults()` sets MEMFAULTENA, BUSFAULTENA and USGFAULTENA in SHCSR and DIV_0_TRP in CCR. Without these, everything escalates to HardFault and divide by zero returns 0.
All four fault handlers share one naked entry (`FAULT_ENTRY` in `hal_processor_faults.c`). It checks EXC_RETURN bit 2 to pick MSP (fault in `main` or a handler) or PSP (fault in an RTOS task), then passes that stacked frame, the fault number and EXC_RETURN to `fault_report`. That logs CFSR/HFSR (with the UsageFault reason and MMFAR/BFAR when valid) and the stacked R0-R3, R12, LR, PC and xPSR, then blinks the red LED forever: 1 blink for HardFault, 2 MemManage, 3 BusFault, 4 UsageFault, then a pause.
The dump also has a `build=` line, which holds the first 4 bytes of the GNU build ID (`-Wl,--build-id`, placed in flash by `stm32_ls.ld`). Every fault status bit that is set gets its name and a hint (for example `INVPC: invalid EXC_RETURN ... (corrupted stack or saved context)`). A `trace` line lists return addresses found on the stack above the frame. At -O0 that is usually the call chain, though stale values can appear.

To turn the dump into code, copy the `fault` lines from the terminal and run:
```sh
./build.sh decode h7-rtos            # paste, then Ctrl-D
./build.sh decode h7-rtos fault.log  # or from a saved log
```
It checks the build ID of `firmware.elf` and warns if it doesn't match, which means the board runs a different build. It then prints the cause lines and, for PC, LR and each trace address, the function, file:line and source line (`arm-none-eabi-addr2line`):
```text
  PC    0x08001d16  hal_demo_fault_divide_by_zero at src/bsp/h7/hal_demo.c:39
          volatile int result = 10 / divisor;
  LR    0x08000f07  fault_task at src/app/demo.c:34
          report(hal_demo_fault_divide_by_zero());
```
With a debugger attached you can do the same by hand: `info symbol 0x08001d16` or `list *0x08001d16` in GDB.
For IMPRECISERR the stacked PC is a few instructions after the store that failed. INVPC, UNSTKERR and STKERR usually mean a corrupted or overflowed stack: check for a `stack overflow in task` line first.

Use `./build.sh DEMO=fault_*` to trigger each fault (see [Demos](../../../docs/guides/demos.md)). `fault_div0_task` faults inside a demo task, which exercises the PSP path.
