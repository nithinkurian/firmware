# DMA

DMA (direct memory access) is a small bus master next to the CPU that copies data between memory and peripherals on its own. The CPU sets up a transfer (from where, to where, how many items) and does other work; the DMA moves the items as the peripheral asks for them and interrupts once at the end.

This page explains DMA on the STM32H743, then how the console UART uses it to transmit and to receive (`UART_DMA=1`, the default). The code is in `src/bsp/h7/dma_stream.c` (the stream helpers) and `src/bsp/h7/drv/hal_usart.c` (the UART side). The registers are in RM0433, chapters "DMA controller (DMA)" and "DMA request multiplexer (DMAMUX)"; the request numbers are in the table "DMAMUX1: assignment of multiplexer inputs to resources".

## Why: the UART without and with DMA

Without DMA (`UART_DMA=0`) the USART interrupts whenever its 16-byte TX FIFO is down to 8 bytes, and the handler copies up to 8 bytes from the ring into TDR. At 1 Mbit/s that is about 100,000 bytes a second, so about 12,500 interrupts a second while logging, each with entry, exit and the copy loop.

With DMA the USART raises a DMA request (instead of an interrupt) whenever its TX FIFO has room, and the DMA stream copies the next byte from the ring into TDR. The CPU is involved once per transfer: one log line, or several lines queued together, is one transfer and one interrupt.

```
UART_DMA=0:  ring --USART3 interrupt, ~8 bytes each--> TX FIFO --> pin
UART_DMA=1:  ring --DMA1 stream 0, 1 byte per request--> TX FIFO --> pin;  one interrupt per transfer
```

## The pieces on the H7

**Streams.** DMA1 and DMA2 have 8 streams each. A stream is one transfer channel with its own registers:

| Register | What it holds |
|---|---|
| `SxCR` | configuration: direction, sizes, address increments, interrupts, priority, and `EN` (running) |
| `SxNDTR` | number of items left; counts down as items move |
| `SxPAR` | the peripheral register address (here `USART3->TDR`) |
| `SxM0AR` | the memory address (here the next byte of the ring) |
| `SxFCR` | the stream's FIFO; 0 is direct mode: no FIFO, every item goes straight through |

`LISR`/`HISR` hold the flags of streams 0-3/4-7, six bits each (TC transfer complete, HT half transfer, TE transfer error, DME direct mode error, FE FIFO error); `LIFCR`/`HIFCR` clear them by writing 1. `dma_stream_flags()` and `dma_stream_clear()` hide the bit positions.

**DMAMUX.** On older STM32s each stream had a fixed list of peripherals. On the H7, DMAMUX1 sits in front: channel x of DMAMUX1 feeds DMA1 stream x (channels 8-15 feed DMA2), and its `CCR[x]` says which request line drives it. USART3 TX is request 46 (`usart3_tx_dma`), RX is 45. So "USART3 TX on DMA1 stream 0" is just `DMAMUX1->CCR[0] = 46`.

**A transfer, step by step** (`dma_stream_init`, `dma_stream_start`):
1. Clock on: `RCC->AHB1ENR` DMA1EN.
2. Stream off (`EN` 0, wait until it reads 0) and its flags cleared. The other registers can only be written while `EN` is 0, and the flags must be clear before `EN` is set.
3. DMAMUX channel: the request number.
4. `PAR` = `&USART3->TDR`; `CR` = memory to peripheral (`DIR` 01), memory increment (`MINC`), byte items (`PSIZE`/`MSIZE` 0), `TCIE` and `TEIE`, priority, and `TRBUFF`.
5. For each transfer: `M0AR` = first byte, `NDTR` = count, `DSB` (the CPU's writes to the buffer must be out of its write buffer), then `EN` = 1.
6. The stream moves one byte per request. At `NDTR` 0 it sets TCIF, clears `EN` itself and interrupts.

**TRBUFF.** RM0433 says this bit "must be set to 1 if the DMA stream manages UART/USART/LPUART transfers". Without it a UART stream can stall; it is the kind of line that is easy to miss and costs an afternoon.

## Which memory the DMA can reach

DMA1 and DMA2 sit in the D2 domain. Through the bus matrix they reach the AXI SRAM (`0x2400_0000`, where `.data` and `.bss` are, so the ring is fine), SRAM1-3 (`0x3000_0000`) and the peripherals. They do **not** reach the DTCM (`0x2000_0000`) or the ITCM: those are wired to the Cortex-M7 only. A transfer from there ends with TEIF set, and nothing is sent.

That matters here: the custom RTOS puts the task stacks in the DTCM. A driver that started DMA straight from the caller's buffer would fail for every local array in a task. This driver always copies into its ring first, and `driver_init` refuses a `tx_buffer` in the DTCM or ITCM when `tx_dma` is set (`dma_reachable()`).

**Cache.** The data cache is off on this board. With it on, the CPU's writes to the ring could sit in the cache while the DMA reads stale memory; each transfer would first need `SCB_CleanDCache_by_Addr()` over its bytes (32-byte cache lines, so the ring aligned to 32), or the ring placed in a region the MPU marks non-cacheable. For DMA receive it is the other way round: invalidate before the CPU reads. Nothing here does that yet; turn the cache on, and this becomes necessary.

## The UART transmit path

`usart_write_op()` still copies the whole buffer into the ring with interrupts off, so lines from different tasks never mix. What happens next:

- `tx_dma_kick()`: if the stream is idle and the ring has bytes, one transfer from `tail` up to `head`, or up to the end of the ring when `head` has wrapped (a transfer reads consecutive addresses; the bytes from index 0 are the next transfer). `dma_count` remembers its length.
- `tail` does not move while the stream reads: the bytes count as used, so a writer can't overwrite them.
- `usart_tx_dma_irq()` (DMA1 stream 0 interrupt, `DMA_STR0_IRQHandler`): on TC, `tail` moves past the transfer and the next one starts. On TE (a bus error) the instance turns DMA off and carries on with the TX FIFO interrupt, rather than fail again on every line.
- The DMA interrupt has the same NVIC priority as the USART interrupt (14), so neither interrupts the other and they never race on `tail`.

**When interrupts can't run** (fault handlers, PendSV, critical sections, `cpu_halt`, flush and stop): `transmit_polled()` stops the stream (`EN` 0 finishes the byte in flight), reads `NDTR` to see how many bytes it didn't get to, moves `tail` past the ones it did, and sends the rest by polling. So a fault dump still comes out complete and in order. If the stream's interrupt was already pending, it runs later, finds no flag set and returns.

## The UART receive path

Receive is the other way round, and the stream never stops: DMA1 stream 1 (DMAMUX1 channel 1, request 45 `usart3_rx_dma`) copies each byte from `RDR` into the receive ring as it arrives, in **circular mode** (`CIRC`). When `NDTR` reaches 0 it reloads to the ring size and the stream starts again at index 0, like the ring's own wrap.

- **Where it has got to:** nobody stores `rx_head`. `rx_dma_update()` works it out from the stream: `rx_head = ring size - NDTR` (0 right after the reload). `read`, `HAL_USART_IOCTL_RX_AVAILABLE` and the interrupts call it.
- **When the console task is woken:** the stream interrupts at half the ring (`HTIE`) and at the end (`TCIE`), and the USART's receiver timeout fires when the line has been quiet for 20 bit times after a byte. A typed line of a few bytes reaches neither half nor end of the ring, so the timeout is what wakes the console for it. Each of these calls `on_receive` when `rx_head` moved.
- **The USART interrupt** no longer touches `RDR` (that would take a byte away from the stream). With DMA it only clears the timeout and counts and clears the line error flags; the byte with the error is still stored, as before.
- **When nobody reads:** the stream doesn't know `rx_tail` and writes over the oldest unread bytes. `rx_dma_update()` sees more than ring size - 1 bytes unread, counts the overwritten ones in `rx_dropped`, and moves `rx_tail` to the oldest byte still there. So DMA keeps the newest bytes; the interrupt version keeps the oldest and drops the new ones. The half/full interrupts make sure the check runs at least every half ring; a whole lap with interrupts off (128 byte times for the console's 256 bytes, 1.3 ms at 1 Mbit/s) would go unnoticed.
- **Start and stop:** the stream starts at the first `driver_start` and keeps running through `stop` (only its interrupt goes off), so bytes still land in the ring; `deinit` stops it before the ring is handed back.
- **On a transfer error** (TE, the stream has stopped) the instance turns `DMAR` off and the RX FIFO interrupt back on.

The receive ring has the same rules as the transmit ring: not in the DTCM or ITCM, and with the D-cache on, the CPU would have to invalidate the cache over the ring before reading what the DMA wrote.

## Seeing it work

Build and load, then check the boot banner:

```
./build.sh BAUD=1000000 h7-rtos && ./build.sh load h7-rtos && ./build.sh uart --baud 1000000
I boot   : reset cause: ...
I boot   : log output: uart at 1000000 baud, tx and rx by DMA
```

`UART_DMA=0` builds the interrupt version for comparison (the second line then has no `by DMA`); `, tx by DMA` or `, rx by DMA` alone means the other direction hit a DMA error. The shell commands (receive and the timeout wake-up), `fault div0` (a dump printed by polling while the TX stream may be running; the board then stops, so use the debugger or power to reset), and a paste longer than 80 characters (the console warns that the line was cut; that is not `errors.dropped`) are good checks. To see `errors` `dropped` rise, stop the console from reading first (GDB, below).

The task panel's CPU % won't show much difference: interrupt time counts against the task that was interrupted, mostly idle. To count interrupts instead, in GDB (`./build.sh debug h7-rtos`): `break USART3_IRQHandler`, `ignore 1 1000000`, `continue`, wait a few seconds, Ctrl-C, `info breakpoints` shows how often it was hit. Do the same with `DMA_STR0_IRQHandler`. The core stops briefly at every hit, so the output slows down while this runs.

**Registers in GDB.** The build uses `-g3`, so GDB knows the macros (`DMA1`, `USART3`) while stopped in a file that includes `stm32h743xx.h`; anywhere else use the address, `p/x *(DMA_RegDef_t *)0x40020000`. The types are in the ELF, so registers print by field:

```
p/x *DMA1                      LISR flags, then S[0..7]: CR, NDTR, PAR, M0AR...
p/x DMA1->S[0]                 the console stream: CR bit 0 = EN, NDTR = bytes left
p/x DMAMUX1->CCR[0]            0x2e = 46, usart3_tx_dma
p/x DMA1->S[1]                 the RX stream: CR has CIRC (bit 8); NDTR counts down as you type
p/x DMAMUX1->CCR[1]            0x2d = 45, usart3_rx_dma
p/x USART3->CR3                bit 7 = DMAT, bit 6 = DMAR
p hal_usart3_ctx               head, tail, dma_count, rx_head, rx_tail, tx_dma, rx_dma
```

A break in `tx_dma_kick` followed by `p/x DMA1->S[0]` after `finish` shows a transfer just started: `EN` set, `NDTR` the line length, `M0AR` inside `usart3_ring`.

## Things to try

- Set a breakpoint in `usart_tx_dma_irq` and print `DMA1->LISR` before the clear: TCIF0 is bit 5.
- Make the DMA fail on purpose: point `M0AR` into the DTCM in `tx_dma_kick` (for example `0x20000000`). TEIF0 (bit 3) comes up, the driver switches to the interrupt, and `HAL_USART_IOCTL_DMA` loses `HAL_USART_DMA_TX`.
- Watch the RX stream: stop in GDB, `p DMA1->S[1].NDTR`, continue, type five characters, stop again: it is 5 lower (256 - NDTR is `rx_head`).
- Overflow on purpose: a long paste from the GUI does **not** raise `dropped` (the console keeps reading and only cuts the shell line at 80 characters). In GDB, break in the console task so nobody reads, paste 300 characters into the UART tab, continue, then `errors`: `dropped` is about 45, and the shell sees the last 255 characters.
- Next ideas: DMA for the other USART instances (each needs its own streams and request numbers), and memory-to-memory transfers (`DIR` 10) to see DMA copy without a peripheral.
