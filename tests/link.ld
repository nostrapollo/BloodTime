/* Execution harness only. No MCUboot header, vector table or reset handler. */
ENTRY(from_cpp)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x10000, LENGTH = 0x60000
    RAM   (rw)  : ORIGIN = 0x20000000, LENGTH = 64K
}
SECTIONS {
    .text : { *(.text*) *(.rodata*) } > FLASH
    .ARM.exidx : { *(.ARM.exidx*) } > FLASH
    .data : { *(.data*) } > RAM
    .bss (NOLOAD) : { *(.bss*) } > RAM
}
