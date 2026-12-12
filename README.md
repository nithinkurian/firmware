# firmware

Learning firmware for the STM32H743ZI Nucleo-144 board, written from the registers up: startup code, register-level drivers, a HAL, a custom RTOS next to FreeRTOS, and the same application built for the PC on pthreads so most of it runs without a board.

## Quick start
```sh
./build.sh                    # build all targets (toolchain and scons are in tools/)
./build.sh run pc             # run the PC build, no board needed
./build.sh openocd            # terminal 1, board connected
./build.sh debug h7-free      # terminal 2, flash and debug in gdb -tui
./build.sh uart               # serial console on the ST-LINK port, logged to build/logs/
./build.sh LOG_OUT=semi h7-rtos && ./build.sh semi h7-rtos   # logs over semihosting: openocd + flash + console
./build.sh LOG_OUT=swo h7-rtos && ./build.sh swo h7-rtos     # logs over the SWO pin, same idea
./build.sh DEMO=fault_div0    # build with an experiment
./build.sh gui                # the same from a web page: http://127.0.0.1:8765
bash test/smoke_pc.sh         # run the PC build and check its output (also in CI)
./build.sh help
```

| Target | Board | OS |
|---|---|---|
| `h7-rtos` | STM32H743ZI Nucleo-144 | custom RTOS |
| `h7-free` | STM32H743ZI Nucleo-144 | FreeRTOS |
| `pc` | x86_64 host | pthreads |

## Documentation
Full index: [docs/index.md](docs/index.md).  
Source in run order: [src/walkthrough.md](src/walkthrough.md).
