#define _POSIX_C_SOURCE 200809L
#include "mios_tui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static OsState *g_state_ptr = NULL;

static void sig_handler(int sig) {
    const char *fname = (sig == SIGSEGV) ? "SIGSEGV (Violacion de segmento)" : "SIGBUS (Error de bus)";
    if (g_state_ptr) {
        os_record_fault(g_state_ptr, "mios_wsl", "signal_frame", fname, "Capturado", true);
        os_state_save(g_state_ptr);
    }
    tui_shutdown();
    fprintf(stderr, "\n[MiOS] Senal de memoria capturada: %s\n", fname);
    _exit(128 + sig);
}

static const char *MENU_ITEMS[9] = {
    "1. Administracion de usuarios y permisos",
    "2. Administracion de memoria RAM",
    "3. Tabla de fallos de memoria",
    "4. Sistema de archivos",
    "5. Ejecucion de scripts",
    "6. Administracion de red",
    "7. Terminal de comandos",
    "8. Informacion del sistema",
    "9. Apagar o salir del sistema operativo"
};

static void draw_main_menu(const OsState *st, int selected) {
    tui_clear_black();
    tui_print_banner_header(st, "MENU PRINCIPAL");
    tui_print_line("Navegacion: [Flecha Arriba/Abajo/Izq/Der] mover | [Enter] seleccionar | [Backspace] volver");
    tui_draw_separator(78);

    for (int i = 0; i < 9; i++) {
        if (i == selected) {
            printf("\033[40;97m  >>> %-71s <<<\n", MENU_ITEMS[i]);
        } else {
            printf("\033[40;97m      %-72s\n", MENU_ITEMS[i]);
        }
    }
    tui_draw_separator(78);
    fflush(stdout);
}

int main(void) {
    OsState state;
    g_state_ptr = &state;

    signal(SIGSEGV, sig_handler);
    signal(SIGBUS, sig_handler);

    os_state_load(&state);
    tui_init();
    boot_screen_run(&state);

    int selected = 0;
    snprintf(state.state_msg, sizeof(state.state_msg), "En menu principal");

    while (1) {
        draw_main_menu(&state, selected);
        int key = tui_read_key();

        if (key == KEY_UP || key == KEY_LEFT) {
            selected = (selected + 8) % 9;
        } else if (key == KEY_DOWN || key == KEY_RIGHT) {
            selected = (selected + 1) % 9;
        } else if (key == KEY_BACKSP) {
            selected = 0;
        } else if (key == KEY_ENTER || (key >= '1' && key <= '9')) {
            if (key >= '1' && key <= '9') {
                selected = key - '1';
            }
            switch (selected) {
                case 0: module_users_menu(&state); break;
                case 1: module_memory_menu(&state); break;
                case 2: module_faults_menu(&state); break;
                case 3: module_fs_menu(&state); break;
                case 4: module_scripts_menu(&state); break;
                case 5: module_network_menu(&state); break;
                case 6: module_shell_run(&state); break;
                case 7: module_sysinfo_view(&state); break;
                case 8:
                    snprintf(state.state_msg, sizeof(state.state_msg), "Apagando sistema");
                    os_state_save(&state);
                    tui_clear_black();
                    tui_print_line("Apagando MiOS... Hasta pronto.");
                    tui_shutdown();
                    return 0;
            }
            snprintf(state.state_msg, sizeof(state.state_msg), "En menu principal");
        }
    }
}
