/*
 * Linker script for NUCLEO-H753ZI (STM32H753ZIT6)
 *
 *   FLASH   2 MB   @ 0x08000000   code + vector table + .data load image
 *   DTCM  128 KB   @ 0x20000000   stack, .data, .bss (CPU only, fastest)
 *   D2    288 KB   @ 0x10000000   .luma_buffer (CPU only, cacheable)
 *   AXI   512 KB   @ 0x24000000   .dma_buffer (DCMI DMA, non-cacheable MPU)
 *
 * The DCMI/DMA raw field buffer must be in AXI SRAM because the MPU marks it
 * non-cacheable. The extracted luma plane is only touched by the CPU and is
 * placed in D2 SRAM to keep DTCM free for the stack.
 */
ENTRY(Reset_Handler)

_Min_Heap_Size  = 0x200;    /* not used; keeps newlib happy if linked       */
_Min_Stack_Size = 0x2000;   /* 8 KB stack in DTCM                           */

MEMORY
{
  FLASH   (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
  DTCMRAM (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
  D2SRAM  (xrw) : ORIGIN = 0x10000000, LENGTH = 288K
  AXISRAM (xrw) : ORIGIN = 0x24000000, LENGTH = 512K
}

/* Highest address of the main stack (stack grows down). */
_estack = ORIGIN(DTCMRAM) + LENGTH(DTCMRAM);

SECTIONS
{
  /* Vector table must be the first thing in flash. */
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
  } >FLASH

  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.glue_7)
    *(.glue_7t)
    *(.eh_frame)

    KEEP(*(.init))
    KEEP(*(.fini))

    . = ALIGN(4);
    _etext = .;
  } >FLASH

  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
  } >FLASH

  .ARM.extab :
  {
    *(.ARM.extab* .gnu.linkonce.armextab.*)
  } >FLASH

  .ARM :
  {
    . = ALIGN(4);
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
    . = ALIGN(4);
  } >FLASH

  .preinit_array :
  {
    . = ALIGN(4);
    PROVIDE_HIDDEN(__preinit_array_start = .);
    KEEP(*(.preinit_array*))
    PROVIDE_HIDDEN(__preinit_array_end = .);
    . = ALIGN(4);
  } >FLASH

  .init_array :
  {
    . = ALIGN(4);
    PROVIDE_HIDDEN(__init_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    PROVIDE_HIDDEN(__init_array_end = .);
    . = ALIGN(4);
  } >FLASH

  .fini_array :
  {
    . = ALIGN(4);
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array*))
    PROVIDE_HIDDEN(__fini_array_end = .);
    . = ALIGN(4);
  } >FLASH

  /* Initialised data: runs from DTCM, initialisers stored in flash. */
  _sidata = LOADADDR(.data);

  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)
    *(.RamFunc)
    *(.RamFunc*)
    . = ALIGN(4);
    _edata = .;
  } >DTCMRAM AT> FLASH

  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } >DTCMRAM

  /* Stack/heap reservation, also catches DTCM overflow at link time. */
  ._user_heap_stack (NOLOAD) :
  {
    . = ALIGN(8);
    PROVIDE(end = .);
    PROVIDE(_end = .);
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >DTCMRAM

  /* Raw BT.656 field written by DMA2 Stream3. Must stay non-cacheable. */
  .dma_buffer (NOLOAD) :
  {
    . = ALIGN(32);
    *(.dma_buffer)
    *(.dma_buffer*)
    . = ALIGN(32);
  } >AXISRAM

  /* Extracted 720x288 luma plane, CPU-only. */
  .luma_buffer (NOLOAD) :
  {
    . = ALIGN(32);
    *(.luma_buffer)
    *(.luma_buffer*)
    . = ALIGN(32);
  } >D2SRAM

  /DISCARD/ :
  {
    libc.a ( * )
    libm.a ( * )
    libgcc.a ( * )
  }

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
