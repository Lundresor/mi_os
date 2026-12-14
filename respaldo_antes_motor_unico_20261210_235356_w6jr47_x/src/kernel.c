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
        hw_ram_total_kb = mbi->mem_upper + 1024; /* top of contiguous upper RAM */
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

/* Experimental PS/2 idle: own flat GDT, PIC remap, IRQ0 fallback and IRQ1 wake.
 * IF remains clear outside the wait. IRQ handlers never read keyboard data.
 * The existing Spanish decoder consumes each scan code in the foreground. */
static uint64_t lite_gdt[6] __attribute__((aligned(8)))={0,0x00cf9a000000ffffULL,0x00cf92000000ffffULL,0x00cffa000000ffffULL,0x00cff2000000ffffULL,0};
static volatile uint32_t lite_idle_waits;
static volatile uint32_t lite_idle_timer __attribute__((used)),lite_idle_keys __attribute__((used));
static int lite_idle_enabled,lite_idle_initialized;
__attribute__((naked)) static void lite_irq0(void){
    __asm__ volatile("push %eax; incl lite_idle_timer; mov $0x20,%al; out %al,$0x20; pop %eax; iret");
}
__attribute__((naked)) static void lite_irq1(void){
    __asm__ volatile("push %eax; incl lite_idle_keys; mov $0x20,%al; out %al,$0x20; pop %eax; iret");
}
__attribute__((naked)) static void lite_irq7(void){__asm__ volatile("iret");}
__attribute__((naked)) static void lite_irq15(void){__asm__ volatile("push %eax; mov $0x20,%al; out %al,$0x20; pop %eax; iret");}
static void lite_pic_write(uint16_t p,uint8_t v){outb(p,v);outb(0x80,0);}
static void lite_idle_init(void){
    if(lite_idle_initialized)return;
    idt_ptr_t g={sizeof(lite_gdt)-1,(uint32_t)(uintptr_t)lite_gdt};
    __asm__ volatile("cli; lgdt %0; ljmp $0x08,$1f; 1: mov $0x10,%%ax; mov %%ax,%%ds; mov %%ax,%%es; mov %%ax,%%fs; mov %%ax,%%gs; mov %%ax,%%ss"::"m"(g):"eax","memory");
    idt_set_gate(0x20,(uint32_t)(uintptr_t)lite_irq0,0x08,0x8e);
    idt_set_gate(0x21,(uint32_t)(uintptr_t)lite_irq1,0x08,0x8e);
    idt_set_gate(0x27,(uint32_t)(uintptr_t)lite_irq7,0x08,0x8e);
    idt_set_gate(0x2f,(uint32_t)(uintptr_t)lite_irq15,0x08,0x8e);
    lite_pic_write(0x21,0xff);lite_pic_write(0xa1,0xff);
    lite_pic_write(0x20,0x11);lite_pic_write(0xa0,0x11);
    lite_pic_write(0x21,0x20);lite_pic_write(0xa1,0x28);
    lite_pic_write(0x21,4);lite_pic_write(0xa1,2);
    lite_pic_write(0x21,1);lite_pic_write(0xa1,1);
    lite_pic_write(0x21,0xff);lite_pic_write(0xa1,0xff);
    lite_idle_initialized=1;
}
void lite_keyboard_idle(void){
    if(!lite_idle_enabled){__asm__ volatile("pause");return;}
    /* Timer one-shot ~50 ms ensures recovery even if PS/2 IRQ is absent. */
    outb(0x43,0x30);outb(0x40,0x0c);outb(0x40,0xe9);
    if(inb(0x64)&1)return;
    lite_idle_waits++;
    __asm__ volatile("sti; hlt; cli":::"memory");
}
static void lite_idle_set(int on){
    if(on){lite_idle_init();outb(0x21,0xfc);lite_idle_enabled=1;}
    else {lite_idle_enabled=0;if(lite_idle_initialized)outb(0x21,0xff);}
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

extern void argos_main_loop(void);

void kernel_main(uint32_t magic, uint32_t mbi_addr) {
    vga_limpiar();
    idt_init();
    leer_memoria_hardware(magic, mbi_addr);
    vfs_init();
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
    vga_print("[MEM] Probando lectura y escritura de una variable...\n");
    volatile uint32_t scratch = 0;
    volatile uint32_t *test_ptr = &scratch;
    uint32_t orig = *test_ptr;
    *test_ptr = 0xA5A55A5A;
    if (*test_ptr == 0xA5A55A5A) {
        vga_print("[OK] Escritura/lectura verificada en variable de prueba\n");
        *test_ptr = orig;
    } else {
        vga_print("[FALLO] Error de lectura/escritura de prueba\n");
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
    const char *title=" MiOS LITE | ARGOS                        help: comandos | menu: inicio ";
    for(int i=0;i<80;i++){VGA_MEM[i*2]=' ';VGA_MEM[i*2+1]=attr;}
    for(int i=0;title[i];i++)VGA_MEM[i*2]=title[i];
}
/* Tiles made of VGA text cells; no pixel framebuffer, fonts or textures. */
static void lite_home_item(const char *tag,const char *commands,unsigned char badge){
    unsigned char old=vga_attr;vga_print("  ");vga_attr=badge;
    vga_putc(219);vga_putc(' ');vga_print(tag);
    for(unsigned n=k_strlen(tag);n<12;n++)vga_putc(' ');
    vga_attr=old;vga_print("  ");vga_print(commands);vga_putc('\n');
}
static void ui_home(void){
    vga_clear_screen(ui_attr);ui_header();ui_fixed=1;vga_row=2;
    vga_print("Bienvenido, ");vga_print(account_name(active_uid));vga_print(".  ");
    vga_print(active_uid?"Sesion: usuario\n":"Sesion: administrador\n");
#if MIOS_RAM_PROFILE == 16
    vga_print("Perfil compacto: 16 MiB | VGA texto 80x25\n\n");
#else
    vga_print("Perfil ampliado: 32 MiB | VGA texto 80x25\n\n");
#endif
    lite_home_item("ARCHIVOS","explorer | ls | tree | cd | cat | touch",0x1e);
    lite_home_item("SEGURIDAD","whoami | passwd | chmod | logout",0x1d);
    lite_home_item("APARIENCIA","settings | themes | color | bgcolor",0x1b);
    lite_home_item("SISTEMA","date | time | timezone | sysinfo | sync",0x1f);
    lite_home_item("RED","connect | dns | ping | browser | hostpage",0x1a);
    lite_home_item("UTILIDADES","academic | downloads | library | diagnostics",0x1e);
    lite_home_item("MODO LITE","desktop | liteinfo | storageinfo | idleinfo",0x1b);
    vga_print("\n  F2/Tab: menu de comandos | Arriba/abajo: historial de pantalla.\n  Izq/der: editar | Ctrl+C/V: linea | help: comandos.\n\n");
}
static void ui_load(void){
    user_record r;ui_attr=15;
    if(ata_probe()==1 && store_io(6160+active_uid,r.w,0) && r.d[0]==0x3449554d && r.d[2]==store_hash(r.b,8) && r.d[3]==store_hash((const uint8_t*)account_name(active_uid),k_strlen(account_name(active_uid))) && r.d[1]<128 && (r.d[1]&15)!=((r.d[1]>>4)&7))ui_attr=r.d[1];
    ui_home();
}
static int ui_save(void){user_record r={0},old;unsigned l=6160+active_uid;if(ata_probe()!=1||!store_io(l,old.w,0))return 0;if(!store_blank(old.w)&&(old.d[0]!=0x3449554d||old.d[2]!=store_hash(old.b,8)))return 0;r.d[0]=0x3449554d;r.d[1]=ui_attr;r.d[2]=store_hash(r.b,8);r.d[3]=store_hash((const uint8_t*)account_name(active_uid),k_strlen(account_name(active_uid)));return store_io(l,r.w,1);}
static unsigned ui_rtc(unsigned reg){outb(0x70,reg);return inb(0x71);}
static void ui_two(unsigned n){vga_putc('0'+n/10);vga_putc('0'+n%10);}
static void ui_clock(int date);
static int ui_command(char *line){
 if(str_eq_k(line,"menu")||str_eq_k(line,"clear")){ui_home();return 1;}
 if(str_eq_k(line,"themes")){for(int i=0;i<6;i++){vga_print(ui_names[i]);vga_putc('\n');}return 1;}
 if(str_eq_k(line,"hostname")){vga_print("MiOS-ARGOS\n");return 1;}
 if(str_eq_k(line,"date")||str_eq_k(line,"time")){ui_clock(line[0]=='d');return 1;}
 if(str_eq_k(line,"banner")){vga_print("=== MiOS LITE | SISTEMA OPERATIVO ARGOS ===\n");return 1;}
 if(str_eq_k(line,"resettheme")){ui_attr=15;goto save;}
 if(starts_with_k(line,"theme ")){for(int i=0;i<6;i++)if(str_eq_k(line+6,ui_names[i])){ui_attr=ui_colors[i];goto save;}goto invalid;}
 if(str_eq_k(line,"color")||str_eq_k(line,"bgcolor")){vga_print("color 0-15 | bgcolor 0-7\n");return 1;}
 if(starts_with_k(line,"color ")||starts_with_k(line,"bgcolor ")){int bg=line[0]=='b';char *p=line+(bg?8:6);unsigned n=0;if(!*p)goto invalid;while(*p){if(*p<'0'||*p>'9'||n>15)goto invalid;n=n*10+*p++-'0';}if(n>(bg?7:15))goto invalid;unsigned x=bg?((ui_attr&15)|(n<<4)):((ui_attr&112)|n);if((x&15)==(x>>4))goto invalid;ui_attr=x;goto save;}
 return 0;
 save:ui_home();vga_print(ui_save()?"[OK] Apariencia guardada.\n":"[AVISO] Apariencia temporal; no se pudo guardar.\n");return 1;
 invalid:vga_print("Valor invalido. Usa themes, color o bgcolor.\n");return 1;
}


#define MIOS_HTTP_CAP (MIOS_HTTP_BODY_CAP+256u*1024u)
#include "mios_info.h"
#include "mios_explorer.h"
#include "mios_net.h"
#include "mios_crypto.h"
#include "mios_bear.h"
#include "mios_tls.h"
#include "mios_js.h"
#include "mios_http.h"
#include "mios_download.h"
#include "mios_console_menu.h"
#include "mios_academic.h"
#include "mios_protect.h"

/* MiOS Lite: solo modo texto, sin framebuffer ni lector PDF. */
static int lite_host_command(const char *line){
    if(str_eq_k(line,"help hosttest")){vga_print("hosttest: prueba opcional HTTP del PC en 10.0.2.2:8223.\n");return 1;}
    if(!str_eq_k(line,"hosttest"))return 0;
    if(active_uid){vga_print("Solo administrador.\n");return 1;}
    if(!ready){vga_print("Ejecuta connect primero.\n");return 1;}
    if(http_fetch("http://10.0.2.2:8223/health",0)&&http_code==200&&http_n-http_body==7&&http_prefix(http_buf+http_body,7,"MIOS OK"))vga_print("[OK] PC 10.0.2.2:8223 - HTTP 200 - MIOS OK\n");else vga_print("[ERROR] Servicio local no disponible. Internet no depende de el.\n");return 1;
}

/* MiOS Lite 17.9-17.16. VGA cells only; no new video buffers.
 * All application calls use the existing command dispatcher and permissions. */
static void exec_argos_cmd(char *line);
/* 17.27-17.36: configuration in VGA text, no new static work buffers. */
static const char *const cfg_names[]={"Temas","Color de texto","Color de fondo","Usuarios","Contrasenas","Red","Fecha y hora","Hardware","Reposo CPU","Restablecer"};
static void cfg_line(int y,const char *s){ex_text(y,30,48,s,ui_attr);}
static void cfg_num(int y,const char *s,unsigned n){char b[12];cfg_line(y,s);ed_num(b,n);ex_text(y,57,20,b,ui_attr);}
static void cfg_ip(int y,const char *s,uint32_t n){char b[16];unsigned pos=0;for(int i=3;i>=0;i--){char t[12];ed_num(t,(n>>(i*8))&255);for(int j=0;t[j];j++)b[pos++]=t[j];if(i)b[pos++]='.';}b[pos]=0;cfg_line(y,s);ex_text(y,48,29,b,ui_attr);}
static unsigned cfg_attr(int sel,int val){return sel==0?ui_colors[val]:sel==1?(ui_attr&112)|val:(ui_attr&15)|(val<<4);}
static int cfg_valid(unsigned a){return (a&15)!=((a>>4)&7);}
static void cfg_draw(int sel,int val,const char *msg){
    ex_screen(" MiOS LITE | CENTRO DE CONFIGURACION");
    ex_text(2,2,76,"",ui_attr);ex_text(2,2,9,"Usuario:",ui_attr);ex_text(2,12,25,account_name(active_uid),ui_attr);ex_text(2,43,34,active_uid?"Sesion: usuario":"Sesion: administrador",ui_attr);
    ex_text(4,2,25," OPCIONES",0x1b);ex_text(4,30,48,cfg_names[sel],0x1b);
    for(int i=0;i<10;i++){char b[2]={(char)('0'+(i+1)%10),0};unsigned a=i==sel?0x1e:ui_attr;ex_text(5+i,2,25,"",a);ex_text(5+i,3,1,b,a);ex_text(5+i,6,21,cfg_names[i],a);}
    if(sel<=2){unsigned a=cfg_attr(sel,val);if(sel==0){for(int i=0;i<6;i++)ex_text(6+i,30,25,ui_names[i],i==val?0x1e:ui_attr);}else {cfg_num(6,"Color seleccionado:",val);for(int i=0;i<(sel==1?16:8);i++){char b[3];ed_num(b,i);unsigned ca=sel==1?(unsigned)i:((unsigned)i<<4)|((i==7)?0:15);if(i==0&&sel==1)ca=0x70;ex_text(8+i/8,30+(i%8)*6,5,b,ca);}}
        cfg_line(13,"Vista previa:");ex_text(14,30,48," MiOS Lite | ARGOS ",a);ex_text(15,30,48," Texto de ejemplo 123 ABC ",a);cfg_line(17,cfg_valid(a)?"Enter: aplicar y guardar":"Texto y fondo iguales: no permitido");cfg_line(19,"Izq/Der: cambiar opcion");}
    else if(sel==3){if(active_uid||!accounts_ok)cfg_line(6,"Administracion de cuentas restringida.");else{int row=5;for(int i=0;i<16;i++)if(!i||accounts[i].d[0]){ex_text(row,30,23,account_name(i),ui_attr);ex_text(row++,54,23,i?"Usuario":"Administrador",ui_attr);}}}
    else if(sel==4){cfg_line(6,"Enter: cambiar mi contrasena");cfg_line(8,"Se solicita la clave actual.");cfg_line(9,"Las contrasenas permanecen ocultas.");if(!active_uid)cfg_line(11,"A: cambiar clave de otra cuenta");}
    else if(sel==5){cfg_line(6,!ready?"Ethernet sin iniciar":(er(8)&2)?"Enlace activo":"Enlace caido");cfg_line(7,dhcp_bound?"DHCP configurado":"DHCP no configurado");if(ready){cfg_ip(9,"IP:",ip);cfg_ip(10,"Gateway:",gw);cfg_ip(11,"DNS:",dns);}cfg_line(13,"Internet nativo; host PC opcional.");if(!active_uid){cfg_line(15,"Enter: conectar DHCP");cfg_line(16,"D: desconectar | P: probar ping");cfg_line(17,"N: probar DNS | T: probar host 8223");}else cfg_line(15,"Cambios de red: solo administrador.");}
    else if(sel==6){char t[6],d[11],z[7];uint32_t raw=info_clock();local_clock_format(local_clock_shift(raw,local_offset_hours),t,d);local_zone_label(z);cfg_line(6,"Hora local:");ex_text(6,47,10,t,ui_attr);cfg_line(7,"Fecha local:");ex_text(7,47,12,d,ui_attr);cfg_line(8,"Zona:");ex_text(8,47,10,z,ui_attr);local_clock_format(raw,t,d);cfg_line(10,"RTC (UTC):");ex_text(10,47,10,t,ui_attr);cfg_line(11,"Fecha RTC:");ex_text(11,47,12,d,ui_attr);cfg_line(13,"Enter/F5: actualizar lectura");cfg_line(15,active_uid?"Zona: solo administrador":"Izq/Der: ajustar zona temporal");if(!active_uid)cfg_line(16,"R: restablecer UTC-05");cfg_line(18,"No cambia el reloj RTC ni TLS.");}
    else if(sel==7){cfg_num(6,"Perfil RAM (MiB):",MIOS_RAM_PROFILE);cfg_num(8,"RAM mapa (KiB):",hw_mmap_usable_kb);cfg_num(10,"VFS (KiB):",VFS_POOL_CAP/1024);cfg_num(12,"HTTP (KiB):",MIOS_HTTP_CAP/1024);cfg_line(14,"Pantalla VGA texto 80x25");cfg_line(16,store_ready?"Persistencia: habilitada":"Persistencia: no disponible");cfg_line(18,"Enter: informacion detallada");}
    else if(sel==8){cfg_line(6,lite_idle_enabled?"Reposo HLT: ON (experimental)":"Reposo HLT: OFF");cfg_num(8,"Esperas HLT:",lite_idle_waits);cfg_num(10,"IRQ0 temporizador:",lite_idle_timer);cfg_num(12,"IRQ1 teclado:",lite_idle_keys);cfg_line(15,active_uid?"Solo administrador puede cambiarlo":"Enter: alternar reposo temporal");cfg_line(17,"Se desactiva al reiniciar.");}
    else {cfg_line(6,"Restaurar tema original (blanco/negro).");cfg_line(8,"No modifica usuarios ni archivos.");cfg_line(10,"Enter: solicitar confirmacion.");}
    ex_text(21,2,76,msg,ui_attr);
    ex_text(23,0,80,sel==3&&!active_uid&&accounts_ok?" A: crear usuario | B: borrar cuenta | Enter: listar | F10: salir":" Arriba/Abajo: seccion | Izq/Der: opcion | Enter: aplicar/abrir",0x1f);
    ex_text(24,0,80," F1 Ayuda | F5 Actualizar | Esc/F10 Salir | 1-9/0: seccion",0x1f);
    outb_port(0x3d4,0x0a);outb_port(0x3d5,0x20);
}
static int cfg_choice(int sel){if(sel==0){for(int i=0;i<6;i++)if(ui_attr==ui_colors[i])return i;return 0;}return sel==1?ui_attr&15:sel==2?(ui_attr>>4)&7:0;}
static void cfg_run(const char *s){char cmd[64];cpy_k(cmd,s,sizeof cmd);ui_home();console_cursor(vga_row*80+vga_col);exec_argos_cmd(cmd);vga_print("\nPulsa una tecla para volver a Configuracion.\n");ex_key();}
static void cfg_account(const char *prefix,int remove){char name[21],cmd[64];if(active_uid||!accounts_ok)return;ex_screen(" MiOS LITE | ADMINISTRAR CUENTAS");console_cursor(22*80);if(!ex_input(" Nombre de usuario (Esc cancela):",name,sizeof name)||!valid_name(name))return;
    if(remove){if(account_find(name)<=0)return;ex_screen(" MiOS LITE | CONFIRMAR ELIMINACION");cfg_line(6,"Se elimina la cuenta, no su carpeta.");cfg_line(8,name);cfg_line(10,"S: confirmar | otra tecla: cancelar");int k=ex_key();if(k!='s'&&k!='S')return;}
    unsigned n=0;while(prefix[n]){cmd[n]=prefix[n];n++;}cpy_k(cmd+n,name,sizeof cmd-n);cfg_run(cmd);
}
static void lite_settings(void){int sel=0,val=cfg_choice(0);const char *msg="Preferencias personales y ajustes del sistema.";for(;;){cfg_draw(sel,val,msg);int k=ex_key();msg="";if(k==27||k==309)break;
    if(k==300){ex_screen(" MiOS LITE | AYUDA DE CONFIGURACION");ex_text(3,2,76,"Arriba/Abajo: elegir seccion. Izq/Der: tema, color o zona.",ui_attr);ex_text(5,2,76,"Enter: aplicar o abrir. F5: actualizar. Esc/F10: salir.",ui_attr);ex_text(7,2,76,"Temas y colores se guardan por usuario si el disco lo permite.",ui_attr);ex_text(9,2,76,"Zona y reposo son temporales. Red y cuentas: solo administrador.",ui_attr);ex_text(11,2,76,"Pulsa una tecla para volver.",ui_attr);ex_key();continue;}
    if(k==256||k==257||k==9||(k>='0'&&k<='9')){sel=k>='0'&&k<='9'?(k=='0'?9:k-'1'):(sel+(k==256?9:1))%10;val=cfg_choice(sel);continue;}
    if(k==304)continue;
    if(sel<=2){int max=sel==0?6:sel==1?16:8;if(k==258||k==259)val=(val+(k==258?max-1:1))%max;else if(k==10){unsigned a=cfg_attr(sel,val);if(!cfg_valid(a))msg="Combinacion de colores invalida.";else{ui_attr=a;msg=ui_save()?"[OK] Apariencia guardada.":"[AVISO] Apariencia temporal; no se pudo guardar.";}}continue;}
    if(sel==3&&!active_uid&&accounts_ok){if(k=='a'||k=='A')cfg_account("adduser ",0);else if(k=='b'||k=='B')cfg_account("deluser ",1);else if(k==10)cfg_run("users");}
    else if(sel==4){if(k==10)cfg_run("passwd");else if(!active_uid&&(k=='a'||k=='A'))cfg_account("passwd ",0);}
    else if(sel==5&&!active_uid){if(k==10)cfg_run("connect");else if(k=='d'||k=='D')cfg_run("disconnect");else if(k=='p'||k=='P')cfg_run("ping 8.8.8.8");else if(k=='n'||k=='N')cfg_run("dns google.com");else if(k=='t'||k=='T')cfg_run("hosttest");}
    else if(sel==6&&!active_uid){if(k==258&&local_offset_hours> -12)local_offset_hours--;else if(k==259&&local_offset_hours<14)local_offset_hours++;else if(k=='r'||k=='R')local_offset_hours=-5;}
    else if(sel==7&&k==10)cfg_run("sysinfo");
    else if(sel==8&&!active_uid&&k==10){lite_idle_set(!lite_idle_enabled);msg="Reposo experimental actualizado; temporal.";}
    else if(sel==9&&k==10){cfg_line(13,"S: confirmar | otra tecla: cancelar");int a=ex_key();if(a=='s'||a=='S'){ui_attr=15;msg=ui_save()?"[OK] Tema original guardado.":"[AVISO] Tema original temporal.";}}
    }ui_home();console_cursor(vga_row*80+vga_col);
}

static const struct {const char *title,*desc,*cmd,*icon;unsigned color,admin,wait;} lite_apps[]={
 {"Archivos","Explorar y editar","explorer"," **""***""***",0x0e,0,0},
 {"Navegador","Internet de texto","browser","***""* *""***",0x0b,1,0},
 {"Academic","Buscar articulos","academic"," * ""***"" * ",0x0d,1,0},
 {"Descargas","Gestion HTTPS","downloads"," * ""***""***",0x0a,1,0},
 {"Sistema","Informacion RAM/CPU","sysinfo","***""* *"" * ",0x0b,0,1},
 {"Almacenamiento","Capacidad y disco","storageinfo","***""***""* *",0x0e,1,1},
 {"Configuracion","Ajustes del sistema","settings","* *"" * ""* *",0x0d,0,0},
 {"Red","Conectar DHCP","connect","* *"" * ""* *",0x0a,1,1},
 {"Terminal","Volver a consola",0,"*  "" * ""***",0x0f,0,0}
};
static int lite_desktop_allowed(int i){return !lite_apps[i].admin||!active_uid;}
static void lite_desktop_status(void){
    char t[6],d[11],z[7],b[12];
    local_clock_format(local_clock_shift(info_clock(),local_offset_hours),t,d);local_zone_label(z);
    ex_text(0,0,80," MiOS LITE | ARGOS DESKTOP",0x1f);
    ex_text(0,55,10,d,0x1f);ex_text(0,66,5,t,0x1f);ex_text(0,72,6,z,0x1f);
    ex_text(2,2,8,"Usuario:",ui_attr);ex_text(2,11,26,account_name(active_uid),ui_attr);
    ex_text(2,40,38,active_uid?"Sesion: usuario":"Sesion: administrador",ui_attr);
    ex_text(3,2,76,"Elige una aplicacion con las flechas, numeros o Enter.",ui_attr);
    ex_text(20,0,80,"",0x1f);
    ex_text(20,2,23,!ready?"RED: sin iniciar":!(er(8)&2)?"RED: enlace caido":dhcp_bound?"RED: DHCP OK":"RED: enlace activo",0x1f);
    ex_text(20,27,10,"RAM mapa:",0x1f);ed_num(b,hw_mmap_usable_kb);ex_text(20,37,9,b,0x1f);ex_text(20,46,3,"KiB",0x1f);
    ex_text(20,53,25,store_ready?"DISCO: disponible":"DISCO: no disponible",0x1f);
    ex_text(21,2,76,"",ui_attr);
    if(!active_uid){const vfs_node_t *n=(const vfs_node_t*)vfs_snapshot();unsigned bytes=0;for(int i=0;i<VFS_MAX_NODES;i++)if(n[i].used&&n[i].type==NODE_FILE)bytes+=n[i].size;
        ex_text(21,2,12,"VFS usado:",ui_attr);ed_num(b,(bytes+1023)/1024);ex_text(21,14,7,b,ui_attr);ex_text(21,21,2,"/",ui_attr);ed_num(b,VFS_POOL_CAP/1024);ex_text(21,23,7,b,ui_attr);ex_text(21,30,3,"KiB",ui_attr);}
    ex_text(21,43,34,lite_idle_enabled?"Reposo CPU: ON (experimental)":"Reposo CPU: OFF",ui_attr);
}
static void lite_desktop_draw(int sel,int list){
    ex_screen(" MiOS LITE | ARGOS DESKTOP");lite_desktop_status();
    if(list){ex_text(4,2,76," APLICACIONES | Enter: abrir | F2/Esc: volver a mosaicos",0x1b);
        for(int i=0;i<9;i++){int y=5+i;unsigned a=i==sel?0x1e:ui_attr;char num[2]={(char)('1'+i),0};ex_text(y,2,76,"",a);ex_text(y,3,1,num,a);ex_text(y,6,23,lite_apps[i].title,a);ex_text(y,31,28,lite_apps[i].desc,a);if(!lite_desktop_allowed(i))ex_text(y,60,17,"Solo admin",a);}}
    else for(int i=0;i<9;i++){
        int x=2+(i%3)*26,y=5+(i/3)*5;unsigned a=i==sel?0x1e:0x07;unsigned fg=lite_desktop_allowed(i)?lite_apps[i].color:0x08;
        for(int r=0;r<4;r++)ex_text(y+r,x,24,"",a);
        char num[2]={(char)('1'+i),0};ex_text(y,x+1,1,num,a);ex_text(y,x+3,20,lite_apps[i].title,a);
        for(int r=0;r<3;r++)for(int c=0;c<3;c++){char ch[2]={lite_apps[i].icon[r*3+c]=='*'?(char)219:' ',0};ex_text(y+1+r,x+1+c,1,ch,(a&0x70)|(fg&15));}
        ex_text(y+2,x+5,19,lite_desktop_allowed(i)?lite_apps[i].desc:"Solo administrador",a);
        if(i==sel)ex_text(y+3,x+5,19,"[Enter] Abrir",a);
    }
    ex_text(23,0,80," F1 Ayuda | F2 Aplicaciones | F5 Actualizar | F10 Terminal",0x1f);
    ex_text(24,0,80," Flechas/Tab: elegir | 1-9: abrir | Enter: abrir | Esc: volver",0x1f);
    outb_port(0x3d4,0x0a);outb_port(0x3d5,0x20);
}
static void lite_desktop(void){
    int sel=0,list=0;
    for(;;){lite_desktop_draw(sel,list);int k=ex_key();
        if(k==309||(k==27&&!list))break;
        if(k==301||k==27){list=!list;continue;}
        if(k==304)continue;
        if(k==300){ex_screen(" MiOS LITE | AYUDA DEL ESCRITORIO");ex_text(3,2,76,"Modo texto VGA 80x25. No usa imagenes ni raton.",ui_attr);ex_text(5,2,76,"Flechas/Tab: elegir. Enter o 1-9: abrir aplicacion.",ui_attr);ex_text(7,2,76,"F2: lista de aplicaciones. F5: actualizar reloj e indicadores.",ui_attr);ex_text(9,2,76,"Las aplicaciones conservan sus permisos y teclas originales.",ui_attr);ex_text(11,2,76,"F10: terminal. Esc: volver. Pulsa una tecla.",ui_attr);ex_key();continue;}
        if(k==9||k==259){sel=(sel+1)%9;continue;}
        if(k==258){sel=(sel+8)%9;continue;}
        if(k==256){sel=(sel+(list?8:6))%9;continue;}
        if(k==257){sel=(sel+(list?1:3))%9;continue;}
        if(k>='1'&&k<='9'){sel=k-'1';k=10;}
        if(k!=10)continue;
        if(!lite_apps[sel].cmd)break;
        if(!lite_desktop_allowed(sel)){ex_text(22,2,76,"Acceso restringido: solo administrador. Pulsa una tecla.",0x4f);ex_key();continue;}
        char cmd[32];cpy_k(cmd,lite_apps[sel].cmd,sizeof cmd);ui_home();exec_argos_cmd(cmd);
        if(lite_apps[sel].wait){vga_print("\nPulsa una tecla para regresar al escritorio.\n");ex_key();}
    }
    ui_home();console_cursor(vga_row*80+vga_col);
}

static void exec_argos_cmd(char *line) {
    while (*line == ' ') line++;
    if (!*line) return;
    if(str_eq_k(line,"settings")){lite_settings();return;}
    if(str_eq_k(line,"help settings")){vga_print("settings: centro de configuracion VGA. F1 ayuda, F10 salir.\n");return;}
    if(str_eq_k(line,"desktop")){lite_desktop();return;}
    if(str_eq_k(line,"help desktop")){vga_print("desktop: escritorio VGA de texto. F2 aplicaciones, F10 terminal.\n");return;}
    if(str_eq_k(line,"explorer")){explorer();return;}
    if(str_eq_k(line,"help explorer")){vga_print("explorer: abre gestor interactivo. F1 ayuda.\n");return;}
    if(str_eq_k(line,"idle on")||str_eq_k(line,"idle off")){
        if(active_uid){vga_print("Solo administrador.\n");return;}
        lite_idle_set(str_eq_k(line,"idle on"));vga_print(lite_idle_enabled?"Reposo experimental ON (temporal).\n":"Reposo OFF.\n");return;
    }
    if(str_eq_k(line,"idleinfo")||str_eq_k(line,"help idle")){
        vga_print(lite_idle_enabled?"Reposo: ON\n":"Reposo: OFF\n");
        info_field("Esperas HLT: ",lite_idle_waits,"");info_field("IRQ0: ",lite_idle_timer,"");info_field("IRQ1: ",lite_idle_keys,"");vga_print("idle on/off (admin; temporal).\n");return;
    }
    if (mp_command(line)) return;
    if (js_command(line)) return;
    if (lite_host_command(line)) return;
    if (tls_command(line)) return;
    if (bear_command(line)) return;
    if (crypto_command(line)) return;
    if (academic_command(line)) return;
    if (download_command(line)) return;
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
        vga_print("=== COMANDOS DE ARGOS LITE ===\n");
        vga_print("help                 Mostrar ayuda\ndesktop              Escritorio de texto interactivo\nsettings             Centro de configuracion\n");
        vga_print("RED: connect | tcptest | hosttest | browser | hostpage | pc8223\n");
        vga_print("tlsinfo rngtest cryptotest\njsinfo | jstest | js EXPRESION | jsmem | webinfo\njsrepl | jsdom | jsdomtest | jslimits\n");
        vga_print("download URL ARCHIVO | downloads | downloadinfo | downloadstats | fileinfo ARCHIVO\n");
        vga_print("F2/Tab: menu | Ctrl+C/V: linea | flechas: revisar pantalla\nacademic: buscador interactivo | academic TEMA: consulta Crossref\nlibrary: biblioteca local de PDF\n");
        vga_print("sysinfo neofetch cpuinfo meminfo liteinfo df uptime version\nhistory about diagnostics reboot shutdown help comando\n");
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
    /* Inicio directo: sin animacion ni pausa artificial. */
    vga_clear_screen(0x0F);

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
