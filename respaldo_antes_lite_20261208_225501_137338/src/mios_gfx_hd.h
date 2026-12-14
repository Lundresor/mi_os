/* Phase 12.2.3: VGA mode 12h, 640x480, four planar bits per pixel.
 * The original mode 13h driver owns the saved registers, font and VRAM.
 * No changes to disk, boot or the original low-resolution view. */
#define HD_W 640
#define HD_H 480
#define HD_STRIDE 80
#define HD_BYTES (HD_STRIDE*HD_H)
static uint8_t hd_planes[4][HD_BYTES];
static void hd_pixel(int x,int y,unsigned c){
    if((unsigned)x>=HD_W||(unsigned)y>=HD_H)return;
    unsigned p=(unsigned)y*HD_STRIDE+(unsigned)x/8;
    uint8_t m=(uint8_t)(0x80u>>(x&7));
    for(unsigned b=0;b<4;b++)if(c&(1u<<b))hd_planes[b][p]|=m;else hd_planes[b][p]&=(uint8_t)~m;
}
static void hd_rect(int x,int y,int w,int h,unsigned c){
    /* All dimensions are internal small integers. Clip before indexing. */
    if(w<=0||h<=0)return;
    int e=x+w,f=y+h;if(x<0)x=0;if(y<0)y=0;if(e>HD_W)e=HD_W;if(f>HD_H)f=HD_H;
    if(x>=e||y>=f)return;
    for(int row=y;row<f;row++)for(int col=x/8;col<=(e-1)/8;col++){
        unsigned m=255; if(col==x/8)m&=255u>>(x&7); if(col==(e-1)/8)m&=255u<<(7-((e-1)&7));
        unsigned pos=(unsigned)row*HD_STRIDE+(unsigned)col;
        for(unsigned b=0;b<4;b++)if(c&(1u<<b))hd_planes[b][pos]|=(uint8_t)m;else hd_planes[b][pos]&=(uint8_t)~m;
    }
}
static void hd_char(int x,int y,unsigned char ch,unsigned c){
    const uint8_t *glyph=gfx_plane[2]+gfx_fontbase+(unsigned)ch*32;
    unsigned height=(gfx_old.crt[9]&31)+1;
    for(unsigned r=0;r<16;r++){
        uint8_t v=glyph[r*height/16];
        for(unsigned i=0;i<8;i++)if(v&(128u>>i))hd_pixel(x+(int)i,y+(int)r,c);
    }
}
static void hd_text(int x,int y,const char *s,unsigned max,unsigned c){
    for(unsigned i=0;i<max&&s[i];i++)hd_char(x+(int)i*8,y,(unsigned char)s[i],c);
}
static int hd_enter(void){
    static const uint8_t seq[]={3,1,15,0,6};
    static const uint8_t crt[]={0x5f,0x4f,0x50,0x82,0x54,0x80,0x0b,0x3e,0,0x40,0,0,0,0,0,0,0xea,0x8c,0xdf,0x28,0,0xe7,0x04,0xe3,0xff};
    static const uint8_t gc[]={0,0,0,0,0,0,5,15,255};
    static const uint8_t ac[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,1,0,15,0,0};
    /* gfx_enter saves the original text state and palette, installs our 16
       colours and leaves output blank. Replace its mode registers while blank. */
    if(!gfx_enter())return 0;
    gfx_load(0xe3,seq,crt,gc,ac);
    gfx_planar();
    return 1;
}
static void hd_present(void){
    for(unsigned b=0;b<4;b++){
        gfx_reg(0x3c4,2,1u<<b);
        for(unsigned i=0;i<HD_BYTES;i++)GFX_FB[i]=hd_planes[b][i];
    }
    gfx_reg(0x3c4,2,15);
}
static void hd_bar(const char *title,const char *footer){
    hd_rect(0,0,HD_W,HD_H,8);hd_rect(0,0,HD_W,32,1);hd_text(16,8,title,76,15);
    hd_rect(0,448,HD_W,32,1);hd_text(16,456,footer,76,15);
}
static void hd_demo_draw(int x,int y,unsigned color){
    hd_bar("MiOS | ARGOS VGA 640 x 480","Flechas: mover | C: color | Esc/F10: volver a consola");
    hd_rect(20,44,600,390,7);hd_rect(24,48,592,382,0);
    hd_text(40,64,"Modo VGA 12h - 640 x 480 - 16 colores",70,15);
    for(unsigned i=0;i<16;i++)hd_rect(40+(int)i*35,90,32,30,i);
    hd_rect(40,140,264,270,15);hd_rect(44,144,256,24,1);hd_text(52,148,"Documento de prueba",30,15);
    hd_text(56,184,"Letras VGA de 8 x 16",28,0);hd_text(56,208,"Mayor area de lectura",28,0);
    for(int i=0;i<7;i++)hd_rect(56,242+i*16,220-i*8,2,8);
    hd_rect(320,140,280,270,1);hd_text(336,152,"Mover figura",30,15);
    hd_rect(x,y,24,24,color);hd_rect(x+8,y+8,8,8,15);
}
static int hd_command(const char *line){
    if(str_eq_k(line,"help gfxhd")){vga_print("gfxhd: VGA 640x480, 16 colores. Flechas, C, Esc. PDF: F4 vista amplia.\n");return 1;}
    if(!str_eq_k(line,"gfxhd"))return 0;
    if(!hd_enter()){vga_print("[ERROR] VGA compatible no detectada.\n");return 1;}
    int x=444,y=250;unsigned color=10;hd_demo_draw(x,y,color);hd_present();gfx_unblank(1);
    for(;;){int k=ex_key();if(k==27||k==309)break;
        if(k==258&&x>328)x-=4;else if(k==259&&x<572)x+=4;else if(k==256&&y>180)y-=4;else if(k==257&&y<380)y+=4;else if(k=='c'||k=='C')color=9+(color-8)%7;else continue;
        hd_demo_draw(x,y,color);hd_present();
    }
    gfx_leave();vga_print("[OK] Consola restaurada.\n");return 1;
}
#define HD_PDF_COLS 70u
#define HD_PDF_ROWS 20u
static uint32_t hd_start[PDF_TEXT],hd_end[PDF_TEXT];
static unsigned hd_wrap(const char *s,unsigned n){
    unsigned i=0,r=0;if(n>=PDF_TEXT)n=PDF_TEXT-1;
    while(i<n){unsigned start=i,end=i,space=i;
        while(end<n&&s[end]!='\n'&&end-start<HD_PDF_COLS){if(s[end]==' ')space=end;end++;}
        if(end<n&&s[end]!='\n'&&s[end]!=' '&&end-start==HD_PDF_COLS&&space>start)end=space;
        hd_start[r]=start;hd_end[r++]=end;
        i=end;if(i<n&&s[i]=='\n')i++;else {while(i<n&&s[i]==' ')i++;if(i==start)i++;}
    }return r;
}
static void hd_pdf_draw(const char *path,unsigned pg,unsigned count,unsigned top,unsigned rows){
    hd_bar("MiOS | ARGOS PDF - vista amplia 640 x 480","Flechas/PgUp/PgDn: desplazar | Esc/F4/F10: volver");
    hd_rect(18,42,608,400,0);hd_rect(14,38,608,400,7);hd_rect(16,40,604,396,15);
    hd_rect(16,40,604,24,1);hd_text(24,44,"Vista previa del texto - no conserva el diseno original",73,15);
    char a[12],b[12];pdf_ui_num(a,pg+1);pdf_ui_num(b,count);
    hd_text(24,72,"Pagina",6,0);hd_text(80,72,a,4,0);hd_text(120,72,"/",1,0);hd_text(136,72,b,4,0);
    hd_text(24,88,path,73,0);hd_rect(24,107,584,1,7);
    if(pdf_warn)hd_text(192,72,"Texto parcial",25,4);
    if(!rows)hd_text(24,112,"No hay texto extraible.",70,0);
    for(unsigned r=0;r<HD_PDF_ROWS&&top+r<rows;r++){
        unsigned i=hd_start[top+r],e=hd_end[top+r];
        for(unsigned x=0;i<e;i++,x++){unsigned char c=(unsigned char)pdf_text[i];if(c<32||c==127)c=' ';hd_char(24+(int)x*8,112+(int)r*16,c,0);}
    }
    if(rows>HD_PDF_ROWS){unsigned h=320*HD_PDF_ROWS/rows;if(h<4)h=4;unsigned pos=(320-h)*top/(rows-HD_PDF_ROWS);hd_rect(596,112,8,320,7);hd_rect(596,112+(int)pos,8,(int)h,1);}
}
static int gfx_pdf_hd(const char *path,unsigned pg,unsigned count){
    if(!hd_enter())return 0;
    unsigned rows=hd_wrap(pdf_text,pdf_len),top=0,max=rows>HD_PDF_ROWS?rows-HD_PDF_ROWS:0;
    hd_pdf_draw(path,pg,count,top,rows);hd_present();gfx_unblank(1);
    for(;;){int k=ex_key();if(k==27||k==303||k==309)break;
        if(k==256&&top)top--;else if(k==257&&top<max)top++;else if(k==310)top=top>HD_PDF_ROWS?top-HD_PDF_ROWS:0;else if(k==311)top=top+HD_PDF_ROWS>max?max:top+HD_PDF_ROWS;else if(k==260)top=0;else if(k==261)top=max;else continue;
        hd_pdf_draw(path,pg,count,top,rows);hd_present();
    }gfx_leave();return 1;
}
