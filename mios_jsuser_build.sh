#!/bin/bash
set -euo pipefail
D=src/.mios_jsuser_build
mkdir -p "$D"
FLAGS=(-m32 -ffreestanding -Os -nostdlib -fno-builtin -fno-pie -fno-pic -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables -Ivendor/jerryscript-local/include)
for f in mios_js_user mios_js_runtime bear_runtime; do
    gcc "${FLAGS[@]}" -c "src/$f.c" -o "$D/$f.o"
done
gcc -m32 -c src/mios_js_user_entry.S -o "$D/entry.o"
gcc -m32 -c src/mios_js_jump.S -o "$D/jump.o"
ld -m elf_i386 -T src/mios_js_user.ld -o "$D/user.elf" "$D/entry.o" "$D/mios_js_user.o" "$D/mios_js_runtime.o" "$D/bear_runtime.o" "$D/jump.o" vendor/jerryscript-local/jerry_freestanding32.o
if [[ -n $(nm -u "$D/user.elf") ]]; then echo 'Simbolos de usuario sin resolver'; exit 1; fi
[[ $(nm -n "$D/user.elf" | awk '$3=="mjs_entry" {print $1}') == 40000000 ]]
objcopy -O binary -j .text "$D/user.elf" "$D/text.bin"
objcopy -O binary -j .data "$D/user.elf" "$D/data.bin"
gcc -m32 -c src/mios_js_user_blob.S -o "$D/blob.o"
echo 'JerryScript CPL3: imagen independiente enlazada.'
size "$D/user.elf"
