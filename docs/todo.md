# To do

Ideas that are planned but not done yet, with enough detail to pick one up later.

## Idle task sleeps with WFI
The custom RTOS idle task is a busy `while(1);`. Using `__asm volatile("wfi")` in the loop stops the
core until the next interrupt (SysTick at the latest), which is the standard idle pattern and saves power.
- `src/os/rtos/task_scheduler.c`, `idle_task()`.
- FreeRTOS does the same through `configUSE_IDLE_HOOK` / `vApplicationIdleHook()` or tickless idle.
- Debugging note: on some parts WFI stops the debug clock; the H7 keeps the debugger connected
  if `DBGMCU->CR` has DBGSLEEP_D1 set (OpenOCD sets it on reset init).

## Watchdog (IWDG1)
Nothing catches a hang today. The boot banner already reports `reset cause: independent watchdog`.
- Start IWDG1 in `main()` with a timeout of ~2 s (LSI 32 kHz, prescaler and reload in IWDG1->PR/RLR,
  key sequence 0x5555 / 0xCCCC / 0xAAAA in IWDG1->KR).
- Feed it (0xAAAA) from the heartbeat in `led_blink_task`, so a stuck scheduler or task stops the feed.
- `DEMO=watchdog`: stop feeding after 10 s, expect a reset and the banner to show the watchdog cause.
- Freeze it while the debugger halts the core: DBGMCU->APB4FZ1 bit DBG_IWDG1, otherwise every
  breakpoint resets the board.

## UART receive and a command shell
Receive is still the polling `__io_getchar` stub from CubeIDE.
- Interrupt-driven RX into a ring buffer (RXNE interrupt on the existing USART3 IRQ handler).
- A shell task that reads lines and runs commands: `help`, `tasks` (state, stack high-water mark),
  `led <colour> on|off`, `fault div0|undef|invstate`, `reset` (NVIC_SystemReset).
- That makes most of the `DEMO=` builds runtime commands instead of rebuilds.
- `scripts/uart.py --send 'fault div0'` to drive the board from checks.

## Git LFS or a download script for tools/
`tools/` holds the ARM toolchain, SCons, OpenOCD bits and the logic analyzer AppImage, which makes
the repository heavy to clone.
- Option 1: Git LFS for `tools/**` (needs rewriting history to shrink existing clones).
- Option 2: keep `tools/` out of git and add `scripts/fetch_tools.sh` that downloads pinned versions
  and checks their SHA-256; `build.sh` already falls back to tools on PATH.
