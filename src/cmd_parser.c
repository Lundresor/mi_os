#include "cmd_parser.h"
#include <stdint.h>

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void str_cpy_n(char *dst, const char *src, int n) {
    int i = 0;
    while (src[i] && i < n - 1) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static void apply_short_flags(parsed_cmd_t *out, const char *flags) {
    for (int i = 0; flags[i]; i++) {
        if (flags[i] == 'r') out->flag_r = 1;
        else if (flags[i] == 'f') out->flag_f = 1;
        else if (flags[i] == 'a') out->flag_a = 1;
        else if (flags[i] == 'l') out->flag_l = 1;
    }
}

int parse_command_line(char *line, parsed_cmd_t *out) {
    for (int i = 0; i < (int)sizeof(*out); i++) ((char *)out)[i] = 0;

    char *p = line;
    int raw_argc = 0;
    char *raw_argv[MAX_ARGS];

    while (*p && raw_argc < MAX_ARGS) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;

        char quote = 0;
        if (*p == '"' || *p == '\'') {
            quote = *p++;
        }
        raw_argv[raw_argc++] = p;

        char *w = p;
        while (*p) {
            if (quote) {
                if (*p == quote) { p++; break; }
                if (*p == '\\' && p[1]) { p++; }
                *w++ = *p++;
            } else {
                if (*p == ' ' || *p == '\t') { *p++ = '\0'; break; }
                if (*p == '"' || *p == '\'') { quote = *p++; continue; }
                *w++ = *p++;
            }
        }
        *w = '\0';
    }

    if (raw_argc == 0) return -1;

    if (str_eq(raw_argv[0], "rm-rf")) {
        str_cpy_n(out->cmd, "rm", sizeof(out->cmd));
        out->flag_r = 1;
        out->flag_f = 1;
    } else if (str_eq(raw_argv[0], "rm-r")) {
        str_cpy_n(out->cmd, "rm", sizeof(out->cmd));
        out->flag_r = 1;
    } else {
        str_cpy_n(out->cmd, raw_argv[0], sizeof(out->cmd));
    }

    for (int i = 1; i < raw_argc; i++) {
        if (raw_argv[i][0] == '-' && raw_argv[i][1] != '\0') {
            apply_short_flags(out, raw_argv[i] + 1);
        } else {
            out->argv[out->argc++] = raw_argv[i];
        }
    }
    return 0;
}
