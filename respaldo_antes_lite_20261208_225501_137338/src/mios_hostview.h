/* 15.25-15.36: dedicated remote browser, keyboard-driven, loopback HTTP. */
#define HOSTVIEW_W 800u
#define HOSTVIEW_H 600u
#define HOSTVIEW_BYTES (HOSTVIEW_W*HOSTVIEW_H*3u)
#define HOST_META 512u
#define HOST_TEXT 160u
static char host_token[33],host_address[HOST_META],host_status[65];
static int host_has_frame,host_auto,host_hints;
static unsigned host_tab=1,host_tabs=1,host_wire;
static uint8_t host_decoded[HOSTVIEW_BYTES];
extern int teclado_ctrl(void),teclado_shift(void);
extern int teclado_alt_izq(void);
static int host_hex(unsigned c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}
static int host_session(void){
 if(!http_fetch_once("http://10.0.2.2:8223/session",0)||http_code!=200||http_n-http_body!=32)return 0;
 for(unsigned i=0;i<32;i++){unsigned c=http_buf[http_body+i];if(!host_hex(c))return 0;host_token[i]=(char)c;}host_token[32]=0;return 1;
}
/* HTTP client sends one <=536 byte request. Hex input is capped at 160 bytes. */
static int host_request(char *out,const char *action,const char *value){
 const char *parts[]={"http://10.0.2.2:8223/control?t=",host_token,"&a=",action,"&v="};unsigned n=0;
 for(unsigned j=0;j<5;j++)for(unsigned i=0;parts[j][i];i++){if(n>=399)return 0;out[n++]=parts[j][i];}
 const char *hex="0123456789abcdef";unsigned i=0;while(value&&value[i]){if(i>=HOST_TEXT||n+2>=400)return 0;unsigned c=(unsigned char)value[i++];out[n++]=hex[c>>4];out[n++]=hex[c&15];}out[n]=0;return 1;
}
static void host_copy_field(char *dst,const uint8_t *p,unsigned n){unsigned i=0;while(i<n&&p[i]){unsigned c=p[i];dst[i++]=(c>=32&&c<127)?(char)c:'?';}dst[i]=0;}
static int host_decode(const uint8_t *p,unsigned n,const uint8_t **pixels){
 const unsigned head=8u+HOST_META+64u+2u;
 if(n<head||!p[head-2]||p[head-2]>p[head-1]||p[head-1]>6)return 0;
 if(http_prefix(p,n,"MIOSZIP3")){unsigned z=0;if(!pdf_inflate(p+head,n-head,host_decoded,sizeof host_decoded,&z)||z!=HOSTVIEW_BYTES)return 0;*pixels=host_decoded;}
 else if(http_prefix(p,n,"MIOSRGB3")&&n-head==HOSTVIEW_BYTES)*pixels=p+head;
 else return 0;
 return 1;
}
static int host_response(void){
 if(http_code!=200||http_n<http_body)return 0;const uint8_t *p=http_buf+http_body,*pixels;unsigned n=http_n-http_body;
 if(!host_decode(p,n,&pixels))return 0;
 host_copy_field(host_address,p+8,HOST_META-1);host_copy_field(host_status,p+8+HOST_META,64);
 host_tab=p[8+HOST_META+64];host_tabs=p[8+HOST_META+65];host_wire=n;
 for(unsigned y=0;y<HOSTVIEW_H;y++)for(unsigned x=0;x<HOSTVIEW_W;x++,pixels+=3)vbe_pixel(112+x,98+y,vbe_rgb(pixels[0],pixels[1],pixels[2]));
 host_has_frame=1;return 1;
}
static void host_bar(void){
 vbe_rect(0,0,VBE_W,94,0x14283d);vbe_rect(0,0,VBE_W,34,0x101d30);
 vbe_text(20,10,"MiOS | ARGOS BROWSER - TECLADO",0xffffff);
 char tabs[]="Pestana 1/1";tabs[8]=(char)('0'+host_tab);tabs[10]=(char)('0'+host_tabs);vbe_text(420,10,tabs,0xc3d6e9);
 char wire[12];ed_num(wire,host_wire/1024);vbe_text(580,10,wire,0xc3d6e9);vbe_text(636,10,"KiB/frame",0xc3d6e9);
 vbe_text(800,10,host_auto?"AUTO: 5s":"AUTO: OFF",0x91e2b0);
 vbe_rect(20,40,984,42,0x203950);vbe_text(32,48,"URL:",0xc3d6e9);
 desk_label(80,48,host_address,112,0xffffff);
 vbe_rect(0,702,VBE_W,66,0x101d30);
 desk_label(20,706,host_status,120,0xffffff);
 vbe_text(20,726,"F2 URL | F3 Scholar | F4 Inicio | F5 Recarga | F6 Auto | F7 Vista | F8 Texto | F12 Enlaces",0xc3d6e9);
 vbe_text(20,746,"Ctrl+T/W/Tab: pestanas | Ctrl+S/J: descargas | Ctrl+F: buscar | F10 Salir",0xc3d6e9);
 gui_present();
}
static int host_action(const char *action,const char *value){
 char url[400];if(!host_request(url,action,value)){cpy_k(host_status,"Entrada demasiado larga (max 160 bytes).",65);return 0;}
 if(!http_fetch_once(url,0)||!host_response()){cpy_k(host_status,"Sin respuesta valida. Revisa el BAT; F7 reintenta.",65);return 0;}return 1;
}
static int host_input(const char *title,char *s){
 unsigned n=0,pos=0;s[0]=0;
 for(;;){vbe_rect(72,39,932,48,0x79b8f1);vbe_rect(74,41,928,44,0x101d30);vbe_text(84,43,title,0xc3d6e9);
 unsigned start=pos>108?pos-108:0;desk_label(84,62,s+start,112,0xffffff);vbe_rect(84+8*(int)(pos-start),78,8,2,0x91e2b0);gui_present();
 int k=ex_key();if(k==27)return 0;if(k==10)return n!=0;
 if(k==258&&pos)pos--;else if(k==259&&pos<n)pos++;else if(k==260)pos=0;else if(k==261)pos=n;
 else if(k==8&&pos){for(unsigned j=pos;j<=n;j++)s[j-1]=s[j];pos--;n--;}
 else if(k==262&&pos<n){for(unsigned j=pos;j<n;j++)s[j]=s[j+1];n--;}
 else if(k>=32&&k<127&&n<HOST_TEXT){for(unsigned j=n+1;j>pos;j--)s[j]=s[j-1];s[pos++]=(char)k;n++;}
 }
}
static int host_resume(void){
 if(!vbe_enter()){vga_print("[ERROR] No se pudo restaurar navegador RGB.\n");return 0;}
 vbe_rect(0,0,VBE_W,VBE_H,0x14283d);vbe_rect(108,94,808,608,0x42617b);vbe_rect(112,98,800,600,0xffffff);host_action("view",0);host_bar();return 1;
}
static int host_download(void){
 char req[400],name[HOST_TEXT+1];static char link[4001];
 if(!host_request(req,"downloadlink",0)||!http_fetch_once(req,0)||http_code!=200||http_n<http_body||http_n-http_body<=8||http_n-http_body>4008||!http_prefix(http_buf+http_body,http_n-http_body,"MIOSURL1")){cpy_k(host_status,"Selecciona enlace HTTPS directo con Tab.",65);return 1;}
 unsigned n=http_n-http_body-8;for(unsigned i=0;i<n;i++){unsigned c=http_buf[http_body+8+i];if(c<=32||c>=127||c=='#'){cpy_k(host_status,"URL de descarga no admitida.",65);return 1;}link[i]=(char)c;}link[n]=0;
 if(!starts_with_k(link,"https://")||!host_input("Nombre en /descargas (ej. articulo.pdf)",name))return 1;
 if(!gui_basename(name)||k_strlen(name)>=VFS_MAX_NAME||!dl_suffix(name,".pdf")){cpy_k(host_status,"Por ahora: nombre simple terminado en .pdf.",65);return 1;}
 vbe_leave();ui_home();vga_print("Descarga HTTPS nativa de MiOS. Esc cancela.\n");dl_run(link,name);vga_print("Pulsa una tecla para volver al navegador.\n");ex_key();return host_resume();
}
static int host_downloads(void){
 char old[256];cpy_k(old,cwd,256);vbe_leave();ui_home();
 if(vfs_access_dir("/descargas")){cpy_k(cwd,"/descargas",256);gui_run(0);cpy_k(cwd,old,256);}else{vga_print("No existe /descargas o acceso denegado. Pulsa una tecla.\n");ex_key();}
 return host_resume();
}
static void hostview_show(void){
 if(active_uid||!ready){vga_print("Solo administrador; ejecuta connect primero.\n");return;}
 if(!host_session()){vga_print("[ERROR] Host interactivo no disponible. Actualiza el Python permanente e inicia el BAT.\n");return;}
 if(!vbe_enter()){vga_print("[ERROR] Modo RGB no disponible.\n");return;}
 host_has_frame=host_auto=host_hints=0;host_tab=host_tabs=1;host_wire=0;host_address[0]=0;cpy_k(host_status,"Conectando con Windows...",65);
 vbe_rect(0,0,VBE_W,VBE_H,0x14283d);vbe_rect(108,94,808,608,0x42617b);vbe_rect(112,98,800,600,0xffffff);host_bar();
 host_action("view",0);host_bar();uint32_t last=info_clock();unsigned spins=0;
 for(;;){int k=0;if(inb(0x64)&1)k=teclado_leer();if(!k){if(host_auto&&++spins>=4096){spins=0;uint32_t now=info_clock();if(now&&(!last||now<last||now-last>=5)){host_action("view",0);host_bar();last=info_clock();}}__asm__ volatile("pause");continue;}
 if(k==309)break;if(k==27){if(host_hints){host_hints=0;host_action("cancelhints",0);host_bar();continue;}break;}
 const char *act=0,*val=0;char input[HOST_TEXT+1],letter[2]={0,0};
 int ctrl=teclado_ctrl(),shift=teclado_shift();
 if(ctrl&&(k=='s'||k=='S')){if(!host_download()){host_token[0]=0;host_auto=0;ui_home();return;}host_bar();last=info_clock();continue;}
 if(ctrl&&(k=='j'||k=='J')){if(!host_downloads()){host_token[0]=0;host_auto=0;ui_home();return;}host_bar();last=info_clock();continue;}
 if(ctrl&&(k=='t'||k=='T'))act="newtab";
 else if(ctrl&&(k=='w'||k=='W'))act="closetab";
 else if(ctrl&&k==9)act=shift?"lasttab":"nexttab";
 else if(ctrl&&(k=='a'||k=='A'))act="selectall";
 else if(k==315){if(host_hints){if(host_input("Numero de enlace/campo (1-30)",input)){act="choose";val=input;host_hints=0;}else act="view";}else{act="hints";host_hints=1;}}
 else if(k==301||k==302||k==307||(ctrl&&(k=='l'||k=='L'||k=='f'||k=='F'))){int isfind=ctrl&&(k=='f'||k=='F');int isurl=k==301||(ctrl&&(k=='l'||k=='L'));
 if(host_input(isfind?"Buscar texto en pagina":isurl?"URL (Enter ir, Esc cancelar)":k==302?"Google Academico (Enter buscar, Esc cancelar)":"Texto para el campo activo (Enter enviar, Esc cancelar)",input)){act=isfind?"find":isurl?"go":k==302?"search":"type";val=input;}else act="view";}
 else if(ctrl){continue;}
 else if(k==300){cpy_k(host_status,"F12 numera/elige; Ctrl+L/F/S/J; F8 texto.",65);host_bar();continue;}
 else if(k==303)act="home";else if(k==304)act="reload";else if(k==305){host_auto=!host_auto;cpy_k(host_status,host_auto?"Actualizacion automatica activa.":"Actualizacion automatica desactivada.",65);host_bar();last=info_clock();continue;}
 else if(k==306){if(!host_session()){cpy_k(host_status,"Host no disponible. Revisa el BAT.",65);host_bar();continue;}act="view";}else if(k==308||(k==258&&teclado_alt_izq()))act="back";else if(k==314||(k==259&&teclado_alt_izq()))act="forward";
 else if(k==256)act="up";else if(k==257)act="down";else if(k==258)act="left";else if(k==259)act="right";else if(k==310)act="pgup";else if(k==311)act="pgdn";
 else if(k==9)act=shift?"prevtab":"tab";else if(k==260)act="caretstart";else if(k==261)act="caretend";else if(k==10)act="enter";else if(k==8)act="backspace";else if(k==262)act="delete";else if(k>=32&&k<127){letter[0]=(char)k;act="type";val=letter;}
 if(act){if(!str_eq_k(act,"hints")&&!str_eq_k(act,"view"))host_hints=0;cpy_k(host_status,"Procesando solicitud en Windows...",65);host_bar();host_action(act,val);host_bar();last=info_clock();}
 }
 host_token[0]=0;host_auto=0;vbe_leave();ui_home();
}
static int hostview_command(const char *line){
 if(str_eq_k(line,"help hostview")||str_eq_k(line,"help hosttest")||str_eq_k(line,"help gbrowser")){vga_print("hosttest: HTTP del PC en 10.0.2.2:8223.\nhostview / gbrowser: navegador RGB interactivo. F2 URL, F3 Scholar, F12 enlaces, Ctrl+T/W/Tab pestanas, Ctrl+S/J PDF, F10 salir.\n");return 1;}
 int test=str_eq_k(line,"hosttest"),view=str_eq_k(line,"hostview")||str_eq_k(line,"gbrowser");if(!test&&!view)return 0;
 if(active_uid){vga_print("Solo administrador.\n");return 1;}
 if(!ready){vga_print("Ejecuta connect primero.\n");return 1;}
 if(test){if(http_fetch("http://10.0.2.2:8223/health",0)&&http_code==200&&http_n-http_body==7&&http_prefix(http_buf+http_body,7,"MIOS OK"))vga_print("[OK] PC 10.0.2.2:8223 - HTTP 200 - MIOS OK\n");else vga_print("[ERROR] No responde el puente de Windows en 8223.\n");return 1;}
 hostview_show();return 1;
}
