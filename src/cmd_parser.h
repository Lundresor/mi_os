#ifndef MIOS_CMD_PARSER_H
#define MIOS_CMD_PARSER_H

#define MAX_ARGS 32

typedef struct {
    char cmd[32];
    char *argv[MAX_ARGS];
    int argc;
    int flag_r;
    int flag_f;
    int flag_a;
    int flag_l;
} parsed_cmd_t;

int parse_command_line(char *line, parsed_cmd_t *out);

#endif
