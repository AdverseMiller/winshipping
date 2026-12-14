ENTRY(_start)
PHDRS {
    code PT_LOAD FLAGS(5);
    readonly PT_LOAD FLAGS(4);
    writable PT_LOAD FLAGS(6);
}
SECTIONS {
    . = 0;
    .text : { *(.text.start) *(.text .text.*) } :code
    . = ALIGN(0x100);
    .rodata : { *(.rodata .rodata.*) } :readonly
    .dynsym : { *(.dynsym) } :readonly
    .dynstr : { *(.dynstr) } :readonly
    .gnu.hash : { *(.gnu.hash) } :readonly
    . = ALIGN(8);
    .dynamic : { *(.dynamic) } :writable
    . = ALIGN(16);
    .bss : { *(.bss .bss.*) *(COMMON) } :writable
    /DISCARD/ : { *(.eh_frame .eh_frame.*) *(.note.*) *(.comment) }
}
