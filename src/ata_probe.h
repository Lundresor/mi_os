/* ATA IDENTIFY only: primary slave, no disk writes. */
static inline uint16_t ata_probe_word(void) {
    uint16_t v; __asm__ volatile("inw %1, %0":"=a"(v):"Nd"((uint16_t)0x1F0)); return v;
}
static int ata_probe_wait(void) {
    for (unsigned i=0;i<1000000;i++) {
        uint8_t s=inb(0x1F7);
        if(s==0 || s==255) return 0;
        if(!(s&0x80)) return 1;
    }
    return 0;
}
static int ata_probe(void) {
    uint16_t w[256];
    outb(0x1F6,0xB0);
    for(int i=0;i<4;i++) (void)inb(0x3F6);
    if(!ata_probe_wait()) return 0;
    outb(0x1F2,0); outb(0x1F3,0); outb(0x1F4,0); outb(0x1F5,0);
    outb(0x1F7,0xEC);
    for(int i=0;i<4;i++) (void)inb(0x3F6);
    if(!ata_probe_wait() || inb(0x1F4) || inb(0x1F5)) return 0;
    for(unsigned i=0;i<1000000;i++) {
        uint8_t s=inb(0x1F7);
        if(s==0 || s==255) return 0;
        if(s&0x80) continue;
        if(s&0x21) return 0;
        if(s&8) {
            for(int j=0;j<256;j++) w[j]=ata_probe_word();
            uint32_t sectors=(uint32_t)w[60]|((uint32_t)w[61]<<16);
            return ((w[49]&0x200) && sectors==131072u) ? 1 : 2;
        }
    }
    return 0;
}
