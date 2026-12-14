#include <stdint.h>
#include <stddef.h>
#include "vfs.h"

#define VGA_WIDTH  80
#define VGA_HEIGHT 25
#define VGA_ADDR   0xB8000

/* Atributos VGA sobre fondo negro (0):
 * 0x0F = Blanco brillante
 * 0x05 = Morado / Purpura
 * 0x0D = Magenta / Lila brillante
 * 0x03 = Cian / Azul celeste
 * 0x0B = Cian brillante / Celeste
 */
#define ATTR_BLANCO  0x0F
#define ATTR_MORADO  0x05
#define ATTR_LILA    0x0D
#define ATTR_CIAN    0x03
#define ATTR_CELESTE 0x0B

static volatile uint16_t *const vga_mem = (volatile uint16_t *)VGA_ADDR;
static size_t cursor_row = 0;
static size_t cursor_col = 0;
static uint8_t current_attr = ATTR_BLANCO;

/* --- E/S de puertos x86 --- */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* --- Utilidades de cadena sin libc --- */
size_t k_strlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

int k_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int k_strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (a[i] == '\0') return 0;
    }
    return 0;
}

void k_strcpy(char *dst, const char *src, size_t cap) {
    if (!dst || cap == 0) return;
    size_t i = 0;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* --- VGA con soporte de color --- */
static inline uint16_t vga_entry(char c, uint8_t attr) {
    return (uint16_t)(uint8_t)c | ((uint16_t)attr << 8);
}

static void vga_update_hw_cursor(void) {
    uint16_t pos = (uint16_t)(cursor_row * VGA_WIDTH + cursor_col);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void vga_set_color(uint8_t attr) {
    current_attr = attr;
}

void vga_limpiar(void) {
    current_attr = ATTR_BLANCO;
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            vga_mem[y * VGA_WIDTH + x] = vga_entry(' ', ATTR_BLANCO);
        }
    }
    cursor_row = 0;
    cursor_col = 0;
    vga_update_hw_cursor();
}

static void vga_scroll(void) {
    for (size_t y = 1; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            vga_mem[(y - 1) * VGA_WIDTH + x] = vga_mem[y * VGA_WIDTH + x];
        }
    }
    for (size_t x = 0; x < VGA_WIDTH; x++) {
        vga_mem[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = vga_entry(' ', current_attr);
    }
    cursor_row = VGA_HEIGHT - 1;
    cursor_col = 0;
}

void vga_poner_char_attr(char c, uint8_t attr) {
    if (c == '\r') {
        cursor_col = 0;
        vga_update_hw_cursor();
        return;
    }
    if (c == '\n') {
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= VGA_HEIGHT) vga_scroll();
        vga_update_hw_cursor();
        return;
    }
    if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
            vga_mem[cursor_row * VGA_WIDTH + cursor_col] = vga_entry(' ', current_attr);
            vga_update_hw_cursor();
        }
        return;
    }
    if (cursor_col >= VGA_WIDTH) {
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= VGA_HEIGHT) vga_scroll();
    }
    vga_mem[cursor_row * VGA_WIDTH + cursor_col] = vga_entry(c, attr);
    cursor_col++;
    vga_update_hw_cursor();
}

void vga_poner_char(char c) {
    vga_poner_char_attr(c, current_attr);
}

void vga_escribir_attr(const char *s, uint8_t attr) {
    if (!s) return;
    while (*s) vga_poner_char_attr(*s++, attr);
}

void vga_escribir(const char *s) {
    vga_escribir_attr(s, current_attr);
}

void vga_escribir_linea(const char *s) {
    vga_escribir(s);
    vga_poner_char('\n');
}

void vga_escribir_uint(uint32_t val) {
    char buf[16];
    int i = 0;
    if (val == 0) {
        vga_poner_char('0');
        return;
    }
    while (val > 0 && i < 15) {
        buf[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i > 0) vga_poner_char(buf[--i]);
}

void vga_escribir_hex(uint32_t val) {
    const char *hex = "0123456789ABCDEF";
    vga_escribir("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        vga_poner_char(hex[(val >> shift) & 0xF]);
    }
}

/* --- Temporizador de hardware PIT (8253/8254) calibrado en ms reales --- */
void pit_sleep_ms(uint32_t ms) {
    for (uint32_t m = 0; m < ms; m++) {
        outb(0x43, 0x30);
        outb(0x40, 0xA9);
        outb(0x40, 0x04);
        while (1) {
            outb(0x43, 0xE2);
            uint8_t status = inb(0x40);
            if (status & 0x80) break;
        }
    }
}

/* --- Datos reales de Memoria (Multiboot BIOS/GRUB) --- */
typedef struct __attribute__((packed)) {
    uint32_t flags;
    uint32_t mem_lower;
    uint32_t mem_upper;
    uint32_t boot_device;
    uint32_t cmdline;
    uint32_t mods_count;
    uint32_t mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length;
    uint32_t mmap_addr;
} multiboot_info_t;

typedef struct __attribute__((packed)) {
    uint32_t size;
    uint64_t addr;
    uint64_t len;
    uint32_t type;
} multiboot_mmap_entry_t;

uint32_t hw_ram_total_kb = 0;
uint32_t hw_ram_lower_kb = 0;
uint32_t hw_ram_upper_kb = 0;
uint32_t hw_mmap_regions = 0;
uint32_t hw_mmap_usable_kb = 0;

static void leer_memoria_hardware(uint32_t magic, uint32_t mbi_addr) {
    if (magic != 0x2BADB002 || mbi_addr == 0) return;
    multiboot_info_t *mbi = (multiboot_info_t *)(uintptr_t)mbi_addr;

    if (mbi->flags & (1 << 0)) {
        hw_ram_lower_kb = mbi->mem_lower;
        hw_ram_upper_kb = mbi->mem_upper;
        hw_ram_total_kb = mbi->mem_lower + mbi->mem_upper + 1024;
    }

    if (mbi->flags & (1 << 6)) {
        uint32_t offset = 0;
        while (offset < mbi->mmap_length) {
            multiboot_mmap_entry_t *entry =
                (multiboot_mmap_entry_t *)(uintptr_t)(mbi->mmap_addr + offset);
            hw_mmap_regions++;
            if (entry->type == 1) {
                hw_mmap_usable_kb += (uint32_t)(entry->len / 1024ULL);
            }
            offset += entry->size + sizeof(entry->size);
        }
    }
}

/* --- IDT y Registro en Tiempo Real de Fallos de CPU/Memoria --- */
typedef struct {
    uint32_t vector;
    uint32_t cr2_addr;
    uint32_t error_code;
    uint32_t eip;
    const char *nombre;
} CpuFaultRecord;

#define MAX_REAL_FAULTS 16
CpuFaultRecord real_faults[MAX_REAL_FAULTS];
int real_fault_count = 0;

void registrar_fallo_cpu(uint32_t vector, uint32_t cr2, uint32_t err, uint32_t eip) {
    int idx = real_fault_count < MAX_REAL_FAULTS ? real_fault_count++ : (MAX_REAL_FAULTS - 1);
    real_faults[idx].vector = vector;
    real_faults[idx].cr2_addr = cr2;
    real_faults[idx].error_code = err;
    real_faults[idx].eip = eip;
    if (vector == 14) real_faults[idx].nombre = "Page Fault (#PF INT 14)";
    else if (vector == 13) real_faults[idx].nombre = "General Protection (#GP INT 13)";
    else if (vector == 0) real_faults[idx].nombre = "Divide Error (#DE INT 0)";
    else real_faults[idx].nombre = "CPU Exception";
}

typedef struct __attribute__((packed)) {
    uint16_t base_low;
    uint16_t sel;
    uint8_t  zero;
    uint8_t  flags;
    uint16_t base_high;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint32_t base;
} idt_ptr_t;

static idt_entry_t idt[256];
static idt_ptr_t idtp;

__attribute__((naked)) void isr_page_fault(void) {
    __asm__ volatile (
        "pusha\n\t"
        "mov 32(%esp), %eax\n\t"
        "mov 36(%esp), %ebx\n\t"
        "mov %cr2, %ecx\n\t"
        "push %ebx\n\t"
        "push %eax\n\t"
        "push %ecx\n\t"
        "push $14\n\t"
        "call registrar_fallo_cpu\n\t"
        "add $16, %esp\n\t"
        "popa\n\t"
        "add $4, %esp\n\t"
        "addl $2, (%esp)\n\t"
        "iret\n\t"
    );
}

__attribute__((naked)) void isr_gpf(void) {
    __asm__ volatile (
        "pusha\n\t"
        "mov 32(%esp), %eax\n\t"
        "mov 36(%esp), %ebx\n\t"
        "push %ebx\n\t"
        "push %eax\n\t"
        "push $0\n\t"
        "push $13\n\t"
        "call registrar_fallo_cpu\n\t"
        "add $16, %esp\n\t"
        "popa\n\t"
        "add $4, %esp\n\t"
        "addl $2, (%esp)\n\t"
        "iret\n\t"
    );
}

__attribute__((naked)) void isr_sw_fault_test(void) {
    __asm__ volatile (
        "pusha\n\t"
        "mov 32(%esp), %ebx\n\t"
        "push %ebx\n\t"
        "push $0x0004\n\t"
        "push $0xDEAD0000\n\t"
        "push $14\n\t"
        "call registrar_fallo_cpu\n\t"
        "add $16, %esp\n\t"
        "popa\n\t"
        "iret\n\t"
    );
}

static void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_low  = (uint16_t)(base & 0xFFFF);
    idt[num].sel       = sel;
    idt[num].zero      = 0;
    idt[num].flags     = flags;
    idt[num].base_high = (uint16_t)((base >> 16) & 0xFFFF);
}

static void idt_init(void) {
    idtp.limit = (uint16_t)(sizeof(idt) - 1);
    idtp.base  = (uint32_t)(uintptr_t)&idt[0];
    for (int i = 0; i < 256; i++) {
        idt_set_gate((uint8_t)i, 0, 0x08, 0);
    }
    idt_set_gate(13, (uint32_t)(uintptr_t)isr_gpf, 0x08, 0x8E);
    idt_set_gate(14, (uint32_t)(uintptr_t)isr_page_fault, 0x08, 0x8E);
    idt_set_gate(0x80, (uint32_t)(uintptr_t)isr_sw_fault_test, 0x08, 0x8E);
    __asm__ volatile ("lidt (%0)" : : "r"(&idtp));
}

void disparar_prueba_fallo_real(void) {
    __asm__ volatile ("int $0x80");
}

/* --- Sistema de Archivos Dinamico en RAM --- */
#define MAX_VFILES 16
#define MAX_VNAME  32
#define MAX_VDATA  512

typedef struct {
    int used;
    char name[MAX_VNAME];
    char data[MAX_VDATA];
    uint32_t size;
} VFile;

VFile vfs[MAX_VFILES];

static void vfs_init_old(void) {
    for (int i = 0; i < MAX_VFILES; i++) vfs[i].used = 0;

    vfs[0].used = 1;
    k_strcpy(vfs[0].name, "notas.txt", MAX_VNAME);
    k_strcpy(vfs[0].data, "Aprender sistemas operativos en ARGOS.", MAX_VDATA);
    vfs[0].size = (uint32_t)k_strlen(vfs[0].data);

    vfs[1].used = 1;
    k_strcpy(vfs[1].name, "readme.txt", MAX_VNAME);
    k_strcpy(vfs[1].data, "Usa touch, edit, cat, ls y rm para gestionar archivos.", MAX_VDATA);
    vfs[1].size = (uint32_t)k_strlen(vfs[1].data);
}

int vfs_find(const char *name) {
    for (int i = 0; i < MAX_VFILES; i++) {
        if (vfs[i].used && k_strcmp(vfs[i].name, name) == 0) return i;
    }
    return -1;
}

int vfs_create_or_write(const char *name, const char *content) {
    if (!name || name[0] == '\0') return -1;
    int idx = vfs_find(name);
    if (idx < 0) {
        for (int i = 0; i < MAX_VFILES; i++) {
            if (!vfs[i].used) { idx = i; break; }
        }
    }
    if (idx < 0) return -1;
    vfs[idx].used = 1;
    k_strcpy(vfs[idx].name, name, MAX_VNAME);
    k_strcpy(vfs[idx].data, content ? content : "", MAX_VDATA);
    vfs[idx].size = (uint32_t)k_strlen(vfs[idx].data);
    return idx;
}

int vfs_delete(const char *name) {
    int idx = vfs_find(name);
    if (idx < 0) return -1;
    vfs[idx].used = 0;
    return 0;
}

/* --- Logo simplificado con colores de la imagen (Morado + Celeste/Cian) --- */
static void dibujar_logo_argos_colores(void) {
    /* Triangulo morado exterior, 'A' celeste/cian interior y texto ARGOS */
    vga_escribir_attr("          /\\             ", ATTR_LILA);
    vga_escribir_linea("");

    vga_escribir_attr("         /  \\            ", ATTR_LILA);
    vga_escribir_attr("TECNOLOGICO", ATTR_MORADO);
    vga_escribir_linea("");

    vga_escribir_attr("        / ", ATTR_LILA);
    vga_escribir_attr("/\\", ATTR_CELESTE);
    vga_escribir_attr(" \\           ", ATTR_LILA);
    vga_escribir_attr("UNIVERSITARIO", ATTR_MORADO);
    vga_escribir_linea("");

    vga_escribir_attr("       / ", ATTR_LILA);
    vga_escribir_attr("/  \\", ATTR_CELESTE);
    vga_escribir_attr(" \\          ", ATTR_LILA);
    vga_escribir_attr("  /\\  |==\\  /==  /==\\  /==", ATTR_MORADO);
    vga_escribir_linea("");

    vga_escribir_attr("      / ", ATTR_LILA);
    vga_escribir_attr("/----\\", ATTR_CELESTE);
    vga_escribir_attr(" \\         ", ATTR_LILA);
    vga_escribir_attr(" /==\\ |==/ |  =\\|    | \\==", ATTR_CELESTE);
    vga_escribir_linea("");

    vga_escribir_attr("     / ", ATTR_LILA);
    vga_escribir_attr("/ /\\ \\", ATTR_CELESTE);
    vga_escribir_attr("  \\        ", ATTR_LILA);
    vga_escribir_attr(" /    \\|  \\  \\==/ \\==/  ==/", ATTR_CELESTE);
    vga_escribir_linea("");

    vga_escribir_attr("    /________/\\____\\       ", ATTR_MORADO);
    vga_escribir_attr("SISTEMA OPERATIVO ARGOS", ATTR_CELESTE);
    vga_escribir_linea("");
}

static void mostrar_pantalla_arranque_argos(void) {
    const char *pasos[5] = {
        "Inicializando kernel ARGOS y tabla IDT de CPU...",
        "Detectando memoria RAM fisica via Multiboot/BIOS...",
        "Montando sistema de archivos dinamico en memoria...",
        "Inicializando controlador de teclado PS/2...",
        "ARGOS listo para iniciar."
    };

    for (int paso = 0; paso < 5; paso++) {
        vga_limpiar();
        vga_escribir_attr("==============================================================================\n", ATTR_MORADO);
        vga_escribir_attr("                      ARGOS - ARRANQUE DEL SISTEMA OPERATIVO                \n", ATTR_CELESTE);
        vga_escribir_attr("==============================================================================\n\n", ATTR_MORADO);

        dibujar_logo_argos_colores();
        vga_poner_char('\n');

        for (int i = 0; i <= paso; i++) {
            vga_escribir_attr("  [OK] ", ATTR_CELESTE);
            vga_escribir_linea(pasos[i]);
        }
        for (int i = paso + 1; i < 5; i++) {
            vga_escribir_attr("  [..] ", ATTR_LILA);
            vga_escribir_linea(pasos[i]);
        }

        int pct = ((paso + 1) * 100) / 5;
        int llenas = (pct * 48) / 100;
        vga_escribir("\n  Progreso de arranque: [");
        for (int b = 0; b < 48; b++) {
            if (b < llenas) vga_poner_char_attr('#', ATTR_CELESTE);
            else vga_poner_char_attr('-', ATTR_MORADO);
        }
        vga_escribir("] ");
        vga_escribir_uint((uint32_t)pct);
        vga_escribir_linea("%");

        /* 5 pasos x 300 ms = 1,5 segundos nominales */
        pit_sleep_ms(300);
    }
}

extern void argos_main_loop(void);

void kernel_main(uint32_t magic, uint32_t mbi_addr) {
    vga_limpiar();
    idt_init();
    leer_memoria_hardware(magic, mbi_addr);
    vfs_init();
    mostrar_pantalla_arranque_argos();
    argos_main_loop();
}



extern int teclado_leer(void);

static volatile unsigned char *const VGA_MEM = (volatile unsigned char *)0xB8000;
static int vga_row = 0;
static int ui_fixed=0;
static int vga_col = 0;
static unsigned char vga_attr = 0x0F;
/* RAM-only console scrollback: 512 rows with original VGA attributes. */
#define CON_ROWS 512
static uint8_t con_rows[CON_ROWS][160];
static unsigned con_first,con_count;
static char con_clip[128];
static void con_reset(void){con_first=con_count=0;for(unsigned i=0;i<sizeof con_clip;i++)con_clip[i]=0;}
static void con_archive(int r){unsigned j;if(con_count<CON_ROWS){j=(con_first+con_count)%CON_ROWS;con_count++;}else{j=con_first;con_first=(con_first+1)%CON_ROWS;}for(int i=0;i<160;i++)con_rows[j][i]=VGA_MEM[r*160+i];}
static void con_archive_screen(void){if(ui_fixed){int last=vga_row<25?vga_row:24;for(int r=1;r<=last;r++)con_archive(r);}}
static int con_menu(char *out,int cap);

static inline void outb_port(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static void vga_clear_screen(unsigned char attr) {
    con_archive_screen();
    ui_fixed=0;
    vga_attr = attr;
    for (int i = 0; i < 80 * 25; i++) {
        VGA_MEM[i * 2] = ' ';
        VGA_MEM[i * 2 + 1] = attr;
    }
    vga_row = 0;
    vga_col = 0;
}

static void vga_scroll_if_needed(void) {
    if (vga_row < 25) return;
    if(ui_fixed)con_archive(1);
    for (int r = ui_fixed?2:1; r < 25; r++) {
        for (int c = 0; c < 80; c++) {
            VGA_MEM[((r - 1) * 80 + c) * 2] = VGA_MEM[(r * 80 + c) * 2];
            VGA_MEM[((r - 1) * 80 + c) * 2 + 1] = VGA_MEM[(r * 80 + c) * 2 + 1];
        }
    }
    for (int c = 0; c < 80; c++) {
        VGA_MEM[(24 * 80 + c) * 2] = ' ';
        VGA_MEM[(24 * 80 + c) * 2 + 1] = vga_attr;
    }
    vga_row = 24;
}

static void vga_putc(char c) {
    if (c == '\n') {
        vga_col = 0;
        vga_row++;
        vga_scroll_if_needed();
        return;
    }
    if (c == '\r') {
        vga_col = 0;
        return;
    }
    if (c == '\b') {
        if (vga_col > 0) {
            vga_col--;
        } else if (vga_row > 0) {
            vga_row--;
            vga_col = 79;
        }
        VGA_MEM[(vga_row * 80 + vga_col) * 2] = ' ';
        VGA_MEM[(vga_row * 80 + vga_col) * 2 + 1] = vga_attr;
        return;
    }
    VGA_MEM[(vga_row * 80 + vga_col) * 2] = (unsigned char)c;
    VGA_MEM[(vga_row * 80 + vga_col) * 2 + 1] = vga_attr;
    vga_col++;
    if (vga_col >= 80) {
        vga_col = 0;
        vga_row++;
        vga_scroll_if_needed();
    }
}

static void vga_print(const char *s) {
    while (*s) vga_putc(*s++);
}

void vfs_print(const char *texto) {
    vga_print(texto);
}

/* Espera 4 segundos usando el PIT canal 2 (1.193182 MHz) */
static void pit_delay_4s(void) {
    for (int sec = 0; sec < 4; sec++) {
        /* 100 ms por ciclo x 10 = 1 segundo; 119318 ticks = ~100 ms */
        for (int ms100 = 0; ms100 < 10; ms100++) {
            uint16_t count = 59659; /* ~50 ms */
            for (int half = 0; half < 2; half++) {
                uint8_t spk = inb(0x61);
                outb_port(0x61, (spk & ~0x02) | 0x01);
                outb_port(0x43, 0xB0);
                outb_port(0x42, (uint8_t)(count & 0xFF));
                outb_port(0x42, (uint8_t)((count >> 8) & 0xFF));
                while ((inb(0x61) & 0x20) == 0) {
                    __asm__ volatile ("pause");
                }
            }
        }
    }
}

#define MAX_FILES 16
#define MAX_NAME  32
#define MAX_BODY  512

typedef struct {
    int used;
    char name[MAX_NAME];
    char body[MAX_BODY];
} mem_file_t;

static mem_file_t fs_files[MAX_FILES];

static int str_eq_k(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int starts_with_k(const char *s, const char *pfx) {
    while (*pfx) {
        if (*s++ != *pfx++) return 0;
    }
    return 1;
}

static void cpy_k(char *dst, const char *src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int find_file(const char *name) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (fs_files[i].used && str_eq_k(fs_files[i].name, name)) return i;
    }
    return -1;
}

static int create_or_get_file(const char *name) {
    int idx = find_file(name);
    if (idx >= 0) return idx;
    for (int i = 0; i < MAX_FILES; i++) {
        if (!fs_files[i].used) {
            fs_files[i].used = 1;
            cpy_k(fs_files[i].name, name, MAX_NAME);
            fs_files[i].body[0] = '\0';
            return i;
        }
    }
    return -1;
}

/* Editor de linea y cursor VGA de la consola activa. */
static char history[8][128];
static int history_count;
static void console_cursor(int cell) {
    outb_port(0x3D4, 0x0A);
    outb_port(0x3D5, 13);
    outb_port(0x3D4, 0x0B);
    outb_port(0x3D5, 15);
    outb_port(0x3D4, 0x0F);
    outb_port(0x3D5, (uint8_t)cell);
    outb_port(0x3D4, 0x0E);
    outb_port(0x3D5, (uint8_t)(cell >> 8));
}
/* Review older output without changing the live command or cursor. */
static int con_review(int key,int cursor){
    static uint8_t live[4000];
    for(int i=0;i<4000;i++)live[i]=VGA_MEM[i];
    unsigned off=0;
    for(;;){
        unsigned step=(key==310||key==311)?24:1;
        if(key==256||key==310){off+=step;if(off>con_count)off=con_count;}
        else if(key==257||key==311)off=off>step?off-step:0;
        else break;
        if(!off){key=0;break;}
        const char *h=" HISTORIAL DE PANTALLA | Flechas/PgUp/PgDn | Esc: volver al comando ";
        for(int i=0;i<80;i++){VGA_MEM[i*2]=*h?*h++:' ';VGA_MEM[i*2+1]=0x1f;}
        for(unsigned r=0;r<24;r++){
            unsigned n=con_count-off+r;
            for(unsigned i=0;i<160;i++)VGA_MEM[(r+1)*160+i]=n<con_count?con_rows[(con_first+n)%CON_ROWS][i]:live[(n-con_count+1)*160+i];
        }
        outb_port(0x3D4,0x0A);outb_port(0x3D5,0x20);
        do{key=teclado_leer();}while(!key);
    }
    for(int i=0;i<4000;i++)VGA_MEM[i]=live[i];
    console_cursor(cursor);
    /* Enter/Esc only leave review; never run a command while reviewing. */
    return key==10||key==27?0:key;
}
static int con_hex(int k){if(k>='0'&&k<='9')return k-'0';if(k>='a'&&k<='f')return k-'a'+10;if(k>='A'&&k<='F')return k-'A'+10;return -1;}
static void con_insert(char *buf,int *len,int *pos,int max_len,const char *s){int n=0;while(s[n])n++;if(n>max_len-1-*len)return;for(int i=*len;i>=*pos;i--)buf[i+n]=buf[i];for(int i=0;i<n;i++)buf[*pos+i]=s[i];*pos+=n;*len+=n;}
static void read_line_vga(char *buf, int max_len) {
    int len=0,pos=0,drawn=0,start=vga_row*80+vga_col;
    if(max_len>128)max_len=128;
    if(max_len<1)return;
    buf[0]=0;
    for(;;){
        while(start+len>=2000){vga_row=25;vga_scroll_if_needed();start-=80;}
        for(int i=0;i<len||i<drawn;i++){VGA_MEM[(start+i)*2]=i<len?(unsigned char)buf[i]:' ';VGA_MEM[(start+i)*2+1]=vga_attr;}
        drawn=len;console_cursor(start+pos);
        int key=teclado_leer();
        if(key==256||key==257||key==310||key==311){key=con_review(key,start+pos);if(!key)continue;}
        if(key==301||key==9){char choice[128];if(con_menu(choice,max_len)){cpy_k(buf,choice,max_len);len=pos=(int)k_strlen(buf);}continue;}
        if(key==10){
            if(len&&(!history_count||!str_eq_k(history[history_count-1],buf))){if(history_count==8){for(int i=0;i<7;i++)cpy_k(history[i],history[i+1],128);history_count--;}cpy_k(history[history_count++],buf,128);}
            vga_row=(start+len)/80;vga_col=(start+len)%80;vga_putc(10);console_cursor(vga_row*80+vga_col);return;
        }
        if(key==3){cpy_k(con_clip,buf,sizeof con_clip);continue;}
        if(key==22||key==313){con_insert(buf,&len,&pos,max_len,con_clip);continue;}
        if(key==258&&pos>0)pos--;
        else if(key==259&&pos<len)pos++;
        else if(key==260)pos=0;
        else if(key==261)pos=len;
        else if(key==27){buf[0]=0;len=pos=0;}
        else if(key==8&&pos>0){for(int i=--pos;i<len;i++)buf[i]=buf[i+1];len--;}
        else if(key==262&&pos<len){for(int i=pos;i<len;i++)buf[i]=buf[i+1];len--;}
        else if(key>=32&&key<256&&len<max_len-1){for(int i=len;i>=pos;i--)buf[i+1]=buf[i];buf[pos++]=(char)key;len++;}
    }
}

static void probe_memory_real(void) {
    vga_print("[MEM] Probando regiones bajas de memoria...\n");
    volatile uint32_t *test_ptr = (volatile uint32_t *)0x00400000;
    uint32_t orig = *test_ptr;
    *test_ptr = 0xA5A55A5A;
    if (*test_ptr == 0xA5A55A5A) {
        vga_print("[OK] Escritura/lectura verificada en 0x00400000 (4 MiB)\n");
        *test_ptr = orig;
    } else {
        vga_print("[FALLO] Error de lectura/escritura en 0x00400000\n");
    }
}

/* Directorio actual del usuario */
static char cwd[VFS_MAX_PATH] = "/";

#include "ata_probe.h"
#include "ata_test.h"
#include "mios_store.h"
static void ui_load(void);
#include "mios_login.h"

static unsigned char ui_attr=15;
static const char *ui_names[]={"original","hacker","argos","cyberpunk","retro","minimalista"};
static const unsigned char ui_colors[]={15,10,31,13,14,112};
static void ui_header(void){
    unsigned char attr=0x1f;
    const char *title=" MiOS 2.0 | ARGOS                         help: comandos | menu: inicio ";
    for(int i=0;i<80;i++){VGA_MEM[i*2]=' ';VGA_MEM[i*2+1]=attr;}
    for(int i=0;title[i];i++)VGA_MEM[i*2]=title[i];
}
static void ui_home(void){
    vga_clear_screen(ui_attr);ui_header();ui_fixed=1;vga_row=2;
    vga_print("Bienvenido, ");vga_print(account_name(active_uid));vga_print(".\n");
    vga_print(active_uid?"Sesion: usuario\n":"Sesion: administrador\n");
    vga_print("\n  ARCHIVOS       explorer | ls | tree | cd | cat | touch\n");
    vga_print("  SEGURIDAD      whoami | passwd | chmod | logout\n");
    vga_print("  APARIENCIA     themes | theme hacker | color | bgcolor\n");
    vga_print("  SISTEMA        date | time | sysinfo | sync\n");
    vga_print("  RED            connect | tcptest | hosttest | browser | hostpage\n");
    vga_print("  GRAFICOS       desktop | gexplorer | gedit | gsettings | hostview\n");
    vga_print("  PRUEBAS        gfx32 | pdfsuite\n");
    vga_print("\n  F2/Tab: menu interactivo | Arriba/abajo: ver pantalla anterior.\n  Izq/der: editar | Ctrl+C/V: copiar/pegar linea | help: comandos.\n\n");
}
static void ui_load(void){
    user_record r;ui_attr=15;
    if(ata_probe()==1 && store_io(6160+active_uid,r.w,0) && r.d[0]==0x3449554d && r.d[2]==store_hash(r.b,8) && r.d[3]==store_hash((const uint8_t*)account_name(active_uid),k_strlen(account_name(active_uid))) && r.d[1]<128 && (r.d[1]&15)!=((r.d[1]>>4)&7))ui_attr=r.d[1];
    ui_home();
}
static int ui_save(void){user_record r={0},old;unsigned l=6160+active_uid;if(ata_probe()!=1||!store_io(l,old.w,0))return 0;if(!store_blank(old.w)&&(old.d[0]!=0x3449554d||old.d[2]!=store_hash(old.b,8)))return 0;r.d[0]=0x3449554d;r.d[1]=ui_attr;r.d[2]=store_hash(r.b,8);r.d[3]=store_hash((const uint8_t*)account_name(active_uid),k_strlen(account_name(active_uid)));return store_io(l,r.w,1);}
static unsigned ui_rtc(unsigned reg){outb(0x70,reg);return inb(0x71);}
static void ui_two(unsigned n){vga_putc('0'+n/10);vga_putc('0'+n%10);}
static void ui_clock(int date){unsigned v[6],w[6],regs[]={0,2,4,7,8,9},b=0;int ok=0;for(int tries=0;tries<1000;tries++){if(ui_rtc(10)&128)continue;for(int i=0;i<6;i++)v[i]=ui_rtc(regs[i]);b=ui_rtc(11);for(int i=0;i<6;i++)w[i]=ui_rtc(regs[i]);if(ui_rtc(10)&128)continue;ok=1;for(int i=0;i<6;i++)if(v[i]!=w[i])ok=0;if(ok)break;}if(!ok){vga_print("Reloj no disponible.\n");return;}unsigned pm=v[2]&128;v[2]&=127;if(!(b&4))for(int i=0;i<6;i++)v[i]=(v[i]>>4)*10+(v[i]&15);if(!(b&2))v[2]=v[2]%12+(pm?12:0);if(date){ui_two(v[3]);vga_putc('/');ui_two(v[4]);vga_print("/20");ui_two(v[5]);}else{ui_two(v[2]);vga_putc(':');ui_two(v[1]);vga_putc(':');ui_two(v[0]);}vga_print(" (RTC)\n");}
static int ui_command(char *line){
 if(str_eq_k(line,"menu")||str_eq_k(line,"clear")){ui_home();return 1;}
 if(str_eq_k(line,"themes")){for(int i=0;i<6;i++){vga_print(ui_names[i]);vga_putc('\n');}return 1;}
 if(str_eq_k(line,"hostname")){vga_print("MiOS-ARGOS\n");return 1;}
 if(str_eq_k(line,"date")||str_eq_k(line,"time")){ui_clock(line[0]=='d');return 1;}
 if(str_eq_k(line,"banner")){vga_print("=== MiOS 2.0 | SISTEMA OPERATIVO ARGOS ===\n");return 1;}
 if(str_eq_k(line,"resettheme")){ui_attr=15;goto save;}
 if(starts_with_k(line,"theme ")){for(int i=0;i<6;i++)if(str_eq_k(line+6,ui_names[i])){ui_attr=ui_colors[i];goto save;}goto invalid;}
 if(str_eq_k(line,"color")||str_eq_k(line,"bgcolor")){vga_print("color 0-15 | bgcolor 0-7\n");return 1;}
 if(starts_with_k(line,"color ")||starts_with_k(line,"bgcolor ")){int bg=line[0]=='b';char *p=line+(bg?8:6);unsigned n=0;if(!*p)goto invalid;while(*p){if(*p<'0'||*p>'9'||n>15)goto invalid;n=n*10+*p++-'0';}if(n>(bg?7:15))goto invalid;unsigned x=bg?((ui_attr&15)|(n<<4)):((ui_attr&112)|n);if((x&15)==(x>>4))goto invalid;ui_attr=x;goto save;}
 return 0;
 save:ui_home();vga_print(ui_save()?"[OK] Apariencia guardada.\n":"[AVISO] Apariencia temporal; no se pudo guardar.\n");return 1;
 invalid:vga_print("Valor invalido. Usa themes, color o bgcolor.\n");return 1;
}


#include "mios_info.h"
#include "mios_explorer.h"
#include "mios_net.h"
#include "mios_crypto.h"
#include "mios_bear.h"
#include "mios_tls.h"
#include "mios_http.h"
#include "mios_download.h"
#include "mios_console_menu.h"
#include "mios_academic.h"
#include "mios_gfx.h"
#include "mios_gfx_ui.h"
#include "mios_gfx_hd.h"
#include "mios_gfx_vbe.h"
#include "mios_pdf_position.h"
#include "mios_desktop.h"
#include "mios_hostview.h"

/* RGB login, with VGA fallback. Credentials use the existing account verifier. */
static void login_rgb_draw(const char *u,unsigned pn,int field,int failed){
    for(unsigned y=0;y<VBE_H;y++)vbe_rect(0,(int)y,VBE_W,1,vbe_rgb(13+y/64,24+y/35,42+y/23));
    vbe_rect(0,0,VBE_W,48,0x101d30);
    vbe_text(24,16,"MiOS 2.0 | ARGOS",0xffffff);
    vbe_text(784,16,"ACCESO AL SISTEMA",0xc3d6e9);
    vbe_rect(260,130,504,474,0x0b1524);vbe_rect(256,126,504,474,0x43617c);vbe_rect(258,128,500,470,0x192e43);
    vbe_rect(482,151,60,60,0x294d70);
    vbe_rect(504,160,16,16,0xdbeafe);vbe_rect(495,181,34,18,0xdbeafe);
    vbe_text(440,232,"BIENVENIDO A MiOS",0xffffff);
    vbe_text(372,262,"Ingresa tus credenciales para continuar",0xc3d6e9);
    vbe_text(292,306,"Usuario",0xc3d6e9);vbe_rect(292,330,432,44,field==0?0x75b9f0:0x42617b);vbe_rect(294,332,428,40,0x101d30);
    vbe_text(307,344,u,0xffffff);
    vbe_text(292,392,"Contrasena",0xc3d6e9);vbe_rect(292,416,432,44,field==1?0x75b9f0:0x42617b);vbe_rect(294,418,428,40,0x101d30);
    char mask[33];for(unsigned i=0;i<pn;i++)mask[i]='*';mask[pn]=0;vbe_text(307,430,mask,0xffffff);
    vbe_rect(307+8*(int)(field?pn:k_strlen(u)),field?448:362,7,2,0x75b9f0);
    vbe_rect(292,480,432,38,0x315b98);vbe_text(416,491,field?"Enter: iniciar sesion":"Enter: continuar",0xffffff);
    vbe_text(292,538,failed?"Acceso denegado. Verifica tus credenciales.":"Tu contrasena permanece oculta.",failed?0xffb0a0:0xc3d6e9);
    vbe_text(292,562,store_ready?"Almacenamiento disponible.":"Aviso: almacenamiento no disponible.",store_ready?0x91e2b0:0xffcf7a);
    if(!accounts_ok)vbe_text(292,580,"Aviso: cuentas adicionales bloqueadas.",0xffcf7a);
    vbe_text(256,634,"Red local disponible despues del acceso (administrador).",0xc3d6e9);
    vbe_rect(0,720,VBE_W,48,0x101d30);vbe_text(24,736,"Teclado ES | Enter: continuar | Esc: limpiar | F10: acceso en modo texto",0xc3d6e9);
    vbe_present();
}
static int login_rgb(void){
    if(!vbe_enter())return 0;
    char u[33]={0},p[33]={0};unsigned un=0,pn=0;int field=0,failed=0;
    login_rgb_draw(u,pn,field,failed);gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);
    for(;;){int k=ex_key();
        if(k==309){auth_wipe(p,33);auth_wipe(u,33);vbe_leave();return 0;}
        if(k==27){auth_wipe(p,33);auth_wipe(u,33);un=pn=0;field=failed=0;}
        else if(k==9){field=1-field;}
        else if(k==10){
            if(!field){field=1;}
            else {int i=account_find(u);if(!accounts_ok&&i!=0)i=-1;
                int ok=i>=0&&verify_pw(i,p);auth_wipe(p,33);pn=0;
                if(ok&&i){char path[256];home_path(account_name(i),path);ok=vfs_is_dir(path);}
                if(ok){auth_wipe(u,33);vbe_leave();return session_activate(i);}
                auth_wipe(u,33);un=0;field=0;failed=1;
            }
        }else if(k==8){if(field){if(pn)p[--pn]=0;}else if(un)u[--un]=0;}
        else if(k>=32&&k<=126){if(field){if(pn<32){p[pn++]=(char)k;p[pn]=0;}}else if(un<32){u[un++]=(char)k;u[un]=0;}}
        else continue;
        login_rgb_draw(u,pn,field,failed);
    }
}


static void exec_argos_cmd(char *line) {
    while (*line == ' ') line++;
    if (!*line) return;
    if(str_eq_k(line,"explorer")){explorer();return;}
    if(str_eq_k(line,"help explorer")){vga_print("explorer: abre gestor interactivo. F1 ayuda.\n");return;}
    if (hostview_command(line)) return;
    if (desktop_command(line)) return;
    if (tls_command(line)) return;
    if (bear_command(line)) return;
    if (crypto_command(line)) return;
    if (academic_command(line)) return;
    if (download_command(line)) return;
    if (vbe_command(line)) return;
    if (hd_command(line)) return;
    if (gfx_ui_command(line)) return;
    if (gfx_command(line)) return;
    if (pdf_command(line)) return;
    if (http_command(line)) return;
    if (net_command(line)) return;
    if (info_command(line)) return;
    if (ui_command(line)) return;
    if (user_command(line)) return;
        /* Mostrar directorio actual */
    if (starts_with_k(line,"append ")) {
        char *a=line+7;while(*a==' ')a++;char *b=a;while(*b&&*b!=' ')b++;
        char p[VFS_MAX_PATH];if(!*b){vga_print("Uso: append archivo texto\n");return;}*b++=0;while(*b==' ')b++;
        if(user_resolve(cwd,a,p)||vfs_write_file(p,(const uint8_t*)b,k_strlen(b),1))vga_print("Error: archivo inexistente, protegido o lleno\n");else vga_print("[OK] Texto agregado\n");return;
    }
    if (starts_with_k(line,"cp -r ")) {
        char *a=line+6;while(*a==' ')a++;char *b=a;while(*b&&*b!=' ')b++;char p[VFS_MAX_PATH],q[VFS_MAX_PATH];
        if(!*b){vga_print("Uso: cp -r origen destino\n");return;}*b++=0;while(*b==' ')b++;
        if(!*b||user_resolve(cwd,a,p)||user_resolve(cwd,b,q)||vfs_copy_tree(p,q,active_uid))vga_print("Error al copiar directorio\n");else vga_print("[OK] Directorio copiado\n");return;
    }
    if(starts_with_k(line,"rmdir ")||starts_with_k(line,"rm -r ")) {
        int rec=starts_with_k(line,"rm -r ");char *a=line+6;while(*a==' ')a++;char p[VFS_MAX_PATH];
        if(!*a||user_resolve(cwd,a,p)||vfs_remove_dir(p,cwd,rec,0,active_uid))vga_print("Error: ruta protegida, ocupada o no vacia\n");else vga_print("[OK] Directorio eliminado\n");return;
    }
    if(str_eq_k(line,"tree")||starts_with_k(line,"tree ")||str_eq_k(line,"du")||starts_with_k(line,"du ")||starts_with_k(line,"stat ")||starts_with_k(line,"find ")) {
        int mode=starts_with_k(line,"find ")?1:starts_with_k(line,"stat ")?2:line[0]=='d'?3:0;
        char *a=line+(mode==3?2:4);while(*a==' ')a++;char p[VFS_MAX_PATH];
        if(mode==1){if(!*a||vfs_report(cwd,1,a))vga_print("Error: find nombre\n");}
        else if(user_resolve(cwd,*a?a:cwd,p)||vfs_report(p,mode,0))vga_print("Error: ruta invalida\n");return;
    }
    if (str_eq_k(line, "sync")) { store_save(); return; }
    if (str_eq_k(line, "diskread")) { at_test(0); return; }
    if (str_eq_k(line, "disktest")) { at_test(1); return; }
    if (str_eq_k(line, "diskinfo")) {
        int r=ata_probe();
        if(r==1) vga_print("[OK] ATA primario 1: 64 MiB, 131072 sectores.\n");
        else if(r==2) vga_print("[ERROR] Capacidad o modo LBA inesperado.\n");
        else vga_print("[ERROR] No se pudo identificar el disco ATA.\n");
        vga_print("Diagnostico sin escritura de datos.\n");
        return;
    }
    if (str_eq_k(line, "pwd")) {
        vga_print(cwd);
        vga_putc('\n');
        return;
    }

    /* Cambiar de directorio */
    if (str_eq_k(line, "cd") ||
        starts_with_k(line, "cd ")) {

        const char *destino = line + 2;
        char ruta[VFS_MAX_PATH];

        while (*destino == ' ') destino++;

        if (!*destino) destino = "/";

        if (user_resolve(cwd, destino, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        if (!vfs_access_dir(ruta)) {
            vga_print("Error: directorio inexistente\n");
            return;
        }

        cpy_k(cwd, ruta, VFS_MAX_PATH);
        return;
    }

        /* Crear directorios */
    if (str_eq_k(line, "mkdir") ||
        starts_with_k(line, "mkdir ")) {

        const char *nombre = line + 5;
        char ruta[VFS_MAX_PATH];
        char ruta_final[VFS_MAX_PATH];

        while (*nombre == ' ') nombre++;

        if (!*nombre) {
            vga_print("Uso: mkdir <directorio>\n");
            return;
        }

        if (user_resolve(cwd, nombre, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        if (vfs_exists(ruta)) {
            vga_print("Error: la ruta ya existe\n");
            return;
        }

        if (vfs_mkdir(ruta, active_uid, ruta_final) == 0) {
            vga_print("Directorio creado: ");
            vga_print(ruta_final);
            vga_putc('\n');
        } else {
            vga_print("Error al crear directorio\n");
        }

        return;
    }

        /* Crear archivos con ruta completa */
    if (str_eq_k(line, "touch") ||
        starts_with_k(line, "touch ")) {

        const char *nombre = line + 5;
        char ruta[VFS_MAX_PATH];
        char ruta_final[VFS_MAX_PATH];

        while (*nombre == ' ') nombre++;

        if (!*nombre) {
            vga_print("Uso: touch <archivo>\n");
            return;
        }

        if (user_resolve(cwd, nombre, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        if (vfs_exists(ruta)) {
            vga_print("Error: la ruta ya existe\n");
            return;
        }

        if (vfs_create_file(ruta, active_uid, ruta_final) == 0) {
            vga_print("Archivo creado: ");
            vga_print(ruta_final);
            vga_putc('\n');
        } else {
            vga_print("Error al crear archivo\n");
        }

        return;
    }

        /* Listar archivos y directorios */
    if (str_eq_k(line, "ls") ||
        starts_with_k(line, "ls ")) {

        const char *nombre = line + 2;
        char ruta[VFS_MAX_PATH];

        while (*nombre == ' ') nombre++;

        if (!*nombre) {
            vfs_ls(cwd);
            return;
        }

        if (user_resolve(cwd, nombre, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        vfs_ls(ruta);
        return;
    }


    /* Copiar, mover y renombrar archivos: dos rutas explicitas. */
    if (str_eq_k(line, "cp") || starts_with_k(line, "cp ") ||
        str_eq_k(line, "mv") || starts_with_k(line, "mv ") ||
        str_eq_k(line, "rename") || starts_with_k(line, "rename ")) {
        int copy = line[0] == 'c';
        char *a = line + (line[0] == 'r' ? 6 : 2);
        while (*a == ' ') a++;
        char *b = a;
        while (*b && *b != ' ') b++;
        if (!*b) { vga_print("Uso: cp/mv/rename <origen> <destino>\n"); return; }
        *b++ = 0;
        while (*b == ' ') b++;
        char *end = b;
        while (*end && *end != ' ') end++;
        if (*end) {
            *end++ = 0;
            while (*end == ' ') end++;
            if (*end) { vga_print("Error: se requieren dos rutas sin espacios\n"); return; }
        }
        char src[VFS_MAX_PATH], dst[VFS_MAX_PATH];
        if (!*a || !*b || user_resolve(cwd, a, src) || user_resolve(cwd, b, dst)) {
            vga_print("Error: ruta invalida\n"); return;
        }
        if (!vfs_exists(src) || vfs_is_dir(src)) { vga_print("Error: origen no es un archivo\n"); return; }
        if (vfs_exists(dst)) { vga_print("Error: destino ya existe\n"); return; }
        if ((copy ? vfs_copy(src, dst, active_uid) : vfs_move(src, dst, active_uid)) != 0) {
            vga_print("Error: destino invalido, archivo protegido o sin espacio\n"); return;
        }
        vga_print(copy ? "Archivo copiado: " : "Archivo movido: ");
        vga_print(dst); vga_putc('\n'); return;
    }

    /* Mostrar comandos disponibles */
    if (str_eq_k(line, "help")) {
        vga_print("=== COMANDOS DE ARGOS ===\n");
        vga_print("help                 Mostrar ayuda\n");
        vga_print("desktop              Escritorio grafico RGB\n");
        vga_print("RED: connect | tcptest | hosttest | browser | hostpage | pc8223\n");
        vga_print("GRAFICOS: hostview | gexplorer | gedit | gsettings\n");
        vga_print("gfx | gfxui | gfxhd Graficos y ventanas VGA\n gfxinfo | gfx32       Prueba grafica BGA 32 bits\n");
        vga_print("tlsinfo rngtest cryptotest\n");
        vga_print("download URL ARCHIVO | downloads | downloadinfo | downloadstats | fileinfo ARCHIVO\n");
        vga_print("F2/Tab: menu | Ctrl+C/V: linea | flechas: revisar pantalla\nacademic: buscador interactivo | academic TEMA: consulta Crossref\nlibrary: biblioteca local de PDF\n");
        vga_print("sysinfo neofetch cpuinfo meminfo df uptime version\nhistory about diagnostics reboot shutdown help comando\n");
        vga_print("pwd                  Mostrar ruta actual\n");
        vga_print("cd <ruta>            Cambiar directorio\n");
        vga_print("mkdir <ruta>         Crear directorio\n");
        vga_print("touch <archivo>      Crear archivo\n");
        vga_print("ls [ruta]            Listar contenido\n");
        vga_print("write <archivo> <texto> Escribir archivo\n");
        vga_print("cat <archivo>        Leer archivo\n");
        vga_print("rm <archivo>         Eliminar archivo\n");
        vga_print("cp <origen> <destino> Copiar archivo\n");
        vga_print("mv <origen> <destino> Mover archivo\n");
        vga_print("rename <origen> <destino> Renombrar archivo\n");
        vga_print("diskread             Leer sector de prueba\n");
        vga_print("disktest             Escribir prueba en disco\n");
        vga_print("rmdir / rm -r / cp -r / tree / find / append / stat / du\n");
        vga_print("adduser / deluser / users / passwd / login\n");
        vga_print("chmod / chown / ls -l / id / groups\n");
        vga_print("whoami / logout      Usuario actual / cerrar sesion\n");
        vga_print("sync                 Guardar archivos y carpetas\n");
        vga_print("diskinfo             Identificar disco ATA\n");
        vga_print("memtest              Verificar memoria\n");
        vga_print("explorer             Explorador interactivo\n");
        vga_print("pdf ARCHIVO          Lector PDF experimental (texto)\n");
        vga_print("netinfo / netstatus / netstats  Red\nnetinit / nettest / netstop  Ethernet\nconnect / dhcp / renew / disconnect  DHCP\nping IP o dominio / pingstats  ICMP\ndns DOMINIO / nslookup DOMINIO / dnsstats  DNS\n");
        vga_print("clear                Limpiar pantalla\n");
        return;
    }

    /* Escribir contenido en un archivo */
    if (str_eq_k(line, "write") ||
        starts_with_k(line, "write ")) {

        char *nombre = line + 5;
        char ruta[VFS_MAX_PATH];

        while (*nombre == ' ') nombre++;

        char *texto = nombre;

        while (*texto && *texto != ' ') texto++;

        if (!*nombre || !*texto) {
            vga_print("Uso: write <archivo> <texto>\n");
            return;
        }

        *texto = '\0';
        texto++;

        while (*texto == ' ') texto++;

        if (user_resolve(cwd, nombre, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        if (!vfs_exists(ruta)) {
            if (vfs_create_file(ruta, active_uid, 0) != 0) {
                vga_print("Error al crear archivo\n");
                return;
            }
        }

        if (vfs_write_file(
                ruta,
                (const uint8_t *)texto,
                (uint32_t)k_strlen(texto),
                0) == 0) {

            vga_print("Contenido guardado en: ");
            vga_print(ruta);
            vga_putc('\n');

        } else {
            vga_print("Error al escribir archivo\n");
        }

        return;
    }

    /* Leer contenido de un archivo */
    if (str_eq_k(line, "cat") ||
        starts_with_k(line, "cat ")) {

        const char *nombre = line + 3;
        char ruta[VFS_MAX_PATH];
        const uint8_t *contenido;
        uint32_t longitud = 0;

        while (*nombre == ' ') nombre++;

        if (!*nombre) {
            vga_print("Uso: cat <archivo>\n");
            return;
        }

        if (user_resolve(cwd, nombre, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        if (vfs_read_view(ruta,&contenido,&longitud) != 0) {

            vga_print("Error al leer archivo\n");
            return;
        }

        if(longitud>VFS_TEXT_CAP){vga_print("Archivo grande: usa explorer/F3.\n");return;}
        for (uint32_t i = 0; i < longitud; i++) {
            vga_putc((char)contenido[i]);
        }

        vga_putc('\n');
        return;
    }

    /* Eliminar un archivo */
    if (str_eq_k(line, "rm") ||
        starts_with_k(line, "rm ")) {

        const char *nombre = line + 2;
        char ruta[VFS_MAX_PATH];

        while (*nombre == ' ') nombre++;

        if (!*nombre) {
            vga_print("Uso: rm <archivo>\n");
            return;
        }

        if (user_resolve(cwd, nombre, ruta) != 0) {
            vga_print("Error: ruta invalida\n");
            return;
        }

        if (vfs_remove_file(ruta, active_uid) == 0) {
            vga_print("Archivo eliminado: ");
            vga_print(ruta);
            vga_putc('\n');
        } else {
            vga_print("Error al eliminar archivo\n");
        }

        return;
    }

    /* Verificar memoria */
    if (str_eq_k(line, "memtest")) {
        probe_memory_real();
        return;
    }

    /* Limpiar pantalla */
    if (str_eq_k(line, "clear")) {
        vga_clear_screen(0x0F);
        return;
    }

    vga_print("Comando desconocido. Escribe 'help'\n");
}


void argos_main_loop(void) {
    /* Espera 4 segundos mostrando la pantalla de inicio */
    /* Sin espera adicional */

    vga_clear_screen(0x0F);
    vga_print("MiOS 2.0 | ARGOS - Preparando acceso...\n\n");

    info_boot_clock=info_clock();
    store_load();
    auth_gate();
    char cmd_buf[128];
    for (;;) {
        vga_print("[");vga_print(cwd);vga_print("]\nargos> ");
        read_line_vga(cmd_buf, sizeof(cmd_buf));
        exec_argos_cmd(cmd_buf);
    }
}
