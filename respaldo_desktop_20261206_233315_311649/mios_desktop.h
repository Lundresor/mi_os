/* ARGOS desktop: single-session keyboard launcher, using existing VBE driver.
 * All application dispatch occurs after returning to text mode. */
static void exec_argos_cmd(char *line);
#define DESK_COUNT 9
static const struct {const char *title,*desc,*cmd;uint32_t color;unsigned admin;} desk_apps[DESK_COUNT]={
 {"Archivos","Explorar carpetas","explorer",0xe5ad50,0},
 {"Editor","Editar archivo de texto",0,0x63b5e8,0},
 {"Academic","Buscar publicaciones","academic",0x76c3a9,1},
 {"Biblioteca","Leer PDF locales","library",0xd59470,1},
 {"Navegador","Visor web de texto","browser",0x69bce2,1},
 {"Descargas","Gestor HTTPS","downloads",0xa99bdc,1},
 {"Red","Conectar por DHCP","connect",0x68c99b,1},
 {"Sistema","Informacion del equipo","sysinfo",0x9fb6ce,0},
 {"Terminal","Volver a la consola",0,0x79d69e,0}
};
static unsigned desk_move(unsigned s,int k){
 if(k==9)return (s+1)%DESK_COUNT;
 if(k==259)return s-s%3+(s%3+1)%3;
 if(k==258)return s-s%3+(s%3+2)%3;
 if(k==256)return (s+DESK_COUNT-3)%DESK_COUNT;
 if(k==257)return (s+3)%DESK_COUNT;
 if(k>='1'&&k<='9')return (unsigned)(k-'1');
 return s;
}
static void desk_label(int x,int y,const char *s,unsigned max,uint32_t c){char b[100];unsigned n=0;if(max>=sizeof b)max=sizeof b-1;while(n<max&&s[n]){b[n]=s[n];n++;}b[n]=0;vbe_text(x,y,b,c);}
static void desk_line(int x,int y,int dx,int dy,int n,uint32_t c){for(int i=0;i<n;i++)vbe_rect(x+i*dx,y+i*dy,2,2,c);}
static void desk_icon(unsigned i,int x,int y,uint32_t c){
 uint32_t ink=0x18354a;vbe_rect(x,y,56,56,c);
 switch(i){
 case 0:vbe_rect(x+8,y+16,16,7,ink);vbe_rect(x+8,y+22,40,24,ink);vbe_rect(x+12,y+26,32,16,0xf8d58a);break;
 case 1:vbe_rect(x+13,y+7,30,42,0xffffff);for(int j=0;j<4;j++)vbe_rect(x+18,y+16+j*7,20,2,ink);desk_line(x+26,y+39,1,-1,20,ink);break;
 case 2:for(int j=0;j<15;j++)vbe_rect(x+8+j,y+23-j,40-2*j,2,ink);vbe_rect(x+16,y+26,24,13,ink);vbe_rect(x+46,y+23,2,15,ink);break;
 case 3:for(int j=0;j<3;j++){vbe_rect(x+9+j*13,y+10,10,35,ink);vbe_rect(x+11+j*13,y+15,6,2,0xffffff);}break;
 case 4:vbe_rect(x+7,y+10,42,36,0xffffff);vbe_rect(x+7,y+10,42,8,ink);vbe_rect(x+12,y+24,32,3,ink);vbe_rect(x+12,y+32,23,3,ink);break;
 case 5:vbe_rect(x+25,y+9,6,26,ink);desk_line(x+15,y+27,1,1,12,ink);desk_line(x+39,y+27,-1,1,12,ink);vbe_rect(x+10,y+42,36,5,ink);break;
 case 6:vbe_rect(x+23,y+7,10,10,ink);vbe_rect(x+8,y+39,10,10,ink);vbe_rect(x+38,y+39,10,10,ink);vbe_rect(x+26,y+17,4,15,ink);vbe_rect(x+12,y+29,32,4,ink);vbe_rect(x+12,y+29,4,11,ink);vbe_rect(x+40,y+29,4,11,ink);break;
 case 7:vbe_rect(x+10,y+11,36,30,ink);vbe_rect(x+14,y+15,28,22,0xffffff);vbe_rect(x+25,y+41,6,6,ink);vbe_rect(x+18,y+47,20,3,ink);break;
 case 8:vbe_rect(x+7,y+10,42,36,ink);desk_line(x+14,y+19,1,1,8,0xffffff);desk_line(x+21,y+26,-1,1,8,0xffffff);vbe_rect(x+26,y+34,14,2,0xffffff);break;
 }
}
static void desk_draw(unsigned sel,const char *status,int help){
 for(int y=0;y<VBE_H;y++){unsigned t=(unsigned)y*255/(VBE_H-1);vbe_rect(0,y,VBE_W,1,vbe_rgb(16+t*18/255,31+t*41/255,51+t*48/255));}
 vbe_rect(0,0,VBE_W,48,0x101d30);vbe_text(24,16,"MiOS 2.0 | ARGOS DESKTOP",0xffffff);
 vbe_text(744,16,active_uid?"SESION: USUARIO":"SESION: ADMINISTRADOR",0xc3d6e9);
 vbe_text(48,80,"Bienvenido a ARGOS",0xffffff);desk_label(48,108,account_name(active_uid),32,0xa9c7e7);
 vbe_text(48,140,"Elige una aplicacion con las flechas y pulsa Enter.",0xe5eef9);
 for(unsigned i=0;i<DESK_COUNT;i++){
  int x=48+(int)(i%3)*312,y=184+(int)(i/3)*148;unsigned locked=active_uid&&desk_apps[i].admin;
  vbe_rect(x+4,y+4,304,132,0x132334);vbe_rect(x,y,304,132,i==sel?0x79b8f1:0x42617b);vbe_rect(x+2,y+2,300,128,i==sel?0x294b71:0x203950);
  desk_icon(i,x+16,y+20,locked?0x82909b:desk_apps[i].color);
  vbe_text(x+86,y+22,desk_apps[i].title,0xffffff);desk_label(x+86,y+47,desk_apps[i].desc,25,0xd0deee);
  vbe_text(x+16,y+101,locked?"Solo administrador":i==sel?"Enter: abrir":"Disponible",locked?0xf3c878:0xa9c7e7);
  char num[2]={(char)('1'+i),0};vbe_text(x+280,y+101,num,0xc3d6e9);
 }
 vbe_rect(0,650,VBE_W,70,0x14283d);desk_label(24,661,status,118,0xffffff);
 vbe_text(24,690,ready&&dhcp_bound?"Red: DHCP configurado":"Red: sin DHCP configurado",0xa9c7e7);
 vbe_rect(0,720,VBE_W,48,0x101d30);vbe_text(24,736,"Flechas/Tab: elegir | Enter: abrir | 1-9: elegir | F1: ayuda | Esc/F10: consola",0xffffff);
 if(help){vbe_rect(170,221,692,326,0x101d30);vbe_rect(166,217,692,326,0xf3f7fb);vbe_rect(166,217,692,38,0x294b71);vbe_text(184,228,"ARGOS DESKTOP | AYUDA",0xffffff);
  vbe_text(188,279,"Flechas o Tab: elegir una aplicacion.",0x18354a);vbe_text(188,309,"1-9: seleccionar acceso directo; Enter: abrir.",0x18354a);vbe_text(188,339,"Las aplicaciones actuales se abren en su modo habitual.",0x18354a);vbe_text(188,369,"Cierra la aplicacion para volver al escritorio.",0x18354a);vbe_text(188,399,"Editor: indica una ruta de archivo existente.",0x18354a);vbe_text(188,429,"Esc/F10: regresar a la consola; F1: cerrar esta ayuda.",0x18354a);vbe_text(188,492,"Pulsa una tecla para cerrar la ayuda.",0x18354a);}
}
static int desk_enter(void){if(!vbe_enter())return 0;return 1;}
static void desk_show(unsigned sel,const char *status,int help){desk_draw(sel,status,help);vbe_present();gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);}
static void desk_launch(unsigned sel){
 ui_home();
 if(sel==1){char in[256],path[VFS_MAX_PATH],result[80];if(!ex_input("Ruta de archivo de texto existente:",in,sizeof in))return;if(user_resolve(cwd,in,path)){vga_print("Ruta no permitida. Pulsa una tecla.\n");ex_key();return;}ex_edit(path,result);ui_home();vga_print(result);vga_print("\nPulsa una tecla para volver.\n");ex_key();return;}
 char cmd[32];cpy_k(cmd,desk_apps[sel].cmd,sizeof cmd);exec_argos_cmd(cmd);
 if(sel==6||sel==7){vga_print("\nPulsa una tecla para volver al escritorio.\n");ex_key();}
}
static int desktop_command(const char *line){
 if(str_eq_k(line,"help desktop")){vga_print("desktop: lanzador grafico RGB. Flechas/Tab, Enter, Esc/F10.\n");return 1;}
 if(!str_eq_k(line,"desktop"))return 0;
 unsigned sel=0;const char *status="Escritorio listo. F1 muestra ayuda.";
 if(!desk_enter()){vga_print("[ERROR] Escritorio RGB no disponible. Usa gfxinfo.\n");return 1;}
 for(;;){desk_show(sel,status,0);int k=ex_key();
  if(k==27||k==309||(k==10&&sel==8)){vbe_leave();ui_home();vga_print("[OK] Escritorio cerrado.\n");return 1;}
  if(k==300){desk_show(sel,status,1);ex_key();continue;}
  if(k!=10){unsigned next=desk_move(sel,k);if(next!=sel){sel=next;status="Enter abre la aplicacion seleccionada.";}continue;}
  if(active_uid&&desk_apps[sel].admin){status="Acceso restringido: solo administrador.";continue;}
  vbe_leave();desk_launch(sel);
  if(!desk_enter()){ui_home();vga_print("[AVISO] No se pudo regresar al escritorio.\n");return 1;}
  status="Aplicacion cerrada. Elige otra herramienta.";
 }
}
