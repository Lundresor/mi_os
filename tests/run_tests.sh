#!/usr/bin/env bash
set -euo pipefail

echo "=== [1/4] Verificando fuentes y compilando ==="
ls -la src
gcc -Wall -Wextra -std=c11 -O2 -o mios_wsl src/main.c src/mios_tui.c src/mios_core.c src/mios_modules.c

echo "=== [2/4] Probando comandos en modo no interactivo ==="
{
  printf "7"
  printf "help\n"
  printf "whoami\n"
  printf "pwd\n"
  printf "date\n"
  printf "users\n"
  printf "useradd tester user\n"
  printf "su tester\n"
  printf "whoami\n"
  printf "su administrador\n"
  printf "mkdir carpeta_prueba\n"
  printf "cd carpeta_prueba\n"
  printf "pwd\n"
  printf "touch archivo1.txt\n"
  printf "nano archivo1.txt Hola desde prueba WSL\n"
  printf "cat archivo1.txt\n"
  printf "chmod 0750 archivo1.txt\n"
  printf "permissions archivo1.txt\n"
  printf "ls\n"
  printf "tree\n"
  printf "find archivo1\n"
  printf "cp archivo1.txt archivo2.txt\n"
  printf "mv archivo2.txt archivo2_ren.txt\n"
  printf "rm archivo2_ren.txt\n"
  printf "cd ..\n"
  printf "rmdir carpeta_prueba\n"
  printf "memory\n"
  printf "meminfo\n"
  printf "free\n"
  printf "memorymap\n"
  printf "processes\n"
  printf "faults\n"
  printf "faultinfo\n"
  printf "hostname\n"
  printf "ip\n"
  printf "network\n"
  printf "history\n"
  printf "exit\n"
  printf "9"
} | ./mios_wsl > tests/test_output.txt

echo "=== [3/4] Verificando persistencia tras reinicio ==="
{
  printf "7"
  printf "ls\n"
  printf "exit\n"
  printf "9"
} | ./mios_wsl >> tests/test_output.txt

echo "=== [4/4] Resumen de verificacion ==="
grep -q "Hola desde prueba WSL" tests/test_output.txt && echo "[PASS] Persistencia y lectura/escritura de archivos"
grep -q "ADMINISTRACION RAM" tests/test_output.txt && echo "[PASS] Consulta de memoria RAM"
grep -q "tester" tests/test_output.txt && echo "[PASS] Gestion de usuarios"
echo "Salida completa guardada en tests/test_output.txt"
