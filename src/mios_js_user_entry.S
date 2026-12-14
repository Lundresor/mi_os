.section .entry,"ax",@progbits
.global mjs_entry
mjs_entry:
    cld
    call mjs_user_main
    int $0x81
    ud2
.section .note.GNU-stack,"",@progbits
