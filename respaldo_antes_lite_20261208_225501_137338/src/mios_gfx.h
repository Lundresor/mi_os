/* Phase 12.2.1: reversible VGA mode 13h, no disk access. */
#define GFX_W 320
#define GFX_H 200
#ifndef GFX_FB
#define GFX_FB ((volatile uint8_t *)0xA0000u)
#endif
static uint8_t gfx_plane[4][65536];
static uint8_t gfx_saved_palette[768];
static uint8_t gfx_frame[GFX_W*GFX_H];
static struct {uint8_t misc,seq[5],crt[25],gc[9],ac[21],mask;} gfx_old;
static unsigned gfx_fontbase;
static void gfx_reg(unsigned p,unsigned i,unsigned v){outb(p,i);outb(p+1,v);}
static uint8_t gfx_get(unsigned p,unsigned i){outb(p,i);return inb(p+1);}
static void gfx_ac(unsigned i,unsigned v){(void)inb(0x3da);outb(0x3c0,i);outb(0x3c0,v);}
static void gfx_pas(unsigned on){(void)inb(0x3da);outb(0x3c0,on?0x20:0);(void)inb(0x3da);}
static void gfx_blank(void){gfx_reg(0x3c4,1,gfx_get(0x3c4,1)|0x20);gfx_pas(0);}
static void gfx_unblank(unsigned clock){gfx_pas(1);gfx_reg(0x3c4,1,clock);}
/* Explicit planar CPU addressing, write mode 0, no set/reset or bit mask. */
static void gfx_planar(void){
    gfx_reg(0x3c4,4,0x06);gfx_reg(0x3ce,0,0);gfx_reg(0x3ce,1,0);
    gfx_reg(0x3ce,3,0);gfx_reg(0x3ce,5,0);gfx_reg(0x3ce,6,0x05);gfx_reg(0x3ce,8,0xff);
}
static void gfx_load(unsigned misc,const uint8_t *seq,const uint8_t *crt,const uint8_t *gc,const uint8_t *ac){
    /* Keep the screen blank until the caller has restored or drawn memory. */
    gfx_reg(0x3c4,0,1);outb(0x3c2,misc);
    for(unsigned i=1;i<5;i++)gfx_reg(0x3c4,i,i==1?(seq[i]|0x20):seq[i]);
    gfx_reg(0x3c4,0,3);
    gfx_reg(0x3d4,0x11,gfx_get(0x3d4,0x11)&0x7f);
    gfx_reg(0x3d4,3,gfx_get(0x3d4,3)|0x80);
    for(unsigned i=0;i<25;i++)if(i!=0x11)gfx_reg(0x3d4,i,crt[i]);
    gfx_reg(0x3d4,0x11,crt[0x11]);
    for(unsigned i=0;i<9;i++)gfx_reg(0x3ce,i,gc[i]);
    for(unsigned i=0;i<21;i++)gfx_ac(i,ac[i]);
    gfx_pas(0);
}
static int gfx_enter(void){
    static const uint8_t seq[]={3,1,15,0,0x0e};
    static const uint8_t crt[]={0x5f,0x4f,0x50,0x82,0x54,0x80,0xbf,0x1f,0,0x41,0,0,0,0,0,0,0x9c,0x8e,0x8f,0x28,0x40,0x96,0xb9,0xa3,0xff};
    static const uint8_t gc[]={0,0,0,0,0,0x40,0x05,0x0f,0xff};
    static const uint8_t ac[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0x41,0,0x0f,0,0};
    static const uint8_t colors[16][3]={{0,0,0},{5,12,27},{8,34,26},{8,38,48},{47,12,14},{36,16,43},{52,35,9},{42,46,50},{18,22,28},{18,36,63},{18,58,35},{20,55,60},{63,26,20},{58,34,62},{63,55,25},{63,63,63}};
    gfx_old.misc=inb(0x3cc);
    /* Only switch from a legacy colour VGA text mode. */
    if(!(gfx_old.misc&1))return 0;
    for(unsigned i=0;i<5;i++)gfx_old.seq[i]=gfx_get(0x3c4,i);
    for(unsigned i=0;i<25;i++)gfx_old.crt[i]=gfx_get(0x3d4,i);
    for(unsigned i=0;i<9;i++)gfx_old.gc[i]=gfx_get(0x3ce,i);
    if((gfx_old.seq[4]&8)||(gfx_old.gc[6]&0x0c)!=0x0c||(gfx_old.gc[6]&1))return 0;
    for(unsigned i=0;i<21;i++){(void)inb(0x3da);outb(0x3c0,i|0x20);gfx_old.ac[i]=inb(0x3c1);}
    gfx_pas(1);
    if(gfx_old.ac[16]&1)return 0;
    gfx_old.mask=inb(0x3c6);outb(0x3c7,0);
    for(unsigned i=0;i<768;i++)gfx_saved_palette[i]=inb(0x3c9);
    gfx_blank();gfx_planar();
    for(unsigned p=0;p<4;p++){gfx_reg(0x3ce,4,p);for(unsigned i=0;i<65536;i++)gfx_plane[p][i]=GFX_FB[i];}
    /* Font A selection: low 2 bits plus high bank bit. */
    unsigned map=((gfx_old.seq[3]>>2)&3)|((gfx_old.seq[3]>>3)&4);
    gfx_fontbase=(map&3)*16384u+(map&4?8192u:0u);
    gfx_load(0x63,seq,crt,gc,ac);outb(0x3c6,0xff);outb(0x3c8,0);
    for(unsigned i=0;i<16;i++)for(unsigned j=0;j<3;j++)outb(0x3c9,colors[i][j]);
    return 1;
}
static void gfx_leave(void){
    gfx_blank();gfx_planar();
    for(unsigned p=0;p<4;p++){gfx_reg(0x3c4,2,1u<<p);for(unsigned i=0;i<65536;i++)GFX_FB[i]=gfx_plane[p][i];}
    gfx_load(gfx_old.misc,gfx_old.seq,gfx_old.crt,gfx_old.gc,gfx_old.ac);
    outb(0x3c6,gfx_old.mask);outb(0x3c8,0);
    for(unsigned i=0;i<768;i++)outb(0x3c9,gfx_saved_palette[i]);
    gfx_unblank(gfx_old.seq[1]);
}
static void gfx_pixel(int x,int y,uint8_t c){if((unsigned)x<GFX_W&&(unsigned)y<GFX_H)gfx_frame[y*GFX_W+x]=c;}
static void gfx_rect(int x,int y,int w,int h,uint8_t c){
    if(w<=0||h<=0)return; /* all callers use small, bounded coordinates */
    int x1=x+w,y1=y+h;if(x<0)x=0;if(y<0)y=0;if(x1>GFX_W)x1=GFX_W;if(y1>GFX_H)y1=GFX_H;
    for(int j=y;j<y1;j++)for(int i=x;i<x1;i++)gfx_frame[j*GFX_W+i]=c;
}
static void gfx_char(int x,int y,unsigned char ch,uint8_t c){
    const uint8_t *glyph=gfx_plane[2]+gfx_fontbase+(unsigned)ch*32;
    unsigned height=(gfx_old.crt[9]&31)+1;if(height>32)height=32;
    /* Scale the original hardware font to 8 rows, keeping strokes. */
    for(unsigned row=0;row<8;row++){unsigned a=row*height/8,b=(row+1)*height/8;uint8_t bits=0;if(b==a)b=a+1;if(b>height)b=height;for(unsigned j=a;j<b;j++)bits|=glyph[j];for(int i=0;i<8;i++)if(bits&(0x80>>i))gfx_pixel(x+i,y+(int)row,c);}
}
static void gfx_text(int x,int y,const char *s,uint8_t c){while(*s&&x<GFX_W){gfx_char(x,y,(unsigned char)*s++,c);x+=8;}}
static void gfx_present(void){for(unsigned i=0;i<sizeof gfx_frame;i++)GFX_FB[i]=gfx_frame[i];}
static void gfx_demo_draw(int x,int y,unsigned color){
    gfx_rect(0,0,320,200,8);gfx_rect(0,0,320,20,1);gfx_text(8,6,"MiOS | ARGOS GRAFICOS",15);
    gfx_rect(9,27,302,145,7);gfx_rect(12,30,296,140,0);
    gfx_text(20,36,"320 x 200 - VGA 13h",15);
    for(unsigned i=0;i<16;i++)gfx_rect(20+(int)i*17,53,16,12,i);
    gfx_rect(20,73,116,88,15);gfx_rect(23,76,110,82,7);gfx_text(30,85,"PAGINA",0);gfx_text(30,100,"DE PRUEBA",0);for(int i=0;i<4;i++)gfx_rect(30,119+i*7,90-i*7,2,8);
    gfx_rect(147,73,151,88,1);gfx_text(153,79,"Mover figura",15);
    gfx_rect(x,y,16,12,color);gfx_rect(x+5,y+4,6,4,15);
    gfx_rect(0,178,320,22,1);gfx_text(8,180,"Flechas: mover | C: color",15);gfx_text(8,190,"Esc/F10: volver a consola",15);
}
static int gfx_command(const char *line){
    if(str_eq_k(line,"help gfx")){vga_print("gfx: prueba VGA 320x200. Flechas: mover, C: color, Esc/F10: volver.\n");return 1;}
    if(!str_eq_k(line,"gfx"))return 0;
    if(!gfx_enter()){vga_print("[ERROR] VGA de texto compatible no detectada.\n");return 1;}
    int x=198,y=115;unsigned color=10;gfx_demo_draw(x,y,color);gfx_present();gfx_unblank(1);
    for(;;){int k=ex_key();if(k==27||k==309)break;if(k==258&&x>151)x-=2;else if(k==259&&x<281)x+=2;else if(k==256&&y>90)y-=2;else if(k==257&&y<145)y+=2;else if(k=='c'||k=='C')color=9+(color-8)%7;else continue;gfx_demo_draw(x,y,color);gfx_present();}
    gfx_leave();vga_print("[OK] Consola restaurada.\n");return 1;
}
