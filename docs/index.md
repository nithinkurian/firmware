# Documentation index

Complete catalogue of project notes. Root [README.md](../README.md) is only a quick start; this page lists every guide and design note.

## Guides: how to use it
- [Build](guides/build.md): targets, options, outputs, editor navigation, tests and CI
- [Coding standard](guides/coding_standard.md): style, no heap after init, cppcheck / MISRA in CI
- [Coverage](guides/coverage.md): gcov / gcovr on PC and board (`./build.sh coverage pc|dump|board`; also in the GUI)
- [Debug](guides/debug.md): OpenOCD, GDB scripts, semihosting, SWO, where output goes (`LOG_OUT`)
- [Console](guides/console.md): log format and levels, LEDs, UART / semihosting / SWO tools, shell, decoding faults
- [Demos](guides/demos.md): `DEMO=` experiments
- [Web GUI](guides/gui.md): everything `build.sh` does, from a browser
- [Bench station](guides/bench_station.md): Nucleo morpho / bus pin map only
- [Bench LAN](guides/bench_lan.md): IPs, Nucleo ETH smoke, Pi SSH / static / `pi-smoke` / watcher log

## Source walkthrough
- [Walkthrough](../src/walkthrough.md): the code in the order it runs, from reset to a log line on the log output

## Design notes (next to the code)
- [Drivers](../src/services/drivers.md): lifecycle (init → start → read/write/ioctl → stop → deinit), UART / semi / SWO / GPIO, log output choice
- [DMA](../src/bsp/h7/dma.md): streams and DMAMUX on the H7, UART TX/RX by DMA, GDB checks
- [Startup](../src/bsp/h7/startup/startup.md): linker regions, vector table, Reset_Handler, fault dumps
- [Board (Nucleo-H743ZI)](../src/bsp/h7/board.md): pins the firmware uses, clocks, EXTI
- [Custom RTOS scheduler](../src/os/rtos/scheduler.md): scheduler, context switch, kernel objects

## Plans
- [Roadmap](roadmap.md): **Plan** (do-first); pending how-to; inventory / stages; Done (LAN detail → [Bench LAN](guides/bench_lan.md))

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
