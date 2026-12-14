#include <stdint.h>

/* Teclas especiales */
#define KEY_UP     256
#define KEY_DOWN   257
#define KEY_LEFT   258
#define KEY_RIGHT  259
#define KEY_HOME 260
#define KEY_END 261
#define KEY_DELETE 262

/* Lectura de puertos PS/2 */
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile (
        "inb %1, %0"
        : "=a"(ret)
        : "Nd"(port)
    );
    return ret;
}

/* Distribución española */
typedef struct {
    unsigned char normal;
    unsigned char shift;
    unsigned char altgr;
    uint8_t is_alpha;
} es_key_t;

/* Mapa de teclado español */
static const es_key_t es_map[128] = {
    [0x02] = {'1', '!', 0, 0},
    [0x03] = {'2', '"', 0, 0},
    [0x04] = {'3', '#', 0, 0},
    [0x05] = {'4', '$', 0, 0},
    [0x06] = {'5', '%', 0, 0},
    [0x07] = {'6', '&', 0, 0},
    [0x08] = {'7', '/', 0, 0},
    [0x09] = {'8', '(', 0, 0},
    [0x0A] = {'9', ')', 0, 0},
    [0x0B] = {'0', '=', 0, 0},
    [0x0C] = {0x27, 0x3F, 0x5C, 0},
    [0x0D] = {0xA8, 0xAD, 0, 0},

    [0x10] = {'q', 'Q', '@', 1},
    [0x11] = {'w', 'W', 0, 1},
    [0x12] = {'e', 'E', 0, 1},
    [0x13] = {'r', 'R', 0, 1},
    [0x14] = {'t', 'T', 0, 1},
    [0x15] = {'y', 'Y', 0, 1},
    [0x16] = {'u', 'U', 0, 1},
    [0x17] = {'i', 'I', 0, 1},
    [0x18] = {'o', 'O', 0, 1},
    [0x19] = {'p', 'P', 0, 1},
    [0x1B] = {'+', '*', '~', 0},

    [0x1E] = {'a', 'A', 0, 1},
    [0x1F] = {'s', 'S', 0, 1},
    [0x20] = {'d', 'D', 0, 1},
    [0x21] = {'f', 'F', 0, 1},
    [0x22] = {'g', 'G', 0, 1},
    [0x23] = {'h', 'H', 0, 1},
    [0x24] = {'j', 'J', 0, 1},
    [0x25] = {'k', 'K', 0, 1},
    [0x26] = {'l', 'L', 0, 1},
    [0x27] = {0xA4, 0xA5, 0, 1},
    [0x28] = {'{', '[', '^', 0},
    [0x29] = {'|', 0xF8, 0xAA, 0},
    [0x2B] = {'}', ']', '`', 0},

    [0x2C] = {'z', 'Z', 0, 1},
    [0x2D] = {'x', 'X', 0, 1},
    [0x2E] = {'c', 'C', 0, 1},
    [0x2F] = {'v', 'V', 0, 1},
    [0x30] = {'b', 'B', 0, 1},
    [0x31] = {'n', 'N', 0, 1},
    [0x32] = {'m', 'M', 0, 1},
    [0x33] = {',', ';', 0, 0},
    [0x34] = {'.', ':', 0, 0},
    [0x35] = {'-', '_', 0, 0},
    [0x37] = {'*', '*', 0, 0},
    [0x39] = {' ', ' ', 0, 0},
    [0x0E] = {'\b', '\b', 0, 0},
    [0x1C] = {'\n', '\n', 0, 0},
    [0x0F] = {'\t', '\t', 0, 0},

    /* Teclado numérico */
    [0x47] = {'7', '7', 0, 0},
    [0x48] = {'8', '8', 0, 0},
    [0x49] = {'9', '9', 0, 0},
    [0x4A] = {'-', '-', 0, 0},
    [0x4B] = {'4', '4', 0, 0},
    [0x4C] = {'5', '5', 0, 0},
    [0x4D] = {'6', '6', 0, 0},
    [0x4E] = {'+', '+', 0, 0},
    [0x4F] = {'1', '1', 0, 0},
    [0x50] = {'2', '2', 0, 0},
    [0x51] = {'3', '3', 0, 0},
    [0x52] = {'0', '0', 0, 0},
    [0x53] = {'.', '.', 0, 0},
    [0x56] = {'<', '>', 0, 0}
};

static uint8_t left_shift_down = 0;
static uint8_t right_shift_down = 0;
static uint8_t capslock_on = 0;
static uint8_t altgr_down = 0;
static uint8_t e0_seen = 0;
static uint8_t left_ctrl_down=0,right_ctrl_down=0;
static uint8_t left_alt_down=0;
int teclado_alt_izq(void){return left_alt_down;}
int teclado_ctrl(void){return left_ctrl_down||right_ctrl_down;}
int teclado_shift(void){return left_shift_down||right_shift_down;}

extern void lite_keyboard_idle(void);

/* Lectura del teclado */
int teclado_leer(void) {

    while (!(inb(0x64) & 1)) {
        lite_keyboard_idle();
    }

    uint8_t sc = inb(0x60);

    if (sc == 0xE0) {
        e0_seen = 1;
        return 0;
    }

    uint8_t extended = e0_seen;
    e0_seen = 0;

    uint8_t released = (sc & 0x80) != 0;
    uint8_t code = sc & 0x7F;

    if (extended) {
        if(code==0x1d){right_ctrl_down=!released;return 0;}
        if (!released && code==0x49) return 310;
        if (!released && code==0x51) return 311;
        if (code == 0x47 && !released) return KEY_HOME;
        if (code == 0x4F && !released) return KEY_END;
        if (code == 0x53 && !released) return KEY_DELETE;
        if (code == 0x35 && !released) return '/';
        if (code == 0x1C && !released) return 10;
        if (code == 0x48 && !released) return KEY_UP;
        if (code == 0x50 && !released) return KEY_DOWN;
        if (code == 0x4B && !released) return KEY_LEFT;
        if (code == 0x4D && !released) return KEY_RIGHT;

        if (code == 0x38)
            altgr_down = !released;

        return 0;
    }

    if(code==0x1d){left_ctrl_down=!released;return 0;}
    if(code==0x38){left_alt_down=!released;return 0;}
    /* Shift izquierdo */
    if (code == 0x2A) {
        left_shift_down = !released;
        return 0;
    }

    /* Shift derecho */
    if (code == 0x36) {
        right_shift_down = !released;
        return 0;
    }

    /* Caps Lock */
    if (code == 0x3A && !released) {
        capslock_on = !capslock_on;
        return 0;
    }

    if (released)
        return 0;

    if(code>=0x3b && code<=0x44) return 300+code-0x3b;
    if(code==1) return 27;
    if(code==0x58)return 315; /* F12: enlaces navegador */
    if(code==0x57)return 314; /* F11: editar */
    if(left_ctrl_down||right_ctrl_down){if(code==0x2d)return 24;if(code==0x2e)return 3;if(code==0x2f)return (left_shift_down||right_shift_down)?313:22;}
    es_key_t k = es_map[code];

    uint8_t shift_down =
        left_shift_down || right_shift_down;

    if (altgr_down && k.altgr)
        return (int)k.altgr;

    if (k.is_alpha) {
        uint8_t upper = shift_down ^ capslock_on;
        return upper ? k.shift : k.normal;
    }

    return shift_down ? k.shift : k.normal;
}

