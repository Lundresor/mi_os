/* ARGOS desktop: single-session keyboard launcher, using existing VBE driver.
 * All application dispatch occurs after returning to text mode. */
static void exec_argos_cmd(char *line);
static uint32_t desk_vga_rgb(unsigned i){static const uint32_t p[]={0x000000,0x0000aa,0x00aa00,0x00aaaa,0xaa0000,0xaa00aa,0xaa5500,0xaaaaaa,0x555555,0x5555ff,0x55ff55,0x55ffff,0xff5555,0xff55ff,0xffff55,0xffffff};return p[i&15];}
static uint32_t desk_accent(void){switch(ui_attr&15){case 2:case 10:return 0x226342;case 4:case 12:return 0x873b3b;case 5:case 13:return 0x75458a;case 6:case 14:return 0x79521c;case 3:case 11:return 0x216777;default:return 0x315b98;}}
#define DESK_COUNT 9
static const struct {const char *title,*desc,*cmd;uint32_t color;unsigned admin;} desk_apps[DESK_COUNT]={
 {"Archivos","Explorar carpetas","explorer",0xe5ad50,0},
 {"Editor","Editar archivo de texto",0,0x63b5e8,0},
 {"Academic","Buscar publicaciones","academic",0x76c3a9,1},
 {"Biblioteca","Leer PDF locales","library",0xd59470,1},
 {"Navegador","Visor web de texto","browser",0x69bce2,1},
 {"Descargas","Gestor HTTPS","downloads",0xa99bdc,1},
 {"Red","Conectar por DHCP","connect",0x68c99b,1},
 {"Configuracion","Ajustes del sistema","gsettings",0x9fb6ce,0},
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
/* Fase 14.2: escritorio, menu Inicio y barra de tareas. No cambia VFS ni PDF. */
#define DESK_START_COUNT (DESK_COUNT+1u)
#define DESK_BAR_COUNT 4u
static const unsigned desk_bar_apps[DESK_BAR_COUNT]={DESK_COUNT,0,3,8};
enum {DESK_GRID,DESK_START,DESK_BAR,DESK_HELP};
enum {DESK_NONE=-1,DESK_EXIT=-2};
typedef struct {unsigned sel,menu,bar,focus,previous;} desk_state_t;
static int desk_locked(unsigned app){return active_uid && (app==DESK_COUNT || (app<DESK_COUNT && desk_apps[app].admin));}
static unsigned desk_cycle(unsigned n,unsigned size,int back){return (n+size+(back?-1:1))%size;}
/* Event handler is independent of drawing. Return only a requested action. */
static int desk_event(desk_state_t *s,int k){
 if(k==309)return DESK_EXIT;
 if(s->focus==DESK_HELP){if(k==27||k==300||k==10)s->focus=s->previous;return DESK_NONE;}
 if(k==300){s->previous=s->focus;s->focus=DESK_HELP;return DESK_NONE;}
 if(k==301){if(s->focus==DESK_START)s->focus=DESK_GRID;else{s->menu=s->sel;s->focus=DESK_START;}return DESK_NONE;}
 if(k==302){s->focus=s->focus==DESK_BAR?DESK_GRID:DESK_BAR;return DESK_NONE;}
 if(k==27){if(s->focus==DESK_GRID)return DESK_EXIT;s->focus=DESK_GRID;return DESK_NONE;}
 if(s->focus==DESK_START){
  if(k==256)s->menu=desk_cycle(s->menu,DESK_START_COUNT,1);
  else if(k==257||k==9)s->menu=desk_cycle(s->menu,DESK_START_COUNT,0);
  else if(k==260)s->menu=0;else if(k==261)s->menu=DESK_START_COUNT-1;
  else if(k==10)return (int)s->menu;
  else if(k>='1'&&k<='9')s->menu=(unsigned)(k-'1');
  return DESK_NONE;
 }
 if(s->focus==DESK_BAR){
  if(k==258)s->bar=desk_cycle(s->bar,DESK_BAR_COUNT,1);
  else if(k==259||k==9)s->bar=desk_cycle(s->bar,DESK_BAR_COUNT,0);
  else if(k==10){if(!s->bar){s->menu=s->sel;s->focus=DESK_START;}else return (int)desk_bar_apps[s->bar];}
  return DESK_NONE;
 }
 if(k==10)return (int)s->sel;
 s->sel=desk_move(s->sel,k);return DESK_NONE;
}
static void desk_two(char *p,unsigned n){p[0]=(char)('0'+n/10%10);p[1]=(char)('0'+n%10);}
/* info_clock samples CMOS consistently. Zero means unavailable. */
static int desk_clock_format(uint32_t now,char *time,char *date){
 if(!now){cpy_k(time,"--:--",6);cpy_k(date,"--/--/----",11);return 0;}
 unsigned s=now-1,days=s/86400u,y=0,m=0;
 static const unsigned md[]={31,28,31,30,31,30,31,31,30,31,30,31};
 while(y<100&&days>=365u+(y%4==0)){days-=365u+(y%4==0);y++;}
 if(y==100){cpy_k(time,"--:--",6);cpy_k(date,"--/--/----",11);return 0;}
 while(m<11&&days>=md[m]+(m==1&&y%4==0)){days-=md[m]+(m==1&&y%4==0);m++;}
 cpy_k(time,"00:00",6);desk_two(time,s/3600u%24);desk_two(time+3,s/60u%60);
 cpy_k(date,"00/00/2000",11);desk_two(date,days+1);desk_two(date+3,m+1);desk_two(date+8,y);return 1;
}
static void desk_clock_draw(uint32_t minute){char t[6],d[11];desk_clock_format(minute,t,d);vbe_rect(884,716,140,52,0x101d30);vbe_text(924,722,t,0xffffff);vbe_text(904,743,d,0xc3d6e9);}
static void desk_draw(const desk_state_t *s,const char *status,uint32_t now){
 for(int y=0;y<VBE_H;y++){unsigned t=(unsigned)y*255/(VBE_H-1);vbe_rect(0,y,VBE_W,1,vbe_rgb(16+t*18/255,31+t*41/255,51+t*48/255));}
 vbe_rect(0,0,VBE_W,48,0x101d30);vbe_text(24,16,"MiOS 2.0 | ARGOS DESKTOP",0xffffff);
 vbe_text(744,16,active_uid?"SESION: USUARIO":"SESION: ADMINISTRADOR",0xc3d6e9);
 vbe_text(48,68,"Bienvenido a ARGOS",0xffffff);desk_label(48,91,account_name(active_uid),32,0xa9c7e7);
 vbe_text(48,119,"F2: Inicio | F3: barra de tareas | F1: ayuda",0xe5eef9);
 for(unsigned i=0;i<DESK_COUNT;i++){
  int x=48+(int)(i%3)*312,y=150+(int)(i/3)*150;unsigned locked=desk_locked(i),selected=s->focus==DESK_GRID&&i==s->sel;
  vbe_rect(x+4,y+4,304,132,0x132334);vbe_rect(x,y,304,132,selected?0x79b8f1:0x42617b);vbe_rect(x+2,y+2,300,128,selected?desk_accent():0x203950);
  desk_icon(i,x+16,y+20,locked?0x82909b:desk_apps[i].color);
  vbe_text(x+86,y+22,desk_apps[i].title,0xffffff);desk_label(x+86,y+47,desk_apps[i].desc,25,0xd0deee);
  vbe_text(x+16,y+101,locked?"Solo administrador":selected?"Enter: abrir":"Disponible",locked?0xf3c878:0xa9c7e7);
  char num[2]={(char)('1'+i),0};vbe_text(x+280,y+101,num,0xc3d6e9);
 }
 vbe_rect(0,610,VBE_W,106,0x14283d);desk_label(24,621,status,118,0xffffff);
 vbe_text(24,647,ready&&dhcp_bound?"Red: DHCP configurado":"Red: sin DHCP configurado",0xa9c7e7);
 vbe_text(24,679,"Flechas/Tab: elegir | Enter: abrir | F2: Inicio | F3: barra | Esc/F10: consola",0xd0deee);
 vbe_rect(0,716,VBE_W,52,0x101d30);
 static const char *labels[]={"Inicio","Archivos","Biblioteca","Terminal"};
 for(unsigned i=0;i<DESK_BAR_COUNT;i++){
  int x=12+(int)i*140;int focus=(s->focus==DESK_BAR&&s->bar==i)||(i==0&&s->focus==DESK_START);
  vbe_rect(x,724,132,36,focus?0x79b8f1:0x42617b);vbe_rect(x+2,726,128,32,focus?desk_accent():0x203950);
  if(!i){for(int j=0;j<2;j++)for(int k=0;k<2;k++)vbe_rect(x+12+j*8,734+k*8,6,6,0xffffff);}
  desk_label(x+36,735,labels[i],12,i&&desk_locked(desk_bar_apps[i])?0xf3c878:0xffffff);
 }
 vbe_text(590,735,"ARGOS | Teclado",0xc3d6e9);desk_clock_draw(now);
 if(s->focus==DESK_START){
  int x=12,y=246;vbe_rect(x+5,y+5,392,462,0x0c1727);vbe_rect(x,y,392,462,0x79b8f1);vbe_rect(x+2,y+2,388,458,0x172a40);
  vbe_rect(x+2,y+2,388,46,0x294b71);vbe_text(x+16,y+17,"MiOS | Aplicaciones",0xffffff);
  for(unsigned i=0;i<DESK_START_COUNT;i++){
   int yy=y+53+(int)i*36;int locked=desk_locked(i);
   vbe_rect(x+8,yy,376,33,i==s->menu?desk_accent():0x203950);
   vbe_rect(x+17,yy+9,16,16,locked?0x82909b:i==DESK_COUNT?0xe39883:desk_apps[i].color);
   vbe_text(x+44,yy+9,i==DESK_COUNT?"Apagar sistema":desk_apps[i].title,locked?0xf3c878:0xffffff);
   if(locked)vbe_text(x+264,yy+9,"Restringido",0xf3c878);
  }
  vbe_text(x+16,y+429,"Arr/Ab: elegir | Enter | Esc: cerrar",0xc3d6e9);
 }
 if(s->focus==DESK_HELP){
  vbe_rect(167,210,690,352,0x0c1727);vbe_rect(162,205,690,352,0xf3f7fb);vbe_rect(162,205,690,40,0x294b71);vbe_text(181,217,"ARGOS DESKTOP | AYUDA",0xffffff);
  vbe_text(182,265,"F2: abre/cierra Inicio. F3: enfoca la barra de tareas.",0x18354a);
  vbe_text(182,297,"Flechas o Tab: elegir. Enter: abrir. 1-9: seleccionar.",0x18354a);
  vbe_text(182,329,"En Inicio: Inicio/Fin del teclado seleccionan extremos.",0x18354a);
  vbe_text(182,361,"Las aplicaciones conservan sus modos de trabajo.",0x18354a);
  vbe_text(182,393,"Esc: cerrar menu o volver a consola. F10: consola.",0x18354a);
  vbe_text(182,425,"Reloj RTC: hora y fecha de la maquina virtual.",0x18354a);
  vbe_text(182,457,"Apagar: solo administrador, previa confirmacion.",0x18354a);
  vbe_text(182,513,"F1 / Esc / Enter: cerrar ayuda.",0x18354a);
 }
}
static int desk_enter(void){return vbe_enter();}
static void desk_show(const desk_state_t *s,const char *status,uint32_t now){desk_draw(s,status,now);vbe_present();gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);}
/* The keyboard driver blocks while no data is available. Poll its status first
 * so the RTC display can update even when nobody presses a key. */
static int desk_wait(uint32_t *last){
 unsigned ticks=0;
 for(;;){if(inb(0x64)&1){int k=teclado_leer();if(k)return k;}
  if(++ticks==4096){ticks=0;uint32_t now=info_clock();if((now?((now-1)/60+1):0)!=(*last?((*last-1)/60+1):0)){*last=now;desk_clock_draw(now);vbe_present();}}
  __asm__ volatile("pause");
 }
}
#include "mios_gui_files.h"
#include "mios_gui_config.h"
static void desk_launch(unsigned sel){
 ui_home();
 if(sel<=1){gui_run(sel);return;}
 if(sel==7){cfg_run();return;}
 char cmd[32];cpy_k(cmd,desk_apps[sel].cmd,sizeof cmd);exec_argos_cmd(cmd);
 if(sel==6||sel==7){vga_print("\nPulsa una tecla para volver al escritorio.\n");ex_key();}
}
static int desktop_command(const char *line){
 if(str_eq_k(line,"help desktop")){vga_print("desktop: RGB. F2 Inicio, F3 barra, F1 ayuda, flechas/Tab, Enter, Esc/F10.\n");return 1;}
 if(str_eq_k(line,"gsettings")){cfg_run();return 1;}
 if(str_eq_k(line,"help gsettings")){vga_print("gsettings: centro de configuracion RGB; flechas, Enter, Esc.\n");return 1;}
 if(str_eq_k(line,"gexplorer")){gui_run(0);return 1;}
 if(str_eq_k(line,"gedit")){gui_run(1);return 1;}
 if(str_eq_k(line,"help gexplorer")||str_eq_k(line,"help gedit")){vga_print("gexplorer: archivos RGB; gedit: editor RGB. F1 ayuda en archivos, F9 guarda, F10 sale.\n");return 1;}
 if(!str_eq_k(line,"desktop"))return 0;
 desk_state_t s={0,0,0,DESK_GRID,DESK_GRID};const char *status="Escritorio listo. F1 muestra ayuda.";
 if(!desk_enter()){vga_print("[ERROR] Escritorio RGB no disponible. Usa gfxinfo.\n");return 1;}
 for(;;){uint32_t now=info_clock();desk_show(&s,status,now);int k=desk_wait(&now),action=desk_event(&s,k);
  if(action==DESK_EXIT||action==8){vbe_leave();ui_home();vga_print("[OK] Escritorio cerrado.\n");return 1;}
  if(action==DESK_NONE)continue;
  if(desk_locked((unsigned)action)){status="Acceso restringido: solo administrador.";continue;}
  vbe_leave();
  if(action==DESK_COUNT){ui_home();vga_print("Apagar MiOS? S confirma, cualquier otra tecla cancela.\n");int a=ex_key();if(a=='s'||a=='S'){char cmd[]="shutdown";exec_argos_cmd(cmd);vga_print("\nPulsa una tecla para regresar.\n");ex_key();}}
  else desk_launch((unsigned)action);
  if(!desk_enter()){ui_home();vga_print("[AVISO] No se pudo regresar al escritorio.\n");return 1;}
  s.focus=DESK_GRID;if(action<DESK_COUNT)s.sel=(unsigned)action;status="Aplicacion cerrada. Elige otra herramienta.";
 }
}
