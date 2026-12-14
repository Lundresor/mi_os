/* 14.3: keyboard-operated RGB file manager and editor; existing VFS permissions. */
static void gui_frame(const char *title,const char *path,const char *status){
 vbe_rect(0,0,VBE_W,VBE_H,0x14283d);vbe_rect(0,0,VBE_W,48,0x101d30);
 desk_label(24,16,title,120,0xffffff);vbe_rect(24,60,976,40,0x203950);
 desk_label(36,72,path,119,0xe5eef9);vbe_rect(24,648,976,100,0x101d30);
 desk_label(36,659,status,119,0xffffff);
}
static void gui_present(void){vbe_present();gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);}
static int gui_input(const char *title,char *s,unsigned cap){
 unsigned n=0;s[0]=0;for(;;){vbe_rect(98,288,828,174,0x79b8f1);vbe_rect(100,290,824,170,0x203950);
 desk_label(120,310,title,96,0xffffff);vbe_rect(120,350,784,42,0x101d30);
 desk_label(132,362,s+(n>94?n-94:0),94,0xffffff);vbe_text(120,414,"Enter: aceptar | Esc: cancelar | Retroceso: borrar",0xc3d6e9);gui_present();
 int k=ex_key();if(k==27)return 0;if(k==10)return n!=0;if(k==8&&n)s[--n]=0;else if(k>=32&&k<256&&k!=127&&n+1<cap){s[n++]=(char)k;s[n]=0;}}
}
static int gui_confirm(const char *title){
 vbe_rect(160,306,704,128,0x79b8f1);vbe_rect(162,308,700,124,0x203950);desk_label(180,330,title,80,0xffffff);
 vbe_text(180,380,"S: confirmar | cualquier otra tecla: cancelar",0xf3c878);gui_present();int k=ex_key();return k=='s'||k=='S';
}
static void gui_ed_render(const char *p,const char *status,int dirty,int pending){
 ed_layout();unsigned r=ed_row[ed_pos],c=ed_col[ed_pos];if(r<ed_top)ed_top=r;if(r>=ed_top+ED_ROWS)ed_top=r-ED_ROWS+1;
 gui_frame("MiOS | EDITOR GRAFICO",p,status);vbe_rect(24,112,976,522,0xf3f7fb);
 vbe_text(40,126,dirty?"MODIFICADO - sin guardar":pending?"RAM guardada - disco pendiente":"Sin cambios pendientes",0x18354a);
 for(unsigned i=0;i<ed_len;i=ed_next(i)){unsigned y=ed_row[i];if(y<ed_top)continue;if(y>=ed_top+ED_ROWS)break;if(ed_data[i]=='\n'||ed_data[i]=='\r')continue;char g[2]={(char)ed_glyph(i),0};vbe_text(60+8*(int)ed_col[i],164+24*(int)(y-ed_top),g,0x18354a);}
 vbe_rect(60+8*(int)c,181+24*(int)(r-ed_top),8,2,0x315b98);char b[12];ed_num(b,ed_len);vbe_text(740,126,"Bytes:",0x18354a);vbe_text(800,126,b,0x18354a);
 vbe_text(36,685,"F9 Guardar | F10/Esc Salir | Ctrl+C Copiar linea | Ctrl+V Pegar (interno)",0xc3d6e9);
 vbe_text(36,711,"Flechas / PgUp / PgDn | Inicio / Fin | Enter nueva linea | Supr / Borrar",0xc3d6e9);gui_present();
}
static void gui_edit(const char *p,char *result){
    uint32_t size=0;char status[80]="Escribe o pega texto. F9 guarda; F10/Esc sale.";int dirty=0,pending=0;
    if(!vfs_exists(p)){cpy_k(result,"Edicion rechazada: archivo inexistente.",80);goto wipe;}
    if(!vfs_can_edit(p)){cpy_k(result,"Edicion rechazada: permisos, carpeta o archivo protegido.",80);goto wipe;}
    if(vfs_read_file(p,ed_data,sizeof ed_data,&size)){cpy_k(result,"Edicion rechazada: lectura fallida o supera 64 KiB.",80);goto wipe;}
    if(ex_magic(ed_data,size)){cpy_k(result,"Archivo binario: use F3 para ver bytes, no editar.",80);goto wipe;}
    ed_len=size;ed_pos=ed_top=0;ed_crlf=0;
    for(unsigned i=0;i<ed_len;i++){unsigned c=ed_data[i];if(c=='\r'&&i+1<ed_len&&ed_data[i+1]=='\n'){ed_crlf=1;continue;}if((c<32&&c!='\n'&&c!='\t')||c==127){cpy_k(result,"Archivo no compatible con editor de texto (datos de control).",80);goto wipe;}}
    ed_utf8=ed_is_utf8();
    for(;;){gui_ed_render(p,status,dirty,pending);int k=ex_key();
        if(k==309||k==27){if(dirty||pending){vbe_rect(24,648,976,100,0x203950);desk_label(36,675,pending&&!dirty?"Disco pendiente: S reintentar | N salir (RAM pendiente) | Esc continuar":"S guardar y salir | N descartar edicion | Esc continuar",115,0xf3c878);gui_present();int a=ex_key();if(a=='s'||a=='S'){if(!ed_save(p,&dirty,&pending,status))continue;cpy_k(result,"Archivo guardado.",80);break;}if(a!='n'&&a!='N')continue;cpy_k(result,pending?"Salida: cambios previos en RAM. F9 reintenta el disco.":"Edicion descartada; archivo sin modificar.",80);break;}cpy_k(result,"Editor cerrado.",80);break;}
        if(k==308){ed_save(p,&dirty,&pending,status);continue;}
        if(k==258){ed_pos=ed_prev(ed_pos);continue;}if(k==259){ed_pos=ed_next(ed_pos);continue;}
        if(k==260||k==261){ed_pos=ed_at(ed_row[ed_pos],k==260?0:ED_WIDTH);continue;}
        if(k==256||k==257||k==310||k==311){unsigned r=ed_row[ed_pos],c=ed_col[ed_pos],step=(k==310||k==311)?ED_ROWS:1;if(k==256||k==310)r=r>step?r-step:0;else{r+=step;if(r>ed_row[ed_len])r=ed_row[ed_len];}ed_pos=ed_at(r,c);continue;}
        if(k==8&&ed_pos){ed_delete(ed_prev(ed_pos),ed_pos);dirty=1;continue;}if(k==262&&ed_pos<ed_len){ed_delete(ed_pos,ed_next(ed_pos));dirty=1;continue;}
        if(k==3){unsigned a=ed_pos,b=ed_pos;while(a&&ed_data[a-1]!='\n')a--;while(b<ed_len&&ed_data[b]!='\n'&&ed_data[b]!='\r')b++;if(b-a>=sizeof con_clip){cpy_k(status,"Linea demasiado larga para portapapeles interno (127 bytes).",80);continue;}if(ed_utf8){int ok=1;for(unsigned i=a;i<b;i++)if(ed_data[i]>=128)ok=0;if(!ok){cpy_k(status,"Copia interna de linea UTF-8: solo ASCII.",80);continue;}}for(unsigned i=a;i<b;i++)con_clip[i-a]=ed_data[i];con_clip[b-a]=0;cpy_k(status,"Linea copiada al portapapeles interno.",80);continue;}
        if(k==22||k==313){char paste[128];cpy_k(paste,con_clip,sizeof paste);int n=k_strlen(paste);if(!n){cpy_k(status,"No se recibio texto valido o portapapeles vacio.",80);continue;}if(ed_utf8){int ok=1;for(int i=0;i<n;i++)if((unsigned char)paste[i]>=128)ok=0;if(!ok){cpy_k(status,"Pegado UTF-8: solo texto ASCII en esta version.",80);continue;}}if(ed_insert((const uint8_t*)paste,n)){dirty=1;cpy_k(status,"Texto pegado. F9 guarda.",80);}else cpy_k(status,"No cabe el texto; limite 65536 bytes.",80);continue;}
        uint8_t b[4];unsigned n=0;if(k==10){if(ed_crlf){b[0]='\r';b[1]='\n';n=2;}else{b[0]='\n';n=1;}}else if(k==9){b[0]='\t';n=1;}else if(k>=32&&k<256&&k!=127)n=ed_encode(k,b);
        if(n){if(ed_insert(b,n))dirty=1;else cpy_k(status,"Archivo lleno: limite de 65536 bytes.",80);}
    }
wipe:
    for(unsigned i=0;i<sizeof ed_data;i++)ed_data[i]=0;
}

#define GUI_ROWS 13
static void gui_home_path(char *path){if(active_uid)home_path(account_name(active_uid),path);else cpy_k(path,"/",256);}
static int gui_basename(const char *s){if(!*s||str_eq_k(s,".")||str_eq_k(s,".."))return 0;for(;*s;s++)if(*s=='/')return 0;return 1;}
static void gui_files_draw(const char *path,const vfs_entry_t *list,int n,int sel,int top,const char *status){
 gui_frame("MiOS | EXPLORADOR GRAFICO",path,status);vbe_rect(24,112,650,522,0x203950);vbe_rect(686,112,314,522,0x203950);
 vbe_text(40,126,"NOMBRE",0xc3d6e9);vbe_text(530,126,"TIPO",0xc3d6e9);vbe_text(702,126,"INFORMACION",0xc3d6e9);
 for(int j=top;j<=n&&j<top+GUI_ROWS;j++){int y=154+(j-top)*35;int dir=!j||list[j-1].dir;
 vbe_rect(32,y,634,32,j==sel?desk_accent():0x14283d);vbe_rect(43,y+8,21,17,dir?0xe5ad50:0x63b5e8);
 if(dir)vbe_rect(43,y+5,10,5,0xe5ad50);else vbe_rect(47,y+12,12,2,0xffffff);
 desk_label(78,y+8,j?list[j-1].name:"[..] Volver atras",54,0xffffff);vbe_text(530,y+8,dir?"Carpeta":"Archivo",0xc3d6e9);}
 if(n==0)vbe_text(78,196,"Carpeta vacia",0xc3d6e9);
 if(sel){const vfs_entry_t *e=&list[sel-1];desk_label(702,166,e->name,35,0xffffff);vbe_text(702,202,e->dir?"Directorio":"Archivo",0xc3d6e9);vbe_text(702,242,"Propietario:",0xc3d6e9);desk_label(702,264,account_name(e->uid),35,0xffffff);char m[]="Permisos: 000";m[10]='0'+((e->mode>>6)&7);m[11]='0'+((e->mode>>3)&7);m[12]='0'+(e->mode&7);vbe_text(702,300,m,0xffffff);}
 else vbe_text(702,166,"Directorio superior",0xffffff);
 vbe_text(36,681,"F1 Ayuda | F2 Renombrar | F3 Ver | F4 Archivo | F5 Copiar | F6 Mover",0xc3d6e9);
 vbe_text(36,703,"F7 Carpeta | F8 Borrar | F9 Guardar | F10 Salir | F11 Editar | H: Home",0xc3d6e9);
 vbe_text(36,725,"Ctrl+C/X/V: copiar/cortar/pegar | Esc/Izq: subir | C/M: ruta manual",0xc3d6e9);gui_present();
}
/* Internal file clipboard scoped to one explorer invocation. */
static int gui_transfer(const char *source,const char *dest,int dir,int cut){
 char p[256],q[256];const char *name=source;for(const char *s=source;*s;s++)if(*s=='/')name=s+1;
 if(!gui_basename(name)||user_resolve(dest,dest,p)||!vfs_access_dir(p)||user_resolve(p,name,q)||vfs_exists(q))return -1;
 if(user_resolve(source,source,p)||!str_eq_k(p,source)||!vfs_exists(p)||!!vfs_is_dir(p)!=!!dir)return -1;
 if(dir)return cut?-1:vfs_copy_tree(p,q,active_uid);
 return cut?vfs_move(p,q,active_uid):vfs_copy(p,q,active_uid);
}
static int gui_pick_folder(const char *start,char *out){
 char path[256],q[256],status[80]="F9: elegir carpeta | Esc: cancelar | Izq: subir";static vfs_entry_t list[VFS_MAX_NODES];int sel=0,top=0;cpy_k(path,start,256);
 for(;;){int n=vfs_entries(path,list),m=0;if(n<0)return 0;for(int i=0;i<n;i++)if(list[i].dir)list[m++]=list[i];n=m;
 if(sel<0)sel=0;if(sel>n)sel=n;if(sel<top)top=sel;if(sel>=top+GUI_ROWS)top=sel-GUI_ROWS+1;
 gui_files_draw(path,list,n,sel,top,status);vbe_rect(24,648,976,100,0x101d30);desk_label(36,659,status,119,0xffffff);vbe_text(36,685,"Enter: abrir carpeta | F9: elegir carpeta actual | Esc: cancelar",0xc3d6e9);vbe_text(36,711,"Izq: subir | H: inicio | Flechas: elegir",0xc3d6e9);gui_present();int k=ex_key();
 if(k==27||k==309)return 0;if(k==308){cpy_k(out,path,256);return 1;}
 if(k=='h'||k=='H'){gui_home_path(path);sel=top=0;continue;}
 if(k==256){sel--;continue;}if(k==257){sel++;continue;}if(k==310){sel-=GUI_ROWS;continue;}if(k==311){sel+=GUI_ROWS;continue;}
 if(k==258||(!sel&&(k==10||k==259))){ex_back(path,q,&sel,&top,status);continue;}
 if(sel&&(k==10||k==259)){if(!user_resolve(path,list[sel-1].name,q)&&vfs_access_dir(q)){cpy_k(path,q,256);sel=top=0;}else cpy_k(status,"Acceso denegado.",80);}
 }
}
static int gui_files(void){
 char path[256],p[256],q[256],input[256],status[80]="F9 guarda los cambios en disco.";static vfs_entry_t list[VFS_MAX_NODES];int sel=0,top=0,clip_dir=0,clip_cut=0;char clip[256]={0};
 if(user_resolve(cwd,cwd,path)||!vfs_access_dir(path))gui_home_path(path);
 for(;;){int n=vfs_entries(path,list);if(n<0){gui_home_path(path);n=vfs_entries(path,list);if(n<0)return 1;sel=top=0;}
 if(sel<0)sel=0;if(sel>n)sel=n;if(sel<top)top=sel;if(sel>=top+GUI_ROWS)top=sel-GUI_ROWS+1;
 gui_files_draw(path,list,n,sel,top,status);int k=ex_key();if(k==309)return 1;
 if(k==22||k==313){if(!clip[0])cpy_k(status,"Portapapeles de archivos vacio.",80);else if(gui_transfer(clip,path,clip_dir,clip_cut))cpy_k(status,"Pegado rechazado: destino existe, permisos o limite.",80);else{cpy_k(status,"Archivo/carpeta pegado. F9 guarda.",80);if(clip_cut)clip[0]=0;}continue;}
 if(k=='h'||k=='H'){gui_home_path(path);sel=top=0;continue;}
 if(k==27||k==258||k==8||(!sel&&(k==10||k==259))){ex_back(path,q,&sel,&top,status);continue;}
 if(k==256){sel--;continue;}if(k==257){sel++;continue;}if(k==260){sel=0;continue;}if(k==261){sel=n;continue;}if(k==310){sel-=GUI_ROWS;continue;}if(k==311){sel+=GUI_ROWS;continue;}
 if(k==300){gui_frame("MiOS | AYUDA EXPLORADOR",path,"Pulsa una tecla para volver.");vbe_text(48,160,"F4/F7: crear. F5/F6: elegir carpeta; F9 confirma destino.",0xffffff);vbe_text(48,200,"Ctrl+C/X/V: copiar/cortar/pegar. C/M: ruta manual.",0xffffff);vbe_text(48,240,"F8: borrar archivo o carpeta vacia, con confirmacion.",0xffffff);vbe_text(48,280,"F2 renombrar; F11 editar; Enter abrir; F9 guardar disco.",0xffffff);gui_present();ex_key();continue;}
 if(k==308){unsigned g=store_gen;store_save();cpy_k(status,g!=store_gen?"Cambios guardados en disco.":"No se pudo confirmar el guardado.",80);continue;}
 if(k==303||k==306){if(gui_input(k==303?"Nombre del nuevo archivo:":"Nombre de la nueva carpeta:",input,64)){int r=!gui_basename(input)||user_resolve(path,input,q)||vfs_exists(q)||(k==303?vfs_create_file(q,active_uid,0):vfs_mkdir(q,active_uid,0));cpy_k(status,r?"No se pudo crear.":"Creado. F9 guarda.",80);}continue;}
 if(!sel||user_resolve(path,list[sel-1].name,p))continue;int dir=list[sel-1].dir;
 if(k==3||k==24){if(dir&&k==24){cpy_k(status,"Cortar carpetas no disponible; usa copiar.",80);continue;}cpy_k(clip,p,256);clip_dir=dir;clip_cut=k==24;cpy_k(status,clip_cut?"Cortado. Abre destino y Ctrl+V.":"Copiado. Abre destino y Ctrl+V.",80);continue;}
 if(k==314||k=='e'||k=='E'){if(dir)cpy_k(status,"Selecciona un archivo de texto.",80);else gui_edit(p,status);continue;}
 if(k==10||k==259||k==302){if(dir){if(k!=302&&vfs_access_dir(p)){cpy_k(path,p,256);sel=top=0;}else cpy_k(status,"Directorio: acceso denegado o usa Enter.",80);}else{vbe_leave();if(k==302)ex_view(p);else ex_open(p);if(!desk_enter())return 0;}continue;}
 int r=-1;if(k==304||k==305){if(dir&&k==305){cpy_k(status,"Mover carpetas no disponible.",80);continue;}if(!gui_pick_folder(path,input))continue;r=gui_transfer(p,input,dir,k==305);if(!r)clip[0]=0;cpy_k(status,r?"Operacion rechazada: destino existe, permisos o limite.":"Operacion realizada. F9 guarda.",80);continue;}if(k==307){if(!gui_confirm("Eliminar elemento seleccionado?"))continue;r=dir?vfs_remove_dir(p,cwd,0,0,active_uid):vfs_remove_file(p,active_uid);}
 else if(k==301||k=='c'||k=='m'||k=='C'||k=='M'){if(k=='c'||k=='C')k=304;else if(k=='m'||k=='M')k=305;if(dir&&k!=304){cpy_k(status,"Mover/renombrar carpetas no disponible; copia permitida.",80);continue;}if(!gui_input(k==301?"Nuevo nombre del archivo:":"Ruta completa de destino:",input,k==301?64:256))continue;
 if((k==301&&!gui_basename(input))||user_resolve(path,input,q)||vfs_exists(q))r=-1;else if(k==304)r=dir?vfs_copy_tree(p,q,active_uid):vfs_copy(p,q,active_uid);else r=vfs_move(p,q,active_uid);
 }else continue;if(!r)clip[0]=0;cpy_k(status,r?"Operacion rechazada: permisos, tipo o destino.":"Operacion realizada. F9 guarda.",80);
 }
}
static void gui_run(unsigned app){
 if(!desk_enter()){vga_print("[ERROR] RGB no disponible. Usa explorer.\n");return;}
 int entered=1;if(!app)entered=gui_files();else{char in[256],p[256],result[80];gui_frame("MiOS | EDITOR GRAFICO",cwd,"Selecciona un archivo de texto existente.");if(gui_input("Ruta del archivo existente:",in,sizeof in)){if(user_resolve(cwd,in,p))cpy_k(result,"Ruta no permitida.",80);else gui_edit(p,result);gui_frame("MiOS | EDITOR GRAFICO",cwd,result);gui_present();ex_key();}}
 if(entered)vbe_leave();ui_home();
}
