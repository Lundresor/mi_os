.section .rodata.mjs_blob,"a",@progbits
.balign 4096
.global mjs_blob_start,mjs_blob_end,mjs_data_start,mjs_data_end
mjs_blob_start:
.incbin "src/.mios_jsuser_build/text.bin"
.balign 4096,0
mjs_blob_end:
mjs_data_start:
.incbin "src/.mios_jsuser_build/data.bin"
mjs_data_end:
.section .note.GNU-stack,"",@progbits
