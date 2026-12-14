#include "kbd.h"

static uint8_t shift_pressed = 0;
static uint8_t capslock_active = 0;
static uint8_t altgr_pressed = 0;
static uint8_t e0_prefix = 0;

static const key_map_entry_t sc1_map[128] = {
    [0x02] = {'1', '!', 0, 0},
    [0x03] = {'2', '"', '@', 0},
    [0x04] = {'3', '.', '#', 0},
    [0x0C] = {'-', '_', 0, 0},
    [0x0D] = {'=', '+', 0, 0},
    [0x10] = {'q', 'Q', 0, 1},
    [0x11] = {'w', 'W', 0, 1},
    [0x12] = {'e', 'E', 0, 1},
    [0x13] = {'r', 'R', 0, 1},
    [0x26] = {'l', 'L', 0, 1},
    [0x27] = {';', ':', 0, 0},
    [0x28] = {'\'', '"', 0, 0},
    [0x33] = {',', ';', 0, 0},
    [0x34] = {'.', ':', 0, 0},
    [0x35] = {'/', '?', 0, 0},
    [0x39] = {' ', ' ', 0, 0},
};

#define KBD_BUF_SZ 256
static volatile char kbd_buf[KBD_BUF_SZ];
static volatile uint32_t kbd_head = 0, kbd_tail = 0;

static void push_char(char c) {
    if (!c) return;
    uint32_t next = (kbd_head + 1) % KBD_BUF_SZ;
    if (next != kbd_tail) {
        kbd_buf[kbd_head] = c;
        kbd_head = next;
    }
}

void kbd_init(void) {
    shift_pressed = 0;
    capslock_active = 0;
    altgr_pressed = 0;
    e0_prefix = 0;
    kbd_head = 0;
    kbd_tail = 0;
}

void kbd_handle_scancode(uint8_t sc) {
    if (sc == 0xE0) {
        e0_prefix = 1;
        return;
    }

    uint8_t released = (sc & 0x80) != 0;
    uint8_t code = sc & 0x7F;

    if (e0_prefix) {
        if (code == 0x38) {
            altgr_pressed = released ? 0 : 1;
        }
        e0_prefix = 0;
        return;
    }

    if (code == 0x2A || code == 0x36) {
        shift_pressed = released ? 0 : 1;
        return;
    }
    if (code == 0x3A && !released) {
        capslock_active = !capslock_active;
        return;
    }

    if (released) return;

    key_map_entry_t e = sc1_map[code];
    if (altgr_pressed && e.altgr) {
        push_char(e.altgr);
        return;
    }

    if (e.is_alpha) {
        int upper = (shift_pressed ? 1 : 0) ^ (capslock_active ? 1 : 0);
        push_char(upper ? e.shift : e.normal);
    } else {
        push_char(shift_pressed ? e.shift : e.normal);
    }
}
