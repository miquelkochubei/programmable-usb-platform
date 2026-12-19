/* STM32U5A5RJT6, internal Flash boot, TrustZone disabled. Use only SRAM1. */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 4096K
    SRAM1 (rw) : ORIGIN = 0x20000000, LENGTH = 768K
}

_estack = ORIGIN(SRAM1) + LENGTH(SRAM1);
_sstack = _estack - (DEFINED(__usb_diag) ? 0x2000 : 0x400);

SECTIONS
{
    .isr_vector ORIGIN(FLASH) :
    {
        KEEP(*(.isr_vector))
    } > FLASH

    .text :
    {
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    } > FLASH

    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    .data :
    {
        _sdata = .;
        *(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > SRAM1 AT> FLASH
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        _sbss = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > SRAM1
}

ASSERT(SIZEOF(.isr_vector) == 1024, "Expected a full 1 KiB vector block")
ASSERT((_estack & 7) == 0, "Cortex-M stack must be 8-byte aligned")
ASSERT(_ebss <= _sstack, "SRAM1 data overlaps the reserved stack")
