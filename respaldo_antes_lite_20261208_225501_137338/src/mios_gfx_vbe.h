/* Phase 12.3.1: experimental BGA/DISPI 1024x768x32 test.
 * This is not a BIOS interrupt or a general GPU driver. No disk access. */
#define VBE_W 1024
#define VBE_H 768
#define VBE_SIZE (VBE_W*VBE_H*4u)
static uint32_t vbe_frame[VBE_W*VBE_H];
static uint32_t vbe_base,vbe_bytes,vbe_pci_id;
static unsigned vbe_id;
static void vbe_wr(unsigned i,unsigned v){__asm__ volatile("outw %0,%1"::"a"((uint16_t)i),"Nd"((uint16_t)0x1ce));__asm__ volatile("outw %0,%1"::"a"((uint16_t)v),"Nd"((uint16_t)0x1cf));}
static unsigned vbe_rd(unsigned i){uint16_t v;__asm__ volatile("outw %0,%1"::"a"((uint16_t)i),"Nd"((uint16_t)0x1ce));__asm__ volatile("inw %1,%0":"=a"(v):"Nd"((uint16_t)0x1cf));return v;}
static uint32_t vbe_vbox_bytes(void){uint32_t n;__asm__ volatile("inl %1,%0":"=a"(n):"Nd"((uint16_t)0x1cf));return n;}
/* Only known BGA PCI adapters on bus 0; do not probe/write PCI BARs. */
static int vbe_probe(void){
    vbe_base=vbe_bytes=vbe_pci_id=vbe_id=0;
    for(unsigned d=0;d<32;d++){
        if((net_pci(0,d,0,0)&65535u)==65535u)continue;
        unsigned nf=(net_pci(0,d,0,12)&0x00800000u)?8:1;
        for(unsigned f=0;f<nf;f++){
            uint32_t id=net_pci(0,d,f,0);
            if((net_pci(0,d,f,8)>>24)!=3)continue;
            vbe_pci_id=id;
            if(id!=0xbeef80eeu&&id!=0x11111234u)continue;
            uint32_t bar=net_pci(0,d,f,16),base=bar&~15u;
            /* Accept only an assigned 32-bit memory BAR above 1 GiB. */
            if((bar&7u)||base<0x40000000u||base>0xffffffffu-VBE_SIZE||!(net_pci(0,d,f,4)&2u))return 0;
            unsigned version=vbe_rd(0);
            vbe_id=version;
            if(!((version>=0xb0c2&&version<=0xb0c5)||(id==0xbeef80eeu&&version>=0xbe00&&version<=0xbe02)))return 0;
            uint32_t bytes=id==0xbeef80eeu?vbe_vbox_bytes():(uint32_t)vbe_rd(10)*65536u;
            vbe_bytes=bytes;
            if(bytes<VBE_SIZE||bytes>0x40000000u||(vbe_rd(4)&1u))return 0;
            vbe_base=base;return 1;
        }
    }return 0;
}
static int vbe_enter(void){
    if(!vbe_probe())return 0;
    if(!gfx_enter())return 0;
    vbe_wr(4,0);vbe_wr(1,VBE_W);vbe_wr(2,VBE_H);vbe_wr(3,32);
    vbe_wr(4,0x41);vbe_wr(6,VBE_W);vbe_wr(8,0);vbe_wr(9,0);
    if(vbe_rd(1)!=VBE_W||vbe_rd(2)!=VBE_H||vbe_rd(3)!=32||
       (vbe_rd(4)&0x41)!=0x41||vbe_rd(6)!=VBE_W||vbe_rd(7)<VBE_H||vbe_rd(8)||vbe_rd(9)){
        vbe_wr(4,0);gfx_leave();return 0;
    }
    return 1;
}
static void vbe_leave(void){vbe_wr(4,0);gfx_leave();}
static uint32_t vbe_rgb(unsigned r,unsigned g,unsigned b){return ((r&255)<<16)|((g&255)<<8)|(b&255);}
static void vbe_pixel(int x,int y,uint32_t c){if((unsigned)x<VBE_W&&(unsigned)y<VBE_H)vbe_frame[(unsigned)y*VBE_W+(unsigned)x]=c;}
static void vbe_rect(int x,int y,int w,int h,uint32_t c){
    if(w<=0||h<=0)return;
    /* Wide sums avoid overflow before clipping. */
    int64_t e=(int64_t)x+w,f=(int64_t)y+h;
    if(x<0)x=0;if(y<0)y=0;if(e>VBE_W)e=VBE_W;if(f>VBE_H)f=VBE_H;
    if(x>=e||y>=f)return;
    for(int j=y;j<f;j++)for(int i=x;i<e;i++)vbe_frame[(unsigned)j*VBE_W+(unsigned)i]=c;
}
static void vbe_text(int x,int y,const char *s,uint32_t c){
    unsigned height=(gfx_old.crt[9]&31)+1;
    for(unsigned n=0;s[n]&&x<VBE_W;n++,x+=8){
        const uint8_t *g=gfx_plane[2]+gfx_fontbase+(unsigned char)s[n]*32u;
        for(unsigned r=0;r<16;r++)for(unsigned b=0;b<8;b++)if(g[r*height/16]&(128u>>b))vbe_pixel(x+(int)b,y+(int)r,c);
    }
}
static void vbe_demo(int x,int y,unsigned color){
    static const uint32_t colors[]={0xff433e,0x36ce85,0x348cff,0xffcf3d,0xc061ee};
    vbe_rect(0,0,VBE_W,VBE_H,0x455468);
    vbe_rect(0,0,VBE_W,40,0x192f65);
    vbe_text(20,12,"MiOS | ARGOS VBE 1024 x 768 x 32",0xffffff);
    vbe_rect(24,56,976,662,0xaabacc);vbe_rect(28,60,968,654,0x111827);
    vbe_text(48,80,"Framebuffer lineal | RGB 24 bits de color en pixeles de 32 bits",0xffffff);
    vbe_text(48,112,"Gradientes: rojo / verde / azul / gris",0xffffff);
    for(unsigned i=0;i<896;i++){
        unsigned t=i*255/895;
        vbe_rect(64+(int)i,144,1,42,vbe_rgb(t,0,0));
        vbe_rect(64+(int)i,190,1,42,vbe_rgb(0,t,0));
        vbe_rect(64+(int)i,236,1,42,vbe_rgb(0,0,t));
        vbe_rect(64+(int)i,282,1,42,vbe_rgb(t,t,t));
    }
    vbe_rect(64,348,432,336,0xffffff);vbe_rect(64,348,432,32,0x192f65);
    vbe_text(76,356,"Prueba de texto y color",0xffffff);
    vbe_text(80,402,"1024 x 768 pixeles",0x111827);vbe_text(80,428,"16.777.216 colores RGB posibles",0x111827);
    for(unsigned j=0;j<176;j++)for(unsigned i=0;i<384;i++)vbe_pixel(88+(int)i,472+(int)j,vbe_rgb(i*255/383,j*255/175,255-i*255/383));
    vbe_rect(520,348,440,336,0x192f65);vbe_text(536,360,"Mover figura",0xffffff);
    vbe_rect(x,y,32,32,colors[color%5]);vbe_rect(x+10,y+10,12,12,0xffffff);
    vbe_rect(0,728,VBE_W,40,0x192f65);vbe_text(20,740,"Flechas: mover | C: color | Esc/F10: volver a consola",0xffffff);
}
static void vbe_present(void){volatile uint32_t *fb=(volatile uint32_t *)(uintptr_t)vbe_base;for(unsigned i=0;i<VBE_W*VBE_H;i++)fb[i]=vbe_frame[i];}
static int vbe_command(const char *line){
    if(str_eq_k(line,"help gfx32")){vga_print("gfxinfo: detectar BGA/VBE. gfx32: prueba 1024x768x32, Esc/F10 sale.\n");return 1;}
    if(str_eq_k(line,"gfxinfo")){
        int ok=vbe_probe();vga_print("PCI video: ");net_hex(vbe_pci_id&65535,4);vga_putc(':');net_hex(vbe_pci_id>>16,4);vga_print("\nDISPI ID: 0x");net_hex(vbe_id,4);vga_print("\nVRAM bytes: ");info_num(vbe_bytes);vga_print("\nFramebuffer: 0x");net_hex(vbe_base,8);vga_putc('\n');
        vga_print(ok?"[OK] BGA candidato para 1024x768x32. Usa gfx32.\n":"[AVISO] BGA no compatible o memoria insuficiente. Conserva VGA.\n");return 1;
    }
    if(!str_eq_k(line,"gfx32"))return 0;
    if(!vbe_enter()){vga_print("[ERROR] Modo BGA no disponible. Usa gfxinfo o gfxhd.\n");return 1;}
    int x=716,y=474;unsigned color=0;vbe_demo(x,y,color);vbe_present();gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);
    for(;;){int k=ex_key();if(k==27||k==309)break;
        if(k==258&&x>536)x-=4;else if(k==259&&x<924)x+=4;else if(k==256&&y>392)y-=4;else if(k==257&&y<648)y+=4;else if(k=='c'||k=='C')color=(color+1)%5;else continue;
        vbe_demo(x,y,color);vbe_present();
    }vbe_leave();vga_print("[OK] Consola restaurada.\n");return 1;
}
