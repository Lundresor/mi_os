#!/bin/bash
set -e
B=vendor/bearssl-0.6
mkdir -p bear_obj
rm -f bear_obj/*.o bear_obj/libbearssl.a
flags='-m32 -ffreestanding -O2 -fno-builtin -fno-pie -fno-stack-protector -DBR_USE_URANDOM=0 -DBR_USE_UNIX_TIME=0 -DBR_RDRAND=0 -DBR_SSE2=0 -DBR_i386=0 -DBR_amd64=0 -DBR_AES_X86NI=0 -DBR_AESNI=0 -DBR_PCLMUL=0'
while IFS= read -r f; do
 o="${f#$B/src/}"; o="bear_obj/${o//\//_}.o"
 gcc $flags -Isrc/bear_compat -I"$B/inc" -I"$B/src" -c "$f" -o "$o"
done < <(find "$B/src" -name '*.c' | sort)
ar rcs bear_obj/libbearssl.a bear_obj/*.o
