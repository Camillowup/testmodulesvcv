/* SPDX-License-Identifier: GPL-3.0-only */
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
extern uint32_t __etext[], __data_start__[], __data_end__[], __bss_start__[], __bss_end__[];
extern int main(void); extern void initialise_monitor_handles(void);
void _init(void) {} void _fini(void) {}
void Reset(void) {
	*(volatile uint32_t*) 0xE000ED88 |= 0xF << 20; __asm volatile("dsb\nisb");
	memcpy(__data_start__, __etext, (char*) __data_end__ - (char*) __data_start__); memset(__bss_start__, 0, (char*) __bss_end__ - (char*) __bss_start__);
	initialise_monitor_handles(); exit(main());
}
static void Bad(void) { exit(99); }
__attribute__((section(".vec"), used)) static void (*const V[16])(void) = { (void (*)(void)) 0x20400000, Reset, Bad, Bad, Bad, Bad, Bad };
