ENTRY(reset)
MEMORY {
    APP (rx) : ORIGIN = 0x08010000, LENGTH = 64K
    SRAM (rw) : ORIGIN = 0x20000000, LENGTH = 96K
}
SECTIONS {
    .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } > APP
    .data : { _data = .; *(.data*) . = ALIGN(4); _edata = .; } > SRAM AT > APP
    .bss (NOLOAD) : { _bss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > SRAM
    _idata = LOADADDR(.data);
    ASSERT(SIZEOF(.data) + SIZEOF(.bss) < 80K, "Reserve 16K stack")
}
