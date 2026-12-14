#ifndef MIOS_KBD_H
#define MIOS_KBD_H

#include <stdint.h>

typedef struct {
    char normal;
    char shift;
    char altgr;
    uint8_t is_alpha;
} key_map_entry_t;

void kbd_init(void);
void kbd_handle_scancode(uint8_t sc);
int  kbd_getchar_blocking(void);
void kbd_readline(char *out, uint32_t max_len, int echo_char);

#endif
