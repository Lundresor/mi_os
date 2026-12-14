/* Dedicated IDE primary slave only. Explicit sync, two alternating snapshots. */
extern uint8_t *vfs_snapshot(void);
extern uint32_t vfs_snapshot_size(void);
static uint8_t store_tmp[600000];
static int store_slot=-1, store_ready=0;
static uint32_t store_gen=0;
static int store_io(uint32_t lba,uint16_t *b,int wr) {
    if(lba<2048 || lba>=6145) return 0;
    outb(0x1F6,0xF0); at_delay(); if(!at_wait(0)) return 0;
    outb(0x1F2,1); outb(0x1F3,lba&255); outb(0x1F4,(lba>>8)&255); outb(0x1F5,(lba>>16)&255);
    outb(0x1F7,wr?0x30:0x20); at_delay(); if(!at_wait(1)) return 0;
    for(int i=0;i<256;i++) { if(wr) __asm__ volatile("outw %0, %1"::"a"(b[i]),"Nd"((uint16_t)0x1F0)); else b[i]=ata_probe_word(); }
    at_delay(); if(!at_wait(0)) return 0;
    if(wr) { outb(0x1F7,0xE7); at_delay(); if(!at_wait(0)) return 0; } return 1;
}
static uint32_t store_hash(const uint8_t *p,uint32_t n) { uint32_t h=2166136261u; for(uint32_t i=0;i<n;i++) h=(h^p[i])*16777619u; return h; }
static int store_blank(uint16_t *b) { for(int i=0;i<256;i++) if(b[i]) return 0; return 1; }
static int store_scan(int slot,uint32_t *gen) {
    union { uint16_t w[256]; uint32_t d[128]; uint8_t b[512]; } b;
    uint32_t base=2048+2048*slot,n=vfs_snapshot_size();
    if(!store_io(base,b.w,0)) return -1;
    if(store_blank(b.w)) return 0;
    if(b.d[0]!=0x3153464Du || b.d[1]!=n || b.d[2]==0) return -1;
    *gen=b.d[2]; uint32_t hash=b.d[3];
    for(uint32_t off=0;off<n;off+=512) { if(!store_io(base+1+off/512,b.w,0)) return -1; for(uint32_t j=0;j<512 && off+j<n;j++) store_tmp[off+j]=b.b[j]; }
    return store_hash(store_tmp,n)==hash?1:-1;
}
static void store_load(void) {
    uint32_t n=vfs_snapshot_size(),g;
    if(n>sizeof(store_tmp) || ata_probe()!=1) { vga_print("[ERROR] Disco VFS no disponible. RAM solamente.\n"); return; }
    for(int s=0;s<2;s++) { int r=store_scan(s,&g); if(r==1 && (store_slot<0 || g>store_gen)) { for(uint32_t i=0;i<n;i++) vfs_snapshot()[i]=store_tmp[i]; store_slot=s; store_gen=g; } }
    if(store_slot>=0) { store_ready=1; vga_print("[OK] Archivos recuperados.\n"); return; }
    union {uint16_t w[256]; uint8_t b[512];} b;
    for(uint32_t l=2048;l<6144;l++) if(!store_io(l,b.w,0)||!store_blank(b.w)) { vga_print("[ERROR] Zona VFS no vacia o ilegible. Escritura bloqueada.\n"); return; }
    store_ready=1; vga_print("Disco VFS vacio. Usa sync para guardar.\n");
}
static void store_save(void) {
    union { uint16_t w[256]; uint32_t d[128]; uint8_t b[512]; } b;
    uint32_t n=vfs_snapshot_size(),base=2048+2048*(store_slot==0?1:0);
    if(!store_ready || ata_probe()!=1 || store_gen==0xffffffffu) goto fail;
    for(uint32_t off=0;off<n;off+=512) { for(uint32_t j=0;j<512;j++) b.b[j]=(off+j<n)?vfs_snapshot()[off+j]:0; if(!store_io(base+1+off/512,b.w,1)) goto fail; }
    for(int j=0;j<256;j++) b.w[j]=0;
    b.d[0]=0x3153464Du; b.d[1]=n; b.d[2]=store_gen+1; b.d[3]=store_hash(vfs_snapshot(),n);
    if(!store_io(base,b.w,1)) goto fail;
    uint32_t g; int slot=store_slot==0?1:0;
    if(store_scan(slot,&g)!=1 || g!=store_gen+1) goto fail;
    store_slot=slot; store_gen=g; vga_print("[OK] Archivos y carpetas guardados.\n"); return;
fail: vga_print("[ERROR] No se pudo guardar. No apagues sin respaldo.\n");
}
