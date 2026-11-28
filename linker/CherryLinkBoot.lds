/* Linker script for CherryLink Bootloader (8 KB at 0x08000000) */

ENTRY(Reset_Handler)

stack_size        = 0x00000400;
heap_size         = 0x00000200;
m_vector_ram_size = 0x00000400;

MEMORY
{
    m_boot (RX) : ORIGIN = 0x08000000, LENGTH = 0x00002000
    m_data (RW) : ORIGIN = 0x20000000, LENGTH = 0x00008000
}

SECTIONS
{
    .interrupts :
    {
        . = ALIGN(4);
        KEEP(*(.vectors))
        . = ALIGN(4);
    } > m_boot

    .text :
    {
        . = ALIGN(4);
        *(.text)
        *(.text*)
        *(.rodata)
        *(.rodata*)
        *(.init)
        *(.fini)
        *(.eh_frame)
        . = ALIGN(4);
    } > m_boot

    .ARM :
    {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > m_boot

    _sidata = .;

    .interrupts_ram (NOLOAD) :
    {
        . = ALIGN(4);
        . += m_vector_ram_size;
        . = ALIGN(4);
    } > m_data

    .data : AT(_sidata)
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > m_data

    _eidata = _sidata + (_edata - _sdata);

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > m_data

    .heap (NOLOAD) :
    {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        PROVIDE(__end = .);
        . += heap_size;
        . = ALIGN(8);
        __HeapLimit = .;
    } > m_data

    __StackTop   = ORIGIN(m_data) + LENGTH(m_data);
    __StackLimit = __StackTop - stack_size;
    PROVIDE(__stack = __StackTop);

    .stack __StackLimit (NOLOAD) :
    {
        . = ALIGN(8);
        . += stack_size;
    } > m_data

    .ARM.attributes 0 : { *(.ARM.attributes) }

    ASSERT(_eidata <= ORIGIN(m_boot) + LENGTH(m_boot), "Bootloader overflowed 8 KB flash partition")
    ASSERT(__StackLimit >= __HeapLimit, "region m_data overflowed with stack and heap")
}
