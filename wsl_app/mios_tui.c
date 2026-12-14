
#define _POSIX_C_SOURCE 200809L
#include "mios_tui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <time.h>

static struct termios orig_termios;
static bool raw_active = false;

static void restore_term(void) {
    if (raw_active) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        raw_active = false;
    }
    printf("\033[0m\033[?25h");
    fflush(stdout);
}

static void mios_esperar_ms(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

void tui_init(void) {
    if (isatty(STDIN_FILENO)) {
        tcgetattr(STDIN_FILENO, &orig_termios);
        atexit(restore_term);
        struct termios raw = orig_termios;
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
        raw_active = true;
    }
    tui_clear_black();
}

void tui_shutdown(void) {
    restore_term();
}

void tui_clear_black(void) {
    printf("\033[40;97m\033[2J\033[H\033[?25h");
    fflush(stdout);
}

void tui_print_line(const char *s) {
    printf("\033[40;97m%s\n", s);
    fflush(stdout);
}

void tui_draw_separator(int width) {
    if (width < 20 || width > 120) width = 78;
    printf("\033[40;97m+");
    for (int i = 0; i < width - 2; i++) putchar('-');
    printf("+\n");
    fflush(stdout);
}

void tui_print_banner_header(const OsState *st, const char *module_name) {
    const char *user = (st->current_user_idx >= 0 && st->current_user_idx < st->user_count)
                       ? st->users[st->current_user_idx].username
                       : "invitado";
    printf("\033[40;97m");
    tui_draw_separator(78);
    printf("| SISTEMA: MiOS (WSL Linux TUI)        | USUARIO: %-27s |\n", user);
    printf("| UBICACION: %-24s | MODULO: %-27s |\n", st->cwd, module_name);
    printf("| ESTADO: %-66s |\n", st->state_msg);
    tui_draw_separator(78);
    fflush(stdout);
}

int tui_read_key(void) {
    if (!isatty(STDIN_FILENO)) {
        int ch = getchar();
        if (ch == EOF) return KEY_ENTER;
        if (ch == '\r' || ch == '\n') return KEY_ENTER;
        if (ch == 127 || ch == 8) return KEY_BACKSP;
        return ch;
    }

    unsigned char c = 0;
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if (n <= 0) return KEY_ENTER;

    if (c == '\r' || c == '\n') return KEY_ENTER;
    if (c == 127 || c == 8) return KEY_BACKSP;

    if (c == 0x1B) {
        unsigned char seq[2];
        if (read(STDIN_FILENO, &seq[0], 1) <= 0) return 27;
        if (read(STDIN_FILENO, &seq[1], 1) <= 0) return 27;
        if (seq[0] == '[') {
            switch (seq[1]) {
                case 'A': return KEY_UP;
                case 'B': return KEY_DOWN;
                case 'C': return KEY_RIGHT;
                case 'D': return KEY_LEFT;
            }
        }
        return 27;
    }
    return (int)c;
}

void tui_read_line(const char *prompt, char *buf, size_t cap, OsState *st, const char *module_name) {
    size_t len = 0;
    buf[0] = '\0';

    struct termios saved;
    bool had_raw = raw_active;
    if (had_raw && isatty(STDIN_FILENO)) {
        tcgetattr(STDIN_FILENO, &saved);
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        raw_active = false;
    }

    printf("\033[40;97m%s", prompt);
    fflush(stdout);

    if (fgets(buf, (int)cap, stdin) != NULL) {
        len = strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
            buf[--len] = '\0';
        }
    } else {
        buf[0] = '\0';
    }

    if (had_raw && isatty(STDIN_FILENO)) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved);
        raw_active = true;
    }
    (void)st;
    (void)module_name;
}

static const char *ASCII_LOGO[] = {
    "                %%%%#                                                                       ",
    "               #%%%%%                                                                       ",
    "               #%% *%%#                                                                     ",
    "              #%% * #%%*                                                                    ",
    "             %%% *##*+%%%                                                                   ",
    "            %%% ######*#%%%                                                                 ",
    "           %%% *### ###* %%%                                                                ",
    "          %%% *## %#+###+ %%%        %%%%    #%%%%%%%  *#######+   *#######*   ########*    ",
    "         %%% *##          %%#%%     %%  %%*  ##  #%%#  ###*        *##   ###   ##           ",
    "        *%%# ### %%%%%%%%%%%% %%%  ###  %%%  #%%%%%%*  ###   ####* *##   ###   ########*    ",
    "        %%* ###            %%% %%% %%%%%%%%# #%  %%%#  ###    ###* *##   ###         ##*    ",
    "       #%%* ####################* %%      %% %%   %%%# #########*  *########   ########*    ",
    "                                                                                            ",
    NULL
};

void boot_screen_run(OsState *st) {
    const char *steps[] = {
        "Inicializando sistema operativo...",
        "Comprobando memoria...",
        "Inicializando sistema de archivos...",
        "Cargando modulos del sistema...",
        "Inicializando servicios de red...",
        "Sistema operativo iniciado correctamente."
    };
    const int num_steps = 6;

    for (int step = 0; step < num_steps; step++) {
        tui_clear_black();
        printf("\033[40;97m");
        printf("==============================================================================\n");
        printf("                     MiOS - SISTEMA OPERATIVO EN WSL LINUX                  \n");
        printf("==============================================================================\n\n");

        for (int i = 0; ASCII_LOGO[i] != NULL; i++) {
            printf("%s\n", ASCII_LOGO[i]);
        }
        printf("\n");

        for (int s = 0; s <= step; s++) {
            printf("  [OK] %s\n", steps[s]);
        }
        for (int s = step + 1; s < num_steps; s++) {
            printf("  [..] %s\n", steps[s]);
        }

        int pct = ((step + 1) * 100) / num_steps;
        int bar_w = 50;
        int filled = (pct * bar_w) / 100;
        printf("\n  Progreso de arranque: [");
        for (int b = 0; b < bar_w; b++) {
            putchar(b < filled ? '#' : '-');
        }
        printf("] %3d%%\n", pct);
        fflush(stdout);

        mios_esperar_ms(1670);
    }

    snprintf(st->state_msg, sizeof(st->state_msg), "Sistema operativo iniciado correctamente");
    mios_esperar_ms(300);
}
