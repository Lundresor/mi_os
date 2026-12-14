/* Interactive explorer, uses existing VFS authorization. */
static void ex_text(int y,int x,int width,const char *s,unsigned a){for(int i=0;i<width;i++){unsigned c=*s?(unsigned char)*s++:' ';VGA_MEM[(y*80+x+i)*2]=c;VGA_MEM[(y*80+x+i)*2+1]=a;}}
static int ex_key(void){int k;do{k=teclado_leer();}while(!k);return k;}
static void ex_screen(const char *title){vga_clear_screen(ui_attr);ui_fixed=0;ex_text(0,0,80,title,0x1f);console_cursor(1999);}
static int ex_input(const char *label,char *s,int cap){int n=0;s[0]=0;for(;;){ex_text(21,0,80,label,0x1f);ex_text(22,0,80,s+(n>75?n-75:0),ui_attr);int k=ex_key();if(k==27)return 0;if(k==10)return n>0;if(k==8&&n)s[--n]=0;else if(k>=32&&k<256&&n<cap-1){s[n++]=k;s[n]=0;}}}
static int ex_join(const char *base,const char *name,char *out){return user_resolve(base,name,out);}
/* File signatures are identification hints, not full format validation. */
static int ex_magic(const uint8_t *b,unsigned n){
    if(n>=5&&b[0]=='%'&&b[1]=='P'&&b[2]=='D'&&b[3]=='F'&&b[4]=='-')return 1;
    if(n>=8&&b[0]==137&&b[1]=='P'&&b[2]=='N'&&b[3]=='G'&&b[4]==13&&b[5]==10&&b[6]==26&&b[7]==10)return 2;
    if(n>=3&&b[0]==255&&b[1]==216&&b[2]==255)return 3;
    if(n>=4&&b[0]=='P'&&b[1]=='K'&&((b[2]==3&&b[3]==4)||(b[2]==5&&b[3]==6)||(b[2]==7&&b[3]==8)))return 4;
    if(n>=6&&b[0]=='G'&&b[1]=='I'&&b[2]=='F'&&b[3]=='8'&&(b[4]=='7'||b[4]=='9')&&b[5]=='a')return 5;
    for(unsigned i=0;i<n;i++)if((b[i]<32&&b[i]!=9&&b[i]!=10&&b[i]!=13)||b[i]==127)return 6;
    return 0;
}
static const char *ex_kind(int k){static const char *names[]={"Texto posible","PDF","PNG","JPEG","ZIP / contenedor","GIF","Binario"};return names[k];}
static void ex_hex_view(const char *p,const uint8_t *data,unsigned n){
    const char *hex="0123456789ABCDEF";unsigned top=0,rows=(n+15)/16;int kind=ex_magic(data,n);
    for(;;){ex_screen(" MiOS | VISOR HEXADECIMAL (solo lectura)");ex_text(1,0,80,p,ui_attr);ex_text(2,0,80,ex_kind(kind),ui_attr);
      for(unsigned y=0;y<19&&top+y<rows;y++){char line[80];unsigned off=(top+y)*16,w=0;
        for(int shift=28;shift>=0;shift-=4)line[w++]=hex[(off>>shift)&15];line[w++]=' ';line[w++]=' ';
        for(unsigned j=0;j<16;j++){if(off+j<n){unsigned b=data[off+j];line[w++]=hex[b>>4];line[w++]=hex[b&15];}else{line[w++]=' ';line[w++]=' ';}line[w++]=' ';}
        line[w++]=' ';for(unsigned j=0;j<16&&off+j<n;j++){unsigned b=data[off+j];line[w++]=b>=32&&b<127?b:'.';}line[w]=0;ex_text(y+4,0,80,line,ui_attr);}
      ex_text(24,0,80," Flechas/PgUp/PgDn: desplazar | Esc/F10: volver",0x1f);int k=ex_key();if(k==27||k==309)break;if(k==256&&top)top--;if(k==257&&top+19<rows)top++;if(k==310)top=top>19?top-19:0;if(k==311&&rows>19){top+=19;if(top>rows-19)top=rows-19;}}
}
static void ex_view(const char *p){const uint8_t *data;uint32_t n=0;if(vfs_read_view(p,&data,&n)){ex_text(21,0,80,"Acceso denegado o archivo protegido. Pulse una tecla.",0x4f);ex_key();return;}if(ex_magic(data,n)){ex_hex_view(p,data,n);return;}unsigned off=0;for(;;){ex_screen(" MiOS | VISOR DE TEXTO");ex_text(1,0,80,p,ui_attr);for(int y=3;y<23;y++){char b[80];int j=0;while(j<79&&off<n){unsigned c=data[off++];if(c==10)break;b[j++]=(c<32||c==127)?' ':c;}b[j]=0;ex_text(y,0,80,b,ui_attr);}ex_text(24,0,80,off<n?" Enter: siguiente pagina | Esc: volver":" Fin del archivo | cualquier tecla: volver",0x1f);int k=ex_key();if(off>=n||k!=10)return;}}
static void ex_open(const char *p){const uint8_t *data;uint32_t n;if(!vfs_read_view(p,&data,&n)&&ex_magic(data,n)==1){ex_screen(" MiOS LITE | DOCUMENTO PDF");ex_text(3,0,80,"PDF conservado. Visualizador retirado de MiOS Lite.",ui_attr);ex_text(5,0,80,"Pulsa una tecla para volver.",ui_attr);ex_key();return;}ex_view(p);}
/* Text editor: edits a private copy and commits through the authorized VFS. */
#define ED_WIDTH 76
#define ED_ROWS 18
static uint8_t ed_data[VFS_TEXT_CAP];
static uint32_t ed_row[VFS_TEXT_CAP+1],ed_col[VFS_TEXT_CAP+1];
static unsigned ed_len,ed_pos,ed_top;
static int ed_utf8,ed_crlf;
static const uint16_t ed_cp437[128]={0xc7,0xfc,0xe9,0xe2,0xe4,0xe0,0xe5,0xe7,0xea,0xeb,0xe8,0xef,0xee,0xec,0xc4,0xc5,0xc9,0xe6,0xc6,0xf4,0xf6,0xf2,0xfb,0xf9,0xff,0xd6,0xdc,0xa2,0xa3,0xa5,0x20a7,0x192,0xe1,0xed,0xf3,0xfa,0xf1,0xd1,0xaa,0xba,0xbf,0x2310,0xac,0xbd,0xbc,0xa1,0xab,0xbb,0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255d,0x255c,0x255b,0x2510,0x2514,0x2534,0x252c,0x251c,0x2500,0x253c,0x255e,0x255f,0x255a,0x2554,0x2569,0x2566,0x2560,0x2550,0x256c,0x2567,0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256b,0x256a,0x2518,0x250c,0x2588,0x2584,0x258c,0x2590,0x2580,0x3b1,0xdf,0x393,0x3c0,0x3a3,0x3c3,0xb5,0x3c4,0x3a6,0x398,0x3a9,0x3b4,0x221e,0x3c6,0x3b5,0x2229,0x2261,0xb1,0x2265,0x2264,0x2320,0x2321,0xf7,0x2248,0xb0,0x2219,0xb7,0x221a,0x207f,0xb2,0x25a0,0xa0};
static unsigned ed_decode(const uint8_t *s,unsigned n,unsigned *cp){
    unsigned c=s[0],v,w,min;if(c<128){*cp=c;return 1;}
    if(c>=0xc2&&c<=0xdf){w=2;v=c&31;min=128;}
    else if(c>=0xe0&&c<=0xef){w=3;v=c&15;min=2048;}
    else if(c>=0xf0&&c<=0xf4){w=4;v=c&7;min=65536;}
    else return 0;
    if(n<w)return 0;for(unsigned i=1;i<w;i++){if((s[i]&0xc0)!=0x80)return 0;v=(v<<6)|(s[i]&63);}
    if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return 0;*cp=v;return w;
}
static int ed_is_utf8(void){int multi=0;for(unsigned i=0;i<ed_len;){unsigned cp,w=ed_decode(ed_data+i,ed_len-i,&cp);if(!w)return 0;if(w>1)multi=1;i+=w;}return multi;}
static unsigned ed_next(unsigned i){if(i>=ed_len)return ed_len;if(ed_data[i]=='\r'&&i+1<ed_len&&ed_data[i+1]=='\n')return i+2;if(ed_utf8){unsigned cp,w=ed_decode(ed_data+i,ed_len-i,&cp);if(w)return i+w;}return i+1;}
static unsigned ed_prev(unsigned i){if(!i)return 0;if(i>=2&&ed_data[i-2]=='\r'&&ed_data[i-1]=='\n')return i-2;--i;if(ed_utf8)while(i&&(ed_data[i]&0xc0)==0x80)i--;return i;}
static unsigned ed_glyph(unsigned i){unsigned c=ed_data[i];if(c=='\t')return ' ';if(!ed_utf8||c<128)return c;unsigned cp;if(!ed_decode(ed_data+i,ed_len-i,&cp))return '?';for(unsigned k=0;k<128;k++)if(ed_cp437[k]==cp)return k+128;return '?';}
static void ed_layout(void){unsigned r=0,c=0;for(unsigned i=0;;){int nl=i<ed_len&&(ed_data[i]=='\n'||ed_data[i]=='\r');if(c==ED_WIDTH&&!nl&&i<ed_len){r++;c=0;}ed_row[i]=r;ed_col[i]=c;if(i==ed_len)break;if(nl){r++;c=0;}else c++;i=ed_next(i);}}
static unsigned ed_at(unsigned row,unsigned col){unsigned best=ed_pos,dist=0xffffffffu;for(unsigned i=0;;){if(ed_row[i]==row){unsigned c=ed_col[i],d=c>col?c-col:col-c;if(d<dist){dist=d;best=i;}}if(i==ed_len||ed_row[i]>row)break;i=ed_next(i);}return best;}
static int ed_insert(const uint8_t *s,unsigned n){if(n>VFS_TEXT_CAP-ed_len)return 0;for(unsigned i=ed_len;i>ed_pos;i--)ed_data[i+n-1]=ed_data[i-1];for(unsigned i=0;i<n;i++)ed_data[ed_pos+i]=s[i];ed_pos+=n;ed_len+=n;return 1;}
static void ed_delete(unsigned a,unsigned b){for(unsigned i=b;i<ed_len;i++)ed_data[a+i-b]=ed_data[i];ed_len-=b-a;ed_pos=a;}
static unsigned ed_encode(int key,uint8_t b[4]){if(!ed_utf8||key<128){b[0]=key;return 1;}unsigned cp=ed_cp437[key-128];if(cp<2048){b[0]=0xc0|(cp>>6);b[1]=0x80|(cp&63);return 2;}b[0]=0xe0|(cp>>12);b[1]=0x80|((cp>>6)&63);b[2]=0x80|(cp&63);return 3;}
static void ed_num(char *b,unsigned n){char rev[12];unsigned i=0,j=0;do{rev[i++]='0'+n%10;n/=10;}while(n);while(i)b[j++]=rev[--i];b[j]=0;}
static void ed_render(const char *p,const char *status,int dirty,int pending,unsigned anchor){
    ed_layout();unsigned r=ed_row[ed_pos],c=ed_col[ed_pos];if(r<ed_top)ed_top=r;if(r>=ed_top+ED_ROWS)ed_top=r-ED_ROWS+1;
    ex_screen(" MiOS LITE | EDITOR DE TEXTO");ex_text(1,0,80,p,ui_attr);
    ex_text(2,0,80,dirty?" MODIFICADO (sin guardar)":pending?" Guardado en RAM; pendiente de disco": " Sin cambios pendientes en editor",0x1f);
    for(unsigned i=0;i<ed_len;i=ed_next(i)){unsigned y=ed_row[i];if(y<ed_top)continue;if(y>=ed_top+ED_ROWS)break;if(ed_data[i]=='\n'||ed_data[i]=='\r')continue;unsigned cell=(3+y-ed_top)*80+1+ed_col[i];VGA_MEM[cell*2]=ed_glyph(i);VGA_MEM[cell*2+1]=(i>=(anchor<ed_pos?anchor:ed_pos)&&i<(anchor>ed_pos?anchor:ed_pos))?0x1e:ui_attr;}
    ex_text(21,0,80,status,ui_attr);char b[12];ex_text(22,0,80," Bytes:       /65536 | Fila visual:       | Codificacion:",ui_attr);ed_num(b,ed_len);ex_text(22,8,5,b,ui_attr);ed_num(b,r+1);ex_text(22,35,5,b,ui_attr);ex_text(22,57,23,ed_utf8?"UTF-8":"ASCII/CP437",ui_attr);
    ex_text(23,0,80," F5 Buscar F6 Reemplazar F7 Siguiente F9 Guardar F10/Esc Salir",0x1f);
    ex_text(24,0,80," Shift+flechas: seleccionar | Ctrl+C/X/V | Inicio/Fin | Supr/Borrar",0x1f);
    console_cursor((3+r-ed_top)*80+1+c);
}
static int ed_save(const char *p,int *dirty,int *pending,char *status){
    if(*dirty){if(vfs_write_file(p,ed_data,ed_len,0)){cpy_k(status,"No se pudo escribir: permisos o archivo protegido.",80);return 0;}*dirty=0;*pending=1;}
    uint32_t g=store_gen;store_save();if(store_gen==g){cpy_k(status,"No se confirmo el disco. F9 reintenta; no apagues.",80);*pending=1;return 0;}
    *pending=0;cpy_k(status,"[OK] Archivo y cambios VFS guardados en disco.",80);return 1;
}
/* Exact ASCII search respects UTF-8 boundaries via ed_next. */
static int ed_ascii(const char *s){for(;*s;s++)if((unsigned char)*s<32||(unsigned char)*s>126)return 0;return 1;}
static int ed_find(const char *needle,unsigned start,unsigned *hit){unsigned n=k_strlen(needle);if(!n||n>ed_len)return 0;for(unsigned i=start;i+n<=ed_len&&i<ed_len;i=ed_next(i)){unsigned j=0;while(j<n&&ed_data[i+j]==(uint8_t)needle[j])j++;if(j==n){*hit=i;return 1;}}return 0;}
static void ed_range(unsigned anchor,unsigned *a,unsigned *b){*a=anchor<ed_pos?anchor:ed_pos;*b=anchor>ed_pos?anchor:ed_pos;}
static int ed_replace_range(unsigned a,unsigned b,const uint8_t *data,unsigned n){if(n>VFS_TEXT_CAP-ed_len+(b-a))return 0;ed_delete(a,b);return ed_insert(data,n);}
/* Separate prompt permits an empty replacement, ESC cancels. */
static int ed_prompt(const char *label,char *s,unsigned cap){unsigned n=0;s[0]=0;for(;;){ex_text(21,0,80,label,0x1f);ex_text(22,0,80,s,ui_attr);console_cursor(22*80+n);int k=ex_key();if(k==27)return 0;if(k==10)return 1;if(k==8&&n)s[--n]=0;else if(k>=32&&k<=126&&n+1<cap){s[n++]=k;s[n]=0;}}}
static void ex_edit(const char *p,char *result){
    uint32_t size=0;char status[80]="Escribe o pega texto. F9 guarda; F10/Esc sale.";int dirty=0,pending=0;unsigned anchor=0;char query[64]="",repl[64];
    if(!vfs_can_edit(p)||vfs_read_file(p,ed_data,sizeof ed_data,&size)){cpy_k(result,"Edicion rechazada: permisos, protegido o supera 64 KiB.",80);return;}
    if(ex_magic(ed_data,size)){cpy_k(result,"Archivo binario: use F3 para ver bytes, no editar.",80);return;}
    ed_len=size;ed_pos=ed_top=0;ed_crlf=0;
    for(unsigned i=0;i<ed_len;i++){unsigned c=ed_data[i];if(c=='\r'&&i+1<ed_len&&ed_data[i+1]=='\n'){ed_crlf=1;continue;}if((c<32&&c!='\n'&&c!='\t')||c==127){cpy_k(result,"Archivo no compatible con editor de texto (datos de control).",80);return;}}
    ed_utf8=ed_is_utf8();
    for(;;){ed_render(p,status,dirty,pending,anchor);int k=ex_key();unsigned a,b;ed_range(anchor,&a,&b);extern int teclado_shift(void);int shift=teclado_shift();
        if(k==309||k==27){if(dirty||pending){ex_text(21,0,80,pending&&!dirty?"Disco pendiente: S reintentar | N salir (RAM pendiente) | Esc continuar":"S guardar y salir | N descartar edicion | Esc continuar",0x4f);int a=ex_key();if(a=='s'||a=='S'){if(!ed_save(p,&dirty,&pending,status))continue;cpy_k(result,"Archivo guardado.",80);break;}if(a!='n'&&a!='N')continue;cpy_k(result,pending?"Salida: cambios previos en RAM. F9 reintenta el disco.":"Edicion descartada; archivo sin modificar.",80);break;}cpy_k(result,"Editor cerrado.",80);break;}
        if(k==308){ed_save(p,&dirty,&pending,status);continue;}
        if(k==258){ed_pos=ed_prev(ed_pos);if(!shift)anchor=ed_pos;continue;}if(k==259){ed_pos=ed_next(ed_pos);if(!shift)anchor=ed_pos;continue;}
        if(k==260||k==261){ed_pos=ed_at(ed_row[ed_pos],k==260?0:ED_WIDTH);if(!shift)anchor=ed_pos;continue;}
        if(k==256||k==257||k==310||k==311){unsigned r=ed_row[ed_pos],c=ed_col[ed_pos],step=(k==310||k==311)?ED_ROWS:1;if(k==256||k==310)r=r>step?r-step:0;else{r+=step;if(r>ed_row[ed_len])r=ed_row[ed_len];}ed_pos=ed_at(r,c);if(!shift)anchor=ed_pos;continue;}
        if(k==304||k==305||k==306){if(k!=306){char tmp[64];if(!ed_prompt("Buscar texto ASCII (Esc cancela):",tmp,sizeof tmp)||!*tmp)continue;cpy_k(query,tmp,sizeof query);}if(!*query){cpy_k(status,"F5: escribe primero el texto a buscar.",80);continue;}unsigned hit;if(!ed_find(query,k==306?ed_pos:a,&hit)&&!ed_find(query,0,&hit)){cpy_k(status,"Texto no encontrado.",80);continue;}anchor=hit;ed_pos=hit+k_strlen(query);if(k==305){if(!ed_prompt("Reemplazar por (vacio elimina; Esc cancela):",repl,sizeof repl))continue;if(ed_replace_range(anchor,ed_pos,(uint8_t*)repl,k_strlen(repl))){dirty=1;anchor=ed_pos;cpy_k(status,"Una coincidencia reemplazada. F9 guarda.",80);}else cpy_k(status,"No cabe el reemplazo.",80);}else cpy_k(status,"Coincidencia seleccionada. F7 siguiente.",80);continue;}
        if((k==8||k==262)&&a<b){ed_delete(a,b);anchor=ed_pos;dirty=1;continue;}
        if(k==8&&ed_pos){ed_delete(ed_prev(ed_pos),ed_pos);anchor=ed_pos;dirty=1;continue;}if(k==262&&ed_pos<ed_len){ed_delete(ed_pos,ed_next(ed_pos));anchor=ed_pos;dirty=1;continue;}
        if(k==3||k==24){if(a==b){a=b=ed_pos;while(a&&ed_data[a-1]!='\n')a--;while(b<ed_len&&ed_data[b]!='\n'&&ed_data[b]!='\r')b++;}if(b-a>=sizeof con_clip){cpy_k(status,"Seleccion supera 127 bytes.",80);continue;}if(ed_utf8){int ok=1;for(unsigned i=a;i<b;i++)if(ed_data[i]>=128)ok=0;if(!ok){cpy_k(status,"Portapapeles UTF-8: solo ASCII.",80);continue;}}for(unsigned i=a;i<b;i++)con_clip[i-a]=ed_data[i];con_clip[b-a]=0;if(k==24&&a<b){ed_delete(a,b);anchor=ed_pos;dirty=1;}cpy_k(status,k==24?"Texto cortado.":"Texto copiado internamente.",80);continue;}
        if(k==22||k==313){char paste[128];cpy_k(paste,con_clip,sizeof paste);int n=k_strlen(paste);if(!n){cpy_k(status,"Portapapeles vacio.",80);continue;}if(ed_utf8&&!ed_ascii(paste)){int ok=1;for(int i=0;i<n;i++)if((unsigned char)paste[i]>=128)ok=0;if(!ok){cpy_k(status,"Pegado UTF-8: solo ASCII.",80);continue;}}if(ed_replace_range(a,b,(const uint8_t*)paste,n)){anchor=ed_pos;dirty=1;cpy_k(status,"Texto pegado. F9 guarda.",80);}else cpy_k(status,"No cabe el texto; limite 65536 bytes.",80);continue;}
        uint8_t bytes[4];unsigned n=0;if(k==10){if(ed_crlf){bytes[0]='\r';bytes[1]='\n';n=2;}else{bytes[0]='\n';n=1;}}else if(k==9){bytes[0]='\t';n=1;}else if(k>=32&&k<256&&k!=127)n=ed_encode(k,bytes);
        if(n){if(ed_replace_range(a,b,bytes,n)){anchor=ed_pos;dirty=1;}else cpy_k(status,"Archivo lleno: limite de 65536 bytes.",80);}
    }
    for(unsigned i=0;i<sizeof ed_data;i++)ed_data[i]=0;
}

static void ex_back(char *path,char *q,int *sel,int *top,char *status){
 if(str_eq_k(path,"/")){cpy_k(status,"Ya estas en la raiz (/).",80);return;}
 if(!ex_join(path,"..",q)&&!str_eq_k(path,q)&&vfs_access_dir(q)){
  cpy_k(path,q,256);*sel=*top=0;cpy_k(status,"Directorio anterior.",80);
 }else cpy_k(status,"Limite de tu carpeta o acceso denegado.",80);
}
/* Sort directory first, then name. No additional static list. */
static int ex_cmp(const char *a,const char *b){while(*a&&*b){unsigned x=(unsigned char)*a++,y=(unsigned char)*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return x<y?-1:1;}return (unsigned char)*a-(unsigned char)*b;}
static void ex_sort(vfs_entry_t *list,int n,int reverse){for(int i=1;i<n;i++){vfs_entry_t e=list[i];int j=i;while(j>0){vfs_entry_t *p=&list[j-1];int c=p->dir!=e.dir?(p->dir?-1:1):ex_cmp(p->name,e.name)*(reverse?-1:1);if(c<=0)break;list[j]=*p;j--;}list[j]=e;}}
static void ex_icon(int y,int x,int dir,unsigned a){/* CP437 solid cells, no graphics */
    unsigned cell=(y*80+x)*2;
    /* Glyphs with vertical whitespace: no continuous bars between rows. */
    VGA_MEM[cell]=dir?254:91;VGA_MEM[cell+1]=a;
    VGA_MEM[cell+2]=dir?220:45;VGA_MEM[cell+3]=a;
    VGA_MEM[cell+4]=dir?220:93;VGA_MEM[cell+5]=a;
}
static int ex_choose_dir(const char *start,char *out,vfs_entry_t *list){char path[256],q[256];int sel=0,top=0;cpy_k(path,start,256);for(;;){int n=vfs_entries(path,list);if(n<0)return 0;int count=0;for(int i=0;i<n;i++)if(list[i].dir&&!ex_join(path,list[i].name,q)&&vfs_access_dir(q))list[count++]=list[i];ex_sort(list,count,0);n=count+1;if(sel<0)sel=0;if(sel>=n)sel=n-1;if(sel<top)top=sel;if(sel>=top+16)top=sel-15;ex_screen(" MiOS LITE | ELEGIR CARPETA DE DESTINO");ex_text(1,0,80,path,ui_attr);ex_text(3,0,80," CARPETAS DISPONIBLES",0x1f);for(int i=0;i<16&&i+top<n;i++){int j=i+top;unsigned a=j==sel?0x1e:ui_attr;ex_text(4+i,0,80,j?list[j-1].name:"[..] Directorio superior",a);}ex_text(21,0,80," F9: usar carpeta actual (conserva el nombre original)",0x1f);ex_text(23,0,80," Flechas: elegir | Enter/Derecha: entrar | Izquierda: subir",0x1f);ex_text(24,0,80," F9: confirmar | Esc/F10: cancelar",0x1f);int k=ex_key();if(k==27||k==309)return 0;if(k==308){cpy_k(out,path,256);return 1;}if(k==256)sel--;else if(k==257)sel++;else if(k==260)sel=0;else if(k==261)sel=n-1;else if(k==310)sel-=16;else if(k==311)sel+=16;else if(k==258||k==10||k==259){const char *name=k==258||!sel?"..":list[sel-1].name;if(!ex_join(path,name,q)&&vfs_access_dir(q)&&!str_eq_k(path,q)){cpy_k(path,q,256);sel=top=0;}}}}
static int ex_transfer(const char *src,const char *folder,int move){char q[256];const char *name=src;for(const char *s=src;*s;s++)if(*s=='/')name=s+1;if(!*name||ex_join(folder,name,q)||vfs_exists(q)||!vfs_access_dir(folder))return -1;return vfs_is_dir(src)?(move?-1:vfs_copy_tree(src,q,active_uid)):(move?vfs_move(src,q,active_uid):vfs_copy(src,q,active_uid));}
static void explorer(void){
 char path[256],p[256],q[256],input[256],clip[256]="",status[80]="F1: ayuda";int sel=0,top=0,cut=0,reverse=0;
 static vfs_entry_t list[VFS_MAX_NODES+1];cpy_k(path,cwd,256);
 for(;;){int n=vfs_entries(path,list);if(n<0){ui_home();vga_print("Explorador: acceso denegado.\n");return;}ex_sort(list,n,reverse);for(int i=n;i>0;i--)list[i]=list[i-1];n++;
 if(sel>=n)sel=n-1;if(sel<0)sel=0;if(sel<top)top=sel;if(sel>=top+15)top=sel-14;
 ex_screen(" MiOS LITE | EXPLORADOR DE ARCHIVOS");ex_text(1,0,80,path,ui_attr);ex_text(2,0,80,*clip?(cut?" Portapapeles: CORTAR":" Portapapeles: COPIAR"):" Portapapeles vacio",0x0b);if(*clip)ex_text(2,25,55,clip,ui_attr);
 ex_text(3,0,47,reverse?" NOMBRE / TIPO  Z-A":" NOMBRE / TIPO  A-Z",0x1b);ex_text(3,49,31," INFORMACION",0x1b);
 for(int i=0;i<15&&i+top<n;i++){int j=i+top;unsigned a=j==sel?0x1e:ui_attr;ex_text(4+i,0,47,j?"":(str_eq_k(path,"/")?"[..] Raiz del sistema":"[..] Volver atras"),a);if(j){ex_icon(4+i,1,list[j].dir,(a&0xf0)|(list[j].dir?0x0e:0x0b));ex_text(4+i,5,42,list[j].name,a);}}
 if(sel==0){int root=str_eq_k(path,"/");ex_text(5,49,31,root?"Raiz del sistema":"Directorio superior",ui_attr);ex_text(7,49,31,root?"No hay directorio superior.":"Enter: regresar",ui_attr);}else{vfs_entry_t *e=&list[sel];ex_text(5,49,31,e->name,ui_attr);ex_text(7,49,31,e->dir?"Directorio":"Archivo",ui_attr);ex_text(9,49,31,"Propietario:",ui_attr);ex_text(10,49,31,account_name(e->uid),ui_attr);char m[]="Permisos: 000";m[10]='0'+((e->mode>>6)&7);m[11]='0'+((e->mode>>3)&7);m[12]='0'+(e->mode&7);ex_text(12,49,31,m,ui_attr);if(!e->dir)ex_text(14,49,31,"F11 / E: editar texto",ui_attr);}
 ex_text(20,0,80,status,ui_attr);ex_text(21,0,80," Ctrl+C/X/V: copiar/cortar/pegar | O: ordenar | H: home",ui_attr);ex_text(22,0,80," F1 Ayuda F2 Renombrar F3 Ver F4 Archivo F5 Copiar F6 Mover",0x1f);ex_text(23,0,80," F7 Carpeta F8 Borrar F9 Guardar F10 Salir F11 Editar",0x1f);ex_text(24,0,80," Flechas: elegir/entrar/subir | Enter: abrir | Esc: subir",0x1f);
 int k=ex_key();if(k==309)break;if(k==27||k==258||k==8){ex_back(path,q,&sel,&top,status);continue;}if(k==256){sel--;continue;}if(k==257){sel++;continue;}if(k==260){sel=0;continue;}if(k==261){sel=n-1;continue;}if(k==310){sel-=15;continue;}if(k==311){sel+=15;continue;}if(k=='o'||k=='O'){reverse=!reverse;sel=top=0;continue;}
 if(k=='h'||k=='H'){home_path(account_name(active_uid),q);if(!ex_join(path,q,p)&&vfs_access_dir(p)){cpy_k(path,p,256);sel=top=0;}else cpy_k(status,"Home no disponible.",80);continue;}
 if(k==300){ex_screen(" Ayuda del explorador");ex_text(3,0,80,"F5/F6: elegir carpeta destino; F9 confirma dentro del selector.",ui_attr);ex_text(5,0,80,"Ctrl+C copia archivos/carpetas; Ctrl+X corta solo archivos; Ctrl+V pega.",ui_attr);ex_text(7,0,80,"No sobrescribe. F8 elimina con confirmacion. F9 guarda en disco.",ui_attr);ex_text(9,0,80,"O ordena A-Z/Z-A. H abre home. F11/E edita. F3 ve texto/bytes.",ui_attr);ex_text(11,0,80,"F10 sale; Esc/izquierda sube. Portapapeles solo en esta sesion.",ui_attr);ex_key();continue;}
 if(k==308){unsigned g=store_gen;store_save();cpy_k(status,g!=store_gen?"Cambios guardados.":"No se pudo guardar.",80);continue;}
 if(k==22){if(!*clip){cpy_k(status,"Portapapeles de archivos vacio.",80);continue;}int r=ex_transfer(clip,path,cut);if(!r&&cut)clip[0]=0;cpy_k(status,r?"Pegado rechazado: permisos, destino existente o espacio.":"Pegado realizado. F9 guarda.",80);continue;}
 if(k==303||k==306){if(ex_input(k==303?"Nombre del archivo (Esc cancela):":"Nombre de carpeta (Esc cancela):",input,64)){int r=ex_join(path,input,q)||vfs_exists(q)||(k==303?vfs_create_file(q,active_uid,0):vfs_mkdir(q,active_uid,0));cpy_k(status,r?"No se pudo crear.":"Creado. F9 para guardar.",80);}continue;}
 if(sel==0){if(k==10||k==259)ex_back(path,q,&sel,&top,status);continue;}if(ex_join(path,list[sel].name,p))continue;int dir=list[sel].dir;
 if(k==3||k==24){if(k==24&&dir){cpy_k(status,"Cortar carpetas no disponible; usa copiar.",80);continue;}cpy_k(clip,p,256);cut=k==24;cpy_k(status,cut?"Archivo preparado para mover.":"Elemento copiado al portapapeles.",80);continue;}
 if(k==314||k=='e'||k=='E'){if(dir)cpy_k(status,"Selecciona un archivo de texto, no una carpeta.",80);else ex_edit(p,status);continue;}
 if(k==10||k==259||k==302){if(dir){if((k==10||k==259)&&vfs_access_dir(p)){cpy_k(path,p,256);sel=top=0;}else cpy_k(status,"Acceso denegado o use Enter para entrar.",80);}else if(k==302)ex_view(p);else ex_open(p);continue;}
 int r=-1;if(k==307){ex_text(21,0,80,"Eliminar elemento? S confirma; cualquier otra tecla cancela.",0x4f);int c=ex_key();if(c!='s'&&c!='S')continue;r=dir?vfs_remove_dir(p,cwd,0,0,active_uid):vfs_remove_file(p,active_uid);if(!r)clip[0]=0;}
 else if(k==301){if(dir){cpy_k(status,"Renombrar carpetas no disponible.",80);continue;}if(!ex_input("Nuevo nombre (Esc cancela):",input,64))continue;int valid=1;for(char *s=input;*s;s++)if(*s=='/')valid=0;if(!valid||ex_join(path,input,q))continue;r=vfs_move(p,q,active_uid);if(!r)clip[0]=0;}
 else if(k==304||k==305){if(k==305&&dir){cpy_k(status,"Mover carpetas no disponible; usa copiar.",80);continue;}if(!ex_choose_dir(path,q,list))continue;r=ex_transfer(p,q,k==305);if(!r&&k==305)clip[0]=0;}
 else continue;cpy_k(status,r?"Operacion rechazada (permisos, destino, tipo o espacio).":"Operacion realizada. F9 para guardar.",80);
 }ui_home();vga_print("Explorador cerrado. Usa sync para guardar cambios pendientes.\n");
}
