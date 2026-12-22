/* The runtime's flat image (CrossDeck's runtime/sdk/app.ld) with the tables
   C++ start-up needs. What is left between _end and the stack is the heap. */
OUTPUT_ARCH(riscv)
ENTRY(_start)

__mem_size = DEFINED(APP_MEM) ? APP_MEM : 131072;
__stack_size = DEFINED(APP_STACK) ? APP_STACK : 12288;
__heap_end = __mem_size - __stack_size;

SECTIONS {
  . = 0;
  .header : { KEEP(*(.header)) }
  .text : ALIGN(4) {
    *(.text.start)
    *(.text .text.*)
  }
  .rodata : ALIGN(4) {
    *(.rodata .rodata.*)
    *(.srodata .srodata.*)
  }
  .init_array : ALIGN(4) {
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    KEEP(*(.init_array))
    __init_array_end = .;
  }
  .data : ALIGN(4) {
    *(.data .data.*)
    *(.sdata .sdata.*)
  }
  .tdata : { *(.tdata .tdata.*) }
  .bss : ALIGN(4) {
    *(.bss .bss.*)
    *(.sbss .sbss.*)
    *(COMMON)
  }
  .tbss : { *(.tbss .tbss.*) }
  _end = ALIGN(16);
  ASSERT(_end + 2048 <= __heap_end, "app does not fit in APP_MEM")
  /DISCARD/ : {
    *(.comment)
    *(.riscv.attributes)
    *(.eh_frame*)
    *(.gcc_except_table*)
  }
}
