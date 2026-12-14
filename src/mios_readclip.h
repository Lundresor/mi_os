/* Save a user-selected visible text page with its source. No remote actions. */
#ifndef MIOS_READCLIP_H
#define MIOS_READCLIP_H
#define RC_CAP 6144u
#define RC_ROWS 21u
static unsigned rc_pack(char *out,unsigned cap,const char *url,const char lines[][80],unsigned rows,unsigned top){
 static const char label[]="Fuente (sin consulta ni fragmento): ";
 static const char note[]="\nFragmento de lectura (CP437):\n\n";
 unsigned n=0,visible=0;if(!cap||!rows||top>=rows||!starts_with_k(url,"https://"))return 0;
#define RC_PUT(c) do{if(n>=cap-1)return 0;out[n++]=(char)(c);}while(0)
 for(unsigned i=0;label[i];i++)RC_PUT(label[i]);
 for(unsigned i=0;url[i]&&url[i]!='?'&&url[i]!='#';i++){unsigned c=(unsigned char)url[i];if(c<33||c>=127)return 0;RC_PUT(c);}
 for(unsigned i=0;note[i];i++)RC_PUT(note[i]);
 for(unsigned y=0;y<RC_ROWS&&y<rows-top;y++){
  for(unsigned j=0;j<79&&lines[top+y][j];j++){unsigned c=(unsigned char)lines[top+y][j];if(c<32||c==127)c=' ';if(c!=' ')visible=1;RC_PUT(c);}
  RC_PUT('\n');
 }
#undef RC_PUT
 if(!visible)return 0;out[n]=0;return n;
}
static int rc_write(const char *base,const char *name,const char *data,unsigned n){
 char path[VFS_MAX_PATH];if(!n||n>=RC_CAP||!name[0]||user_resolve(base,name,path)||vfs_exists(path)||vfs_create_file(path,active_uid,0))return 0;
 if(vfs_write_file(path,(const uint8_t*)data,n,0)){vfs_remove_file(path,active_uid);return 0;}return 1;
}
static const char *rc_save(const char lines[][80],unsigned rows,unsigned top){
 static char data[RC_CAP];char name[VFS_MAX_PATH];
 unsigned n=rc_pack(data,sizeof data,http_final,lines,rows,top);
 if(!n)return "Sin fragmento visible compatible para guardar.";
 ex_screen(" MiOS LITE | GUARDAR FRAGMENTO DE LECTURA");
 ex_text(2,0,80,"Guarda las lineas de la pantalla actual (hasta 21).",ui_attr);
 ex_text(4,0,80,"Incluye fuente HTTPS sin consulta ni fragmento; texto CP437.",ui_attr);
 ex_text(6,0,80,"Archivo nuevo en la ruta indicada. No sobrescribe archivos.",ui_attr);
 ex_text(8,0,80,"Directorio actual:",ui_attr);ex_text(9,0,80,cwd,ui_attr);
 const char *msg="Guardado cancelado.";
 if(ex_input("Nombre o ruta del archivo nuevo (Esc cancela):",name,sizeof name)){
  msg=rc_write(cwd,name,data,n)?"Fragmento guardado. Ejecuta sync al salir.":"No se pudo guardar: ruta, permisos, archivo existente o espacio.";
 }
 for(unsigned i=0;i<sizeof data;i++)((volatile char*)data)[i]=0;
 return msg;
}
static unsigned rc_test(void){unsigned pass=0;char b[512];char lines[24][80]={{0}};unsigned n;
#define RCT(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
 RCT("Imagen SVG y JPG omitidas",rl_media("/a.svg")&&rl_media("/a.JPG?x=1"));
 RCT("Namespace de archivo omitido",rl_media("/wiki/Archivo%3AImagen")&&rl_media("/wiki/File:Photo"));
 RCT("Extension codificada omitida",rl_media("/a%2ePNG"));
 RCT("Articulo y consulta admitidos",!rl_media("/wiki/Sistema_operativo")&&!rl_media("/article?x=.svg"));
 RCT("PDF no se oculta por extension",!rl_media("/paper.pdf"));
 cpy_k(lines[0],"UNO",80);cpy_k(lines[1],"DOS",80);cpy_k(lines[22],"FUERA",80);
 n=rc_pack(b,sizeof b,"https://example.org/a?private=1#x",lines,24,0);
 RCT("Fuente sin consulta ni fragmento",n&&starts_with_k(b,"Fuente (sin consulta ni fragmento): https://example.org/a\n"));
 {unsigned seen=0,other=0;for(unsigned i=0;i<n;i++){if(starts_with_k(b+i,"UNO\nDOS\n"))seen=1;if(starts_with_k(b+i,"FUERA"))other=1;}RCT("Solo 21 lineas visibles",n&&seen&&!other);}
 RCT("Limite de salida",!rc_pack(b,8,"https://example.org/a",lines,24,0));
 RCT("Seleccion vacia o invalida",!rc_pack(b,sizeof b,"https://example.org/a",lines,24,3+20)&&!rc_pack(b,sizeof b,"https://example.org/a",lines,1,1));
 RCT("HTTP rechazado",!rc_pack(b,sizeof b,"http://example.org/a",lines,24,0));
#undef RCT
 info_field("Fragmentos lectura: ",pass,"/10");return pass;
}
#endif
