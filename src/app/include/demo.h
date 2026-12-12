#ifndef DEMO_H
#define DEMO_H

/*
 * Entry point of the DEMO=<name> experiments, implemented in src/app/demo.c (board parts in
 * src/bsp/<board>/hal_demo.c). Keeps every experiment out of main.c.
 *
 * Docs: docs/guides/demos.md.
 */

#include <stdbool.h>

//Runs the experiment chosen with ./build.sh DEMO=<name> (list in SConstruct). Called by main()
//after the boot banner, before run_scheduler(): fault demos fire at once, task demos create
//their own tasks. Does nothing in a normal build.
void demo_start(void);

//True unless DEMO=watchdog has stopped feeding after its delay. The blink task uses this.
bool demo_watchdog_feeding(void);

#endif // DEMO_H
