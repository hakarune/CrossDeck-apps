/* retro.ld for a paged image (CrossDeck's runtime/sdk/paged.ld): the data is
   loaded at address 0, the code and constants stay in app.bin. */
OUTPUT_ARCH(riscv)
ENTRY(_start)

__mem_size = DEFINED(APP_MEM) ? APP_MEM : 131072;
__stack_size = DEFINED(APP_STACK) ? APP_STACK : 12288;
__heap_end = __mem_size - __stack_size;

__cache_size = DEFINED(APP_CACHE) ? APP_CACHE : 32768;

SECTIONS {
  . = 0;
  .header : { KEEP(*(.header)) }
  .data : ALIGN(4) {
    *(.data .data.*)
    *(.sdata .sdata.*)
    . = ALIGN(4);
  }
  __ram_size = .;
  .tdata (NOLOAD) : { *(.tdata .tdata.*) }
  .bss (NOLOAD) : ALIGN(4) {
    *(.bss .bss.*)
    *(.sbss .sbss.*)
    *(COMMON)
  }
  .tbss (NOLOAD) : { *(.tbss .tbss.*) }
  _end = ALIGN(16);
  ASSERT(_end + 2048 <= __heap_end, "app does not fit in APP_MEM")
  .text 0x10000000 : AT(ALIGN(__ram_size, 1024)) {
    *(.text.start)
    *(.text .text.*)
    . = ALIGN(4);
    *(.rodata .rodata.*)
    *(.srodata .srodata.*)
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    KEEP(*(.init_array))
    __init_array_end = .;
    . = ALIGN(4);
  }
  __code_size = SIZEOF(.text);
  /DISCARD/ : {
    *(.comment)
    *(.riscv.attributes)
    *(.eh_frame*)
    *(.gcc_except_table*)
  }
}
