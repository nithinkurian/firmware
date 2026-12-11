# Documentation

## Guides: how to use it
- [Building](guides/building.md): targets, options, outputs, build summary, editor navigation, tests and CI
- [Flashing and debugging](guides/flashing_and_debugging.md): OpenOCD, GDB scripts, semihosting, SWO, where output goes (`LOG_OUT`)
- [Logs, LEDs and the consoles](guides/logs.md): log format and levels, LEDs, UART, semihosting and SWO consoles, decoding faults
- [Demos](guides/demos.md): `DEMO=` experiments
- [Web GUI](guides/gui.md): everything `build.sh` does, from a browser

## Design: how it works
- [Reading the source](../src/README.md): the code in the order it runs, from reset to a log line on the log output
- [Memory map and startup](design/memory_and_startup.md): linker regions, vector table, Reset_Handler, fault dumps
- [Custom RTOS internals](design/custom_rtos.md): scheduler, context switch, kernel objects
- [Drivers](design/drivers.md): the lifecycle every driver follows (init, start, read/write/ioctl, stop, deinit), states and status codes; the UART, semihosting, SWO and GPIO drivers; the log output choice
- [DMA](design/dma.md): what DMA is, streams and DMAMUX on the H7, which memory it can reach, the UART transmit by DMA, and inspecting it in GDB

## Board
- [STM32H743ZI Nucleo-144](board/stm32h743zi_nucleo.md): pins the firmware uses, clocks, EXTI

## Plans
- [Roadmap](roadmap.md): done, next, and ideas for later

## Reference material
Datasheets, manuals and notes from other sources, in [`reference/`](reference/):

| Folder | Contents |
|---|---|
| `stm32h7/` | RM0433 reference manual, STM32H743ZI datasheet, AN2606 (system memory boot) |
| `cortex-m7/` | PM0253 programming manual, Cortex-M7 generic user guide and TRM |
| `arm/` | ARMv7-M Architecture Reference Manual, AAPCS (procedure call standard), Cortex-M3/M4 slides |
| `nucleo-144/` | UM1974 user manual, MB1137 schematic, data brief |
| `gdb/` | GDB manual and cheat sheet, OpenOCD GDB commands, debugging the PC build |
| `scons/` | SCons user guide and man page |
| `freertos/` | FreeRTOS notes |
| `compiler/` | ARM toolchain notes |
| `segger/` | SystemView user manual |
