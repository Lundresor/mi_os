ENTRY(mjs_entry)
SECTIONS {
 . = 0x40000000;
 .text : { *(.entry) *(.text .text.*) *(.rodata .rodata.*) }
 ASSERT(. <= 0x40080000, "User engine text exceeds 512 KiB")
 . = 0x40081000;
 .data : { *(.data .data.*) }
 .bss ALIGN(16) (NOLOAD) : { *(COMMON) *(.bss .bss.*) }
 ASSERT(. <= 0x40108000, "User engine data exceeds 544 KiB including mailbox")
 /DISCARD/ : { *(.eh_frame*) *(.note*) *(.comment*) *(.debug*) *(.gcc_except_table*) }
}
