MEMORY { CODE (rx) : ORIGIN = 0, LENGTH = 4M  RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 4M  PSRAM (rwx) : ORIGIN = 0x21000000, LENGTH = 16M }
ENTRY(Reset)
SECTIONS {
 .vec : { KEEP(*(.vec)) } > CODE
 .text : { *(.text*) *(.rodata*) *(.init) *(.fini) . = ALIGN(4); __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > CODE
 .init_array : { __init_array_start = .; KEEP(*(.init_array*)) __init_array_end = .; __preinit_array_start = .; __preinit_array_end = .; __fini_array_start = .; __fini_array_end = .; } > CODE
 .data : { __data_start__ = .; *(.data*) . = ALIGN(4); __data_end__ = .; } > RAM AT > CODE
 __etext = LOADADDR(.data);
 .bss (NOLOAD) : { __bss_start__ = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end__ = .; end = .; __end__ = .; } > RAM
 .psram (NOLOAD) : { *(.psram*) } > PSRAM
}
