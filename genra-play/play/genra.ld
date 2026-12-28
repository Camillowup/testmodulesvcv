/* SPDX-License-Identifier: MIT
 * GENRA PLAY's link script: libplay's app.ld (MIT, see README), with the DSP in the two fast RAM windows, no video window,
 * and the rest of the SDRAM as one block for samples (not zeroed at the start). */
MEMORY
{
    FLASH     (rx)  : ORIGIN = 0x00000000, LENGTH = 2M
    SRAM      (rwx) : ORIGIN = 0x20000000, LENGTH = 192K
    SRAM_L    (rwx) : ORIGIN = 0x1FFF0800, LENGTH = 0x77F0
    SRAM_L_HI (rwx) : ORIGIN = 0x1FFF8040, LENGTH = 0x7FC0
    SDRAM     (rwx) : ORIGIN = 0x70000000, LENGTH = 32M
}

_stack_top = ORIGIN(SRAM) + LENGTH(SRAM);

ENTRY(ResetHandler)

SECTIONS
{
    .vector_table 0x00000000 : { KEEP(*(.vector_table)) } > FLASH
    .entry 0x000001D0 : { KEEP(*(.entry)) } > FLASH
    .flash_config 0x00000400 : { KEEP(*(.flash_config)) } > FLASH
    /* Image identity word, patched by tools/make_app_image.py. */
    .app_id 0x00000410 : { KEEP(*(.app_id)) } > FLASH
    .text : {
        *(EXCLUDE_FILE(*Dsp.o) .text*)
        *(EXCLUDE_FILE(*Dsp.o) .rodata*)
        . = ALIGN(4);
    } > FLASH

    /* Executable code/data in SRAM_L.  The load image stays in flash; the
     * startup copy runs after .bss is cleared and before hal_init(). */
    .ramfunc : ALIGN(4) {
        _sramfunc = .;
        KEEP(*(.ramfunc))
        KEEP(*(.ramfunc.*))
        *Dsp.o(.text._ZN2gp3Dsp6renderEPfS1_ .text._ZN3gfm*6renderEPf)
        . = ALIGN(4);
        _eramfunc = .;
    } > SRAM_L AT > FLASH
    _sramfunc_load = LOADADDR(.ramfunc);

    /* Second executable window, above the 20-word boot/fault record.  It is
     * a separate output section, so an app opts in with
     * __attribute__((section(".ramfunc_hi"))). */
    .ramfunc_hi : ALIGN(4) {
        _sramfunc_hi = .;
        KEEP(*(.ramfunc_hi))
        KEEP(*(.ramfunc_hi.*))
        *Dsp.o(.text* .rodata*)
        . = ALIGN(4);
        _eramfunc_hi = .;
    } > SRAM_L_HI AT > FLASH
    _sramfunc_hi_load = LOADADDR(.ramfunc_hi);

    _sidata = LOADADDR(.data);
    .data : ALIGN(4) {
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        LONG(0);                 /* keep .data non-empty for objcopy */
        _edata = .;
    } > SRAM AT > FLASH

    /* SDRAM state.  NOLOAD: startup must not copy these from flash; it
     * zeroes _ssdram_bss.._esdram_bss after hal_init() (SDRAM is up only
     * then). */
    .sdram_bss (NOLOAD) : ALIGN(8) {
        _ssdram_bss = .;
        *(.sdram_bss)
        *(.sdram_bss.*)
        . = ALIGN(8);
        _esdram_bss = .;
    } > SDRAM

    /* The samples: whatever was there, nothing reads it before it is written. */
    .sdram_pool (NOLOAD) : ALIGN(32) {
        *(.sdram_pool)
        _esdram_pool = .;
    } > SDRAM

    .bss (NOLOAD) : ALIGN(4) {
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        end = .;
        _end = .;
    } > SRAM

    ASSERT(ADDR(.entry) == 0x000001D0, "entry must be at 0x1D0")
    ASSERT(ADDR(.flash_config) == 0x00000400, "FCFG must be at 0x400")
    ASSERT(SIZEOF(.flash_config) == 16, "FCFG must be 16 bytes")
    ASSERT(ADDR(.app_id) == 0x00000410, "app id must be at 0x410")
    ASSERT(SIZEOF(.app_id) == 4, "app id must be one word")
    ASSERT(ADDR(.text) >= 0x00000414, "text overlaps the app id at 0x410")
    ASSERT(_sramfunc >= 0x1FFF0800, ".ramfunc overlaps the USB BDT")
    ASSERT(_eramfunc <= 0x1FFF7FF0, ".ramfunc overflows into the boot record")
    ASSERT(_sramfunc_hi >= 0x1FFF8040, ".ramfunc_hi overlaps the boot record")
    ASSERT(_esdram_pool <= 0x72000000, "the samples run past the SDRAM")
    ASSERT(_stack_top - _ebss >= 44K, "too little stack")

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes*) }
}
