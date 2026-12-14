/* Test only on primary slave, last sector of dedicated 64 MiB disk. */
static int at_wait(int drq) {
    for(unsigned i=0;i<2000000;i++) {
        uint8_t s=inb(0x1F7);
        if(!s || s==255) return 0;
        if(s&0x80) continue;
        if(s&0x21) return 0;
        if(drq ? (s&8) : !(s&8)) return 1;
    }
    return 0;
}
static void at_delay(void) { for(int i=0;i<4;i++) (void)inb(0x3F6); }
static int at_sector(uint16_t *buf,int write) {
    if(ata_probe()!=1) return 0;
    outb(0x1F6,0xF0); at_delay();
    if(!at_wait(0)) return 0;
    outb(0x1F2,1); outb(0x1F3,255); outb(0x1F4,255); outb(0x1F5,1);
    outb(0x1F7,write?0x30:0x20); at_delay();
    if(!at_wait(1)) return 0;
    for(int i=0;i<256;i++) {
        if(write) __asm__ volatile("outw %0, %1"::"a"(buf[i]),"Nd"((uint16_t)0x1F0));
        else buf[i]=ata_probe_word();
    }
    at_delay(); if(!at_wait(0)) return 0;
    if(write) { outb(0x1F7,0xE7); at_delay(); if(!at_wait(0)) return 0; }
    return 1;
}
static uint16_t at_pattern(int i) { return (uint16_t)(0x4D49u ^ (unsigned)i*257u); }
static void at_test(int write) {
    uint16_t b[256]; int blank=1, match=1;
    if(!at_sector(b,0)) { vga_print("[ERROR] Lectura ATA.\n"); return; }
    for(int i=0;i<256;i++) { if(b[i]) blank=0; if(b[i]!=at_pattern(i)) match=0; }
    if(match) { vga_print("[OK] Patron MiOS recuperado del disco.\n"); return; }
    if(!write) { vga_print(blank?"Sector de prueba vacio.\n":"Sector ocupado; no modificar.\n"); return; }
    if(!blank) { vga_print("[ERROR] Sector ocupado; escritura cancelada.\n"); return; }
    for(int i=0;i<256;i++) b[i]=at_pattern(i);
    if(!at_sector(b,1) || !at_sector(b,0)) { vga_print("[ERROR] Escritura o lectura ATA.\n"); return; }
    for(int i=0;i<256;i++) if(b[i]!=at_pattern(i)) { vga_print("[ERROR] Datos distintos.\n"); return; }
    vga_print("[OK] Escritura y lectura verificadas.\n");
}
