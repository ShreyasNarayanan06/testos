OUTPUT_FORMAT("elf32-littleriscv", "elf32-littleriscv", "elf32-littleriscv")
OUTPUT_ARCH("riscv")
ENTRY(_start)

MEMORY {
    RAM (rwx) : ORIGIN = 0x00000000, LENGTH = 0x40000
}

PHDRS {
    text   PT_LOAD;
    rodata PT_LOAD;
    data   PT_LOAD;
    bss    PT_LOAD;
}

SECTIONS {
    PROVIDE(_ram = ORIGIN(RAM));
    PROVIDE(_ram_end = ORIGIN(RAM) + LENGTH(RAM));

    .text ALIGN(ORIGIN(RAM), 32) : AT(ALIGN(ORIGIN(RAM), 32)) {
        PROVIDE(_ftext = .);
        KEEP(*(.text.boot))
        *(.text.init)
        *(.text .text.* .gnu.linkonce.t.*)
        PROVIDE(_etext = .);
        . += 0x40;
    } >RAM :text

    .rodata ALIGN(ADDR(.text) + SIZEOF(.text), 32) : AT(ALIGN(LOADADDR(.text) + SIZEOF(.text), 32)) {
        *(.rodata .rodata.* .gnu.linkonce.r.*)
    } >RAM :rodata

    .srodata ALIGN(ADDR(.rodata) + SIZEOF(.rodata), 32) : AT(ALIGN(LOADADDR(.rodata) + SIZEOF(.rodata), 32)) {
        *(.srodata.cst16 .srodata.cst8 .srodata.cst4 .srodata.cst2 .srodata.*)
    } >RAM :rodata

    .data ALIGN(ADDR(.srodata) + SIZEOF(.srodata), 32) : AT(ALIGN(LOADADDR(.srodata) + SIZEOF(.srodata), 32)) {
        *(.data .data.* .gnu.linkonce.d.*)
    } >RAM :data

    .sdata ALIGN(ADDR(.data) + SIZEOF(.data), 32) : AT(ALIGN(LOADADDR(.data) + SIZEOF(.data), 32)) {
        *(.sdata .sdata.* .gnu.linkonce.s.*)
    } >RAM :data

    .bss ALIGN(ADDR(.sdata) + SIZEOF(.sdata), 32) : AT(ALIGN(LOADADDR(.sdata) + SIZEOF(.sdata), 32)) ALIGN(8) {
        PROVIDE(_fbss = .);
        PROVIDE(__global_pointer$ = . + 0x7C0);
        *(.sbss .sbss.* .gnu.linkonce.sb.*)
        *(.bss .bss.* .gnu.linkonce.b.*)
        *(COMMON)
        . = ALIGN(8);
        PROVIDE(_ebss = .);
    } >RAM :bss

    PROVIDE(_end = .);
    PROVIDE(_heap_start = ALIGN(_ebss, 8));
    PROVIDE(_stack_top = ORIGIN(RAM) + LENGTH(RAM) - 16);
    PROVIDE(_heap_end = _stack_top - 0x2000);

    .check : {
        ASSERT(_heap_end >= (_heap_start + 0x2000), "Error: Not enough RAM for heap and stack");
    }
}
