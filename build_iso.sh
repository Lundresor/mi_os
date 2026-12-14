#!/usr/bin/env bash
set -euo pipefail

BUILD_DIR="build"
ISO_DIR="$BUILD_DIR/iso"
mkdir -p "$BUILD_DIR" "$ISO_DIR/boot/grub"

CFLAGS="-m32 -ffreestanding -fno-builtin -fno-pie -fno-stack-protector -nostdlib -Wall -Wextra -Isrc"

nasm -f elf32 src/boot.asm -o "$BUILD_DIR/boot.o"

for src_c in src/*.c; do
    obj_c="$BUILD_DIR/$(basename "${src_c%.c}.o")"
    gcc $CFLAGS -c "$src_c" -o "$obj_c"
done

ld -m elf_i386 -T linker.ld "$BUILD_DIR"/*.o -o "$ISO_DIR/boot/kernel.bin"

cat > "$ISO_DIR/boot/grub/grub.cfg" << 'GRUBEOF'
set timeout=0
set default=0

menuentry "MiOS (x86 Multiboot)" {
    multiboot /boot/kernel.bin
    boot
}
GRUBEOF

grub-mkrescue -o "$BUILD_DIR/mios.iso" "$ISO_DIR"
echo "ISO generada en $BUILD_DIR/mios.iso"
