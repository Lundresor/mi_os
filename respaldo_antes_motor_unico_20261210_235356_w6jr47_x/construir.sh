#!/bin/bash
set -e

echo "[1/5] Compilando ensamblador..."
nasm -f elf32 src/boot.asm -o src/boot.o

echo "[2/5] Compilando codigo C..."

PROFILE=${MIOS_RAM_PROFILE:-16}
case "$PROFILE" in 16|32) ;; *) echo "Perfil RAM invalido (16 o 32)"; exit 1;; esac
CFLAGS="-m32 -ffreestanding -Os -nostdlib -fno-builtin -fno-pie -fno-stack-protector -DMIOS_RAM_PROFILE=$PROFILE"
echo "Perfil RAM: $PROFILE MiB"

bash bear_build.sh
gcc $CFLAGS -Ivendor/jerryscript-local/include -Isrc/bear_compat -Ivendor/bearssl-0.6/inc -c src/kernel.c -o src/kernel.o
gcc $CFLAGS -c src/teclado.c -o src/teclado.o
gcc $CFLAGS -c src/cmd_parser.c -o src/cmd_parser.o
gcc $CFLAGS -c src/vfs.c -o src/vfs.o

gcc $CFLAGS -c src/bear_runtime.c -o src/bear_runtime.o

gcc $CFLAGS -Ivendor/jerryscript-local/include -c src/mios_js_runtime.c -o src/mios_js_runtime.o
gcc -m32 -c src/mios_js_jump.S -o src/mios_js_jump.o

bash mios_jsuser_build.sh

echo "[3/5] Enlazando piezas..."

ld -m elf_i386 -T linker.ld -o src/kernel.bin \
    src/boot.o \
    src/kernel.o \
    src/teclado.o \
    src/cmd_parser.o \
    src/vfs.o \
    src/bear_runtime.o \
    src/mios_js_runtime.o \
    src/mios_js_jump.o \
    src/.mios_jsuser_build/blob.o \
    vendor/jerryscript-local/jerry_freestanding32.o \
    bear_obj/libbearssl.a

echo "[4/5] Preparando estructura ISO..."

mkdir -p iso/boot
strip --strip-all -o iso/boot/kernel.bin src/kernel.bin

echo "[5/5] Generando imagen ISO final..."

grub-mkrescue -o mios.iso iso

echo "Exito! Archivo mios.iso generado correctamente."

