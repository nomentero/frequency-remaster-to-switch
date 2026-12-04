SECTIONS {
    . = 0x10000000;
    .text : { KEEP(*(.header)) *(.text*) }
    . = ALIGN(0x1000);
    rodataStart = .;
    .rodata : { *(.rodata*) }
    . = ALIGN(0x1000);
    dataStart = .;
    .data : { *(.data*) *(.got*) }
    .bss : { *(.bss*) *(COMMON) }
    . = ALIGN(0x1000);
    imageEnd = .;
    /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) }
}
