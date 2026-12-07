SECTIONS {
    . = 0x20000000;
    .text : { KEEP(*(.header)) *(.text .text.*) *(.init) *(.fini) }

    . = 0x08000000;
    dataStart = .;
    .rodata : { *(.rodata .rodata.*) }
    .eh_frame : { KEEP(*(.eh_frame)) }
    .gcc_except_table : { *(.gcc_except_table .gcc_except_table.*) }
    .init_array : {
        initArrayStart = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array))
        initArrayEnd = .;
    }
    .tdata : ALIGN(64) { *(.tdata .tdata.*) }
    .tbss : { *(.tbss .tbss.*) *(.tcommon) }
    tlsImage = ADDR(.tdata);
    tlsImageSize = SIZEOF(.tdata);
    tlsSize = ADDR(.tbss) + SIZEOF(.tbss) - ADDR(.tdata);
    .data : { *(.data .data.*) *(.got*) }
    .bss : { *(.bss .bss.*) *(COMMON) }
    . = ALIGN(0x1000);
    imageEnd = .;
    __end__ = .;
    _end = .;
    /DISCARD/ : { *(.note*) *(.comment) }
}
