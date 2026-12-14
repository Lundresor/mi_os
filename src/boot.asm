BITS 32

SECTION .multiboot
align 4
    dd 0x1BADB002              ; Magic Multiboot
    dd 0x00000003              ; Flags: align modules + memory info (mem_lower/upper + mmap)
    dd -(0x1BADB002 + 0x00000003)

SECTION .bss
align 16
stack_bottom:
    resb 131072
stack_top:

SECTION .text
global _start
extern kernel_main

_start:
    cli
    mov esp, stack_top
    push ebx                   ; Puntero a multiboot_info_t
    push eax                   ; Magic 0x2BADB002
    call kernel_main

.hang:
    hlt
    jmp .hang
