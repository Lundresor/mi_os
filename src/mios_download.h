/* HTTPS downloads: stage complete authenticated response in RAM, then commit via VFS. */
static unsigned dl_attempts,dl_success,dl_failed,dl_cancelled,dl_total,dl_bytes,dl_code,dl_elapsed;
static int dl_kind,dl_cancel,dl_saved;
static char dl_path[256],dl_status[96];
static uint8_t dl_sha[32];
static uint32_t dl_start;
static unsigned dl_last_display;
static void dl_hash(const uint8_t *b,unsigned n,uint8_t *out){br_sha256_context ctx;br_sha256_init(&ctx);br_sha256_update(&ctx,b,n);br_sha256_out(&ctx,out);}
static void dl_print_hash(const uint8_t *b){const char *h="0123456789abcdef";for(unsigned i=0;i<32;i++){vga_putc(h[b[i]>>4]);vga_putc(h[b[i]&15]);}vga_putc('\n');}
static void dl_num(char *out,unsigned *n,unsigned v){char b[12];ed_num(b,v);for(unsigned i=0;b[i]&&*n<79;i++)out[(*n)++]=b[i];}
static void dl_add(char *out,unsigned *n,const char *s){while(*s&&*n<79)out[(*n)++]=*s++;}
/* Estimate progress only when a single, valid Content-Length is visible.
 * The final HTTP parser still verifies the response independently. */
static unsigned dl_wire_expected(unsigned bytes){
    unsigned end=0,limit=bytes<16384?bytes:16384;for(unsigned i=0;i+3<limit;i++)if(http_buf[i]==13&&http_buf[i+1]==10&&http_buf[i+2]==13&&http_buf[i+3]==10){end=i+4;break;}
    if(!end)return 0;unsigned len=0,seen=0;
    for(unsigned i=0;i<end;){unsigned e=i;while(e<end&&http_buf[e]!=10)e++;unsigned z=e;if(z>i&&http_buf[z-1]==13)z--;unsigned j=i;while(j<z&&http_buf[j]!=':')j++;
        if(j<z&&http_token(http_buf+i,j-i,"transfer-encoding"))return 0;
        if(j<z&&http_token(http_buf+i,j-i,"content-length")){if(seen++)return 0;unsigned p=j+1;while(p<z&&(http_buf[p]==' '||http_buf[p]==9))p++;while(z>p&&(http_buf[z-1]==' '||http_buf[z-1]==9))z--;if(p==z)return 0;while(p<z){unsigned c=http_buf[p++];if(c<'0'||c>'9'||len>(sizeof http_buf-(c-'0'))/10)return 0;len=len*10+c-'0';}}
        i=e+1;
    }return seen&&len<=sizeof http_buf-end?end+len:0;
}
static int dl_progress(unsigned bytes){
    if(inb(0x64)&1){int k=teclado_leer();if(k==27){dl_cancel=1;return 0;}}
    if(dl_last_display!=~0u&&bytes>=dl_last_display&&bytes-dl_last_display<4096)return 1;dl_last_display=bytes;
    uint32_t now=info_clock();unsigned secs=now>=dl_start&&dl_start?now-dl_start:0;
    char msg[80];unsigned n=0;dl_add(msg,&n," HTTPS RX ");dl_num(msg,&n,bytes);dl_add(msg,&n," B | ");unsigned expected=dl_wire_expected(bytes);if(expected){unsigned pct=bytes>=expected?100:bytes*100u/expected;dl_add(msg,&n,"[");for(unsigned i=0;i<10;i++)dl_add(msg,&n,i<pct/10?"#":"-");dl_add(msg,&n,"] ");dl_num(msg,&n,pct);dl_add(msg,&n,"% | ");}dl_num(msg,&n,secs);dl_add(msg,&n," s | Esc cancelar");msg[n]=0;
    ex_text(0,0,80,msg,0x1f);return 1;
}
static int dl_suffix(const char *s,const char *ext){unsigned n=k_strlen(s),m=k_strlen(ext);if(n<m)return 0;for(unsigned i=0;i<m;i++){unsigned c=(unsigned char)s[n-m+i];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)ext[i])return 0;}return 1;}
static int dl_extension_ok(const char *p,int k){
    if(dl_suffix(p,".pdf"))return k==1;if(dl_suffix(p,".png"))return k==2;if(dl_suffix(p,".jpg")||dl_suffix(p,".jpeg"))return k==3;if(dl_suffix(p,".zip")||dl_suffix(p,".docx")||dl_suffix(p,".xlsx")||dl_suffix(p,".pptx"))return k==4;if(dl_suffix(p,".gif"))return k==5;return 1;
}
static int dl_target(const char *name,char *out,int *make_dir){
    *make_dir=0;if(!*name)return 0;int simple=1;for(unsigned i=0;name[i];i++)if(name[i]=='/')simple=0;
    if(!simple)return !user_resolve(cwd,name,out)&&!vfs_exists(out)&&!str_eq_k(out,"/");
    if(str_eq_k(name,".")||str_eq_k(name,"..")||k_strlen(name)>=VFS_MAX_NAME)return 0;
    if(vfs_exists("/descargas")){if(!vfs_is_dir("/descargas"))return 0;}else *make_dir=1;
    return !user_resolve("/descargas",name,out)&&!vfs_exists(out);
}
static void dl_report(void){vga_print("Descarga: ");vga_print(dl_status[0]?dl_status:"Sin descargas en esta sesion.");vga_putc('\n');if(dl_path[0]){vga_print("Destino: ");vga_print(dl_path);vga_putc('\n');}info_field("HTTP: ",dl_code,"");info_field("Bytes de cuerpo: ",dl_bytes,"");info_field("Tiempo aproximado: ",dl_elapsed," s");if(dl_elapsed)info_field("Promedio de cuerpo: ",dl_bytes/dl_elapsed," B/s");if(dl_saved){vga_print("Tipo estimado: ");vga_print(ex_kind(dl_kind));vga_print("\nSHA256: ");dl_print_hash(dl_sha);} }
static int dl_run(const char *url,const char *name){
    int make_dir=0;uint8_t old_header[160];dl_attempts++;dl_bytes=dl_code=dl_elapsed=dl_saved=dl_cancel=0;dl_kind=0;dl_path[0]=0;dl_start=info_clock();
    if(!starts_with_k(url,"https://")){cpy_k(dl_status,"Solo se permiten URL https://.",sizeof dl_status);goto fail;}
    if(!dl_target(name,dl_path,&make_dir)){cpy_k(dl_status,"Destino invalido, existente o carpeta no disponible.",sizeof dl_status);goto fail;}
    for(unsigned i=0;i<160;i++)old_header[i]=VGA_MEM[i];dl_last_display=~0u;tls_download_progress=dl_progress;dl_progress(0);
    int ok=0;if(!dl_cancel)ok=http_fetch(url,0);tls_download_progress=0;for(unsigned i=0;i<160;i++)VGA_MEM[i]=old_header[i];
    dl_code=dl_cancel?0:http_code;uint32_t now=info_clock();if(dl_start&&now>=dl_start)dl_elapsed=now-dl_start;
    if(dl_cancel){cpy_k(dl_status,"Cancelada; no se guardo archivo.",sizeof dl_status);dl_cancelled++;goto fail;}
    if(!ok||!http_ok||!http_secure||http_code!=200||http_n<http_body){cpy_k(dl_status,"Respuesta HTTPS no completa o HTTP distinto de 200.",sizeof dl_status);goto fail;}
    dl_bytes=http_n-http_body;if(dl_bytes>VFS_MAX_DATA){cpy_k(dl_status,"Archivo supera 8388608 bytes; no se guardo.",sizeof dl_status);goto fail;}
    dl_kind=ex_magic(http_buf+http_body,dl_bytes);if(!dl_extension_ok(dl_path,dl_kind)){cpy_k(dl_status,"Contenido no coincide con extension solicitada.",sizeof dl_status);goto fail;}
    if(make_dir&&vfs_mkdir("/descargas",active_uid,0)){cpy_k(dl_status,"No se pudo crear /descargas.",sizeof dl_status);goto fail;}
    if(vfs_exists(dl_path)||vfs_create_file(dl_path,active_uid,0)){cpy_k(dl_status,"No se pudo crear el archivo; no se sobrescribe.",sizeof dl_status);goto fail;}
    if(vfs_write_file(dl_path,http_buf+http_body,dl_bytes,0)){vfs_remove_file(dl_path,active_uid);cpy_k(dl_status,"Error VFS: no se guardo el archivo.",sizeof dl_status);goto fail;}
    dl_hash(http_buf+http_body,dl_bytes,dl_sha);dl_saved=1;dl_success++;dl_total+=dl_bytes;cpy_k(dl_status,"[OK] Archivo completo guardado en RAM. Usa sync.",sizeof dl_status);dl_report();return 1;
fail: dl_failed++;dl_report();return 0;
}
static void dl_ui(void){static char url[4096],name[256];for(;;){ex_screen(" MiOS 2.0 | ARGOS DOWNLOAD MANAGER");ex_text(2,0,80,"F2: nueva descarga HTTPS. Consulta limite en liteinfo.",ui_attr);ex_text(4,0,80,"Ultimo resultado:",0x1f);ex_text(5,0,80,dl_status[0]?dl_status:"Sin descargas en esta sesion.",ui_attr);ex_text(7,0,80,dl_path,ui_attr);ex_text(10,0,80,"Nombre simple: se guarda en /descargas. Ruta completa: otra carpeta.",ui_attr);ex_text(12,0,80,"No se sobrescriben archivos. Esc cancela durante recepcion TLS.",ui_attr);ex_text(24,0,80," F1 Ayuda | F2 Descargar | F9 Guardar disco | F10/Esc Salir",0x1f);int k=ex_key();if(k==27||k==309)break;if(k==300){ex_screen(" Ayuda descargas");ex_text(3,0,80,"URL HTTPS de descarga directa. Certificados obligatorios.",ui_attr);ex_text(5,0,80,"PDF/PNG/JPEG/ZIP/GIF: comprueba firma, no contenido completo.",ui_attr);ex_text(7,0,80,"No ejecuta binarios. F9 guarda todos los cambios VFS.",ui_attr);ex_key();continue;}if(k==308){ui_home();store_save();vga_print("Pulsa una tecla.\n");ex_key();continue;}if(k==301){if(!ex_input("URL HTTPS:",url,sizeof url)||!ex_input("Nombre o ruta de destino:",name,sizeof name))continue;ui_home();dl_run(url,name);vga_print("Pulsa una tecla.\n");ex_key();}}ui_home();}
static int download_command(const char *line){
    if(str_eq_k(line,"help download")||str_eq_k(line,"help downloads")){vga_print("download https://HOST/RUTA ARCHIVO | downloads | downloadinfo | downloadstats\nfileinfo ARCHIVO: tipo estimado y SHA256. Usa sync. Limite HTTP: liteinfo.\n");return 1;}
    if(starts_with_k(line,"fileinfo ")){const uint8_t *b;char p[256];uint32_t n;uint8_t hash[32];if(user_resolve(cwd,line+9,p)||vfs_read_view(p,&b,&n)){vga_print("Archivo no disponible o protegido.\n");return 1;}vga_print("Archivo: ");vga_print(p);vga_putc('\n');info_field("Bytes: ",n,"");vga_print("Tipo estimado: ");vga_print(ex_kind(ex_magic(b,n)));vga_print("\nSHA256: ");dl_hash(b,n,hash);dl_print_hash(hash);return 1;}
    if(!starts_with_k(line,"download ")&&!str_eq_k(line,"downloads")&&!str_eq_k(line,"downloadinfo")&&!str_eq_k(line,"downloadstats"))return 0;
    if(active_uid){vga_print("Solo administrador.\n");return 1;}if(str_eq_k(line,"downloads")){dl_ui();return 1;}if(str_eq_k(line,"downloadinfo")){dl_report();return 1;}if(str_eq_k(line,"downloadstats")){info_field("Intentos: ",dl_attempts,"");info_field("Exitos: ",dl_success,"");info_field("Fallos (incluye canceladas): ",dl_failed,"");info_field("Canceladas: ",dl_cancelled,"");info_field("Bytes guardados en sesion: ",dl_total,"");return 1;}
    const char *s=line+9;while(*s==' ')s++;static char url[4096];unsigned i=0;while(*s&&*s!=' '&&i<sizeof url-1)url[i++]=*s++;url[i]=0;if(!i||*s!=' '){vga_print("Uso: download https://HOST/RUTA ARCHIVO\n");return 1;}while(*s==' ')s++;if(!*s){vga_print("Indica archivo de destino.\n");return 1;}dl_run(url,s);return 1;
}
