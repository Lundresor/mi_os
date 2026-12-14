#!/bin/bash
set -e

echo "[1/5] Compilando ensamblador..."
nasm -f elf32 src/boot.asm -o src/boot.o

echo "[2/5] Compilando codigo C..."

CFLAGS="-m32 -ffreestanding -Os -nostdlib -fno-builtin -fno-pie -fno-stack-protector"

bash bear_build.sh
gcc $CFLAGS -Isrc/bear_compat -Ivendor/bearssl-0.6/inc -c src/kernel.c -o src/kernel.o
gcc $CFLAGS -c src/teclado.c -o src/teclado.o
gcc $CFLAGS -c src/cmd_parser.c -o src/cmd_parser.o
gcc $CFLAGS -c src/vfs.c -o src/vfs.o

gcc $CFLAGS -c src/bear_runtime.c -o src/bear_runtime.o

echo "[3/5] Enlazando piezas..."

ld -m elf_i386 -T linker.ld -o src/kernel.bin \
    src/boot.o \
    src/kernel.o \
    src/teclado.o \
    src/cmd_parser.o \
    src/vfs.o \
    src/bear_runtime.o \
    bear_obj/libbearssl.a

echo "[4/5] Preparando estructura ISO..."

mkdir -p iso/boot
strip --strip-all -o iso/boot/kernel.bin src/kernel.bin

echo "[5/5] Generando imagen ISO final..."

grub-mkrescue -o mios.iso iso

echo "Exito! Archivo mios.iso generado correctamente."

