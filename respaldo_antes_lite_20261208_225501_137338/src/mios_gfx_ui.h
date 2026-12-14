/* Phase 12.2.2: keyboard-only graphical windows and PDF text preview. */
typedef struct {int x,y,w,h;const char *title;} gfx_window_t;
static void gu_text(int x,int y,const char *s,unsigned max,uint8_t c){
    for(unsigned i=0;i<max&&s[i];i++)gfx_char(x+(int)i*8,y,(unsigned char)s[i],c);
}
static void gu_window(const gfx_window_t *w,int active){
    gfx_rect(w->x+3,w->y+3,w->w,w->h,0);
    gfx_rect(w->x,w->y,w->w,w->h,7);
    gfx_rect(w->x+2,w->y+2,w->w-4,w->h-4,15);
    gfx_rect(w->x+2,w->y+2,w->w-4,12,active?1:8);
    gu_text(w->x+5,w->y+4,w->title,(unsigned)(w->w-12)/8,15);
}
static void gu_move(gfx_window_t *w,int k){
    if(k==258)w->x-=4;if(k==259)w->x+=4;if(k==256)w->y-=4;if(k==257)w->y+=4;
    if(w->x<2)w->x=2;if(w->y<23)w->y=23;
    if(w->x+w->w>316)w->x=316-w->w;
    if(w->y+w->h>174)w->y=174-w->h;
}
static void gu_demo_window(const gfx_window_t *w,int id,int active){
    gu_window(w,active);
    if(id==0){gu_text(w->x+6,w->y+22,"Ventana 1",(w->w-12)/8,0);gu_text(w->x+6,w->y+37,"Tab: foco",(w->w-12)/8,0);gfx_rect(w->x+7,w->y+53,w->w-14,10,10);}
    else {gu_text(w->x+6,w->y+22,"Ventana 2",(w->w-12)/8,0);gu_text(w->x+6,w->y+37,"Flechas",(w->w-12)/8,0);gfx_rect(w->x+7,w->y+53,w->w-14,10,11);}
}
static void gu_demo_draw(const gfx_window_t *w,int selected){
    gfx_rect(0,0,320,200,8);gfx_rect(0,0,320,20,1);gfx_text(8,6,"MiOS | ARGOS VENTANAS",15);
    gu_demo_window(&w[1-selected],1-selected,0);gu_demo_window(&w[selected],selected,1);
    gfx_rect(0,178,320,22,1);gfx_text(4,180,"Tab: elegir | Flechas: mover",15);gfx_text(4,190,"R: reiniciar | Esc/F10: volver",15);
}
static void gu_demo(void){
    if(!gfx_enter()){vga_print("[ERROR] VGA compatible no detectada.\n");return;}
    const gfx_window_t initial[2]={{12,30,154,82,"Documento"},{142,78,154,82,"Herramientas"}};
    gfx_window_t w[2]={initial[0],initial[1]};int selected=0;
    gu_demo_draw(w,selected);gfx_present();gfx_unblank(1);
    for(;;){int k=ex_key();if(k==27||k==309)break;if(k==9)selected=1-selected;else if(k=='r'||k=='R'){w[0]=initial[0];w[1]=initial[1];selected=0;}else if(k>=256&&k<=259)gu_move(&w[selected],k);else continue;gu_demo_draw(w,selected);gfx_present();}
    gfx_leave();vga_print("[OK] Consola restaurada.\n");
}
#define GU_PDF_COLS 34u
#define GU_PDF_ROWS 12u
static uint16_t gu_pdf_start[PDF_TEXT],gu_pdf_end[PDF_TEXT];
static unsigned gu_pdf_wrap(const char *s,unsigned n){
    unsigned i=0,r=0;if(n>=PDF_TEXT)n=PDF_TEXT-1;
    while(i<n){unsigned start=i,end=i,last_space=start;
        while(end<n&&s[end]!='\n'&&end-start<GU_PDF_COLS){if(s[end]==' ')last_space=end;end++;}
        if(end<n&&s[end]!='\n'&&s[end]!=' '&&end-start==GU_PDF_COLS&&last_space>start)end=last_space;
        gu_pdf_start[r]=(uint16_t)start;gu_pdf_end[r++]=(uint16_t)end;
        i=end;if(i<n&&s[i]=='\n')i++;else {while(i<n&&s[i]==' ')i++;if(i==start)i++;}
    }
    return r;
}
static void gu_pdf_draw(const char *path,unsigned pg,unsigned count,unsigned top,unsigned rows){
    gfx_rect(0,0,320,200,8);gfx_rect(0,0,320,20,1);gfx_text(8,6,"MiOS | ARGOS PDF",15);
    gfx_window_t w={8,23,301,151,"Vista previa de texto"};gu_window(&w,1);
    char a[12],b[12];pdf_ui_num(a,pg+1);pdf_ui_num(b,count);
    gu_text(14,42,"Pag.",4,0);gu_text(54,42,a,4,0);gu_text(88,42,"/",1,0);gu_text(100,42,b,4,0);
    gu_text(14,53,path,35,0);
    gfx_rect(14,63,287,1,7);
    if(!rows)gu_text(14,69,"No hay texto extraible.",34,0);
    for(unsigned y=0;y<GU_PDF_ROWS&&top+y<rows;y++){unsigned i=gu_pdf_start[top+y],e=gu_pdf_end[top+y];for(unsigned x=0;i<e;i++,x++){unsigned char ch=(unsigned char)pdf_text[i];if(ch<32||ch==127)ch=' ';gfx_char(14+(int)x*8,68+(int)y*8,ch,0);}}
    if(rows>GU_PDF_ROWS){gfx_rect(292,68,4,96,7);unsigned h=96*GU_PDF_ROWS/rows;if(h<4)h=4;unsigned pos=(96-h)*top/(rows-GU_PDF_ROWS);gfx_rect(292,68+(int)pos,4,(int)h,1);}
    gfx_rect(0,178,320,22,1);gfx_text(4,180,"Arr/ab/PgUp/PgDn: desplazar",15);gfx_text(4,190,"Esc/F2/F10: volver al texto",15);
}
static int gfx_pdf_preview(const char *path,unsigned pg,unsigned count){
    if(!gfx_enter())return 0;
    unsigned rows=gu_pdf_wrap(pdf_text,pdf_len),top=0,max=rows>GU_PDF_ROWS?rows-GU_PDF_ROWS:0;
    gu_pdf_draw(path,pg,count,top,rows);gfx_present();gfx_unblank(1);
    for(;;){int k=ex_key();if(k==27||k==301||k==309)break;if(k==256&&top)top--;else if(k==257&&top<max)top++;else if(k==310)top=top>GU_PDF_ROWS?top-GU_PDF_ROWS:0;else if(k==311)top=top+GU_PDF_ROWS>max?max:top+GU_PDF_ROWS;else if(k==260)top=0;else if(k==261)top=max;else continue;gu_pdf_draw(path,pg,count,top,rows);gfx_present();}
    gfx_leave();return 1;
}
static int gfx_ui_command(const char *line){
    if(str_eq_k(line,"help gfxui")){vga_print("gfxui: ventanas VGA. Tab: elegir, flechas: mover, R: reiniciar, Esc: volver.\nPDF: F2 abre vista previa grafica del texto.\n");return 1;}
    if(!str_eq_k(line,"gfxui"))return 0;gu_demo();return 1;
}
