/* Read-only view of a dedicated browser window served by Windows on loopback. */
#define HOSTVIEW_W 800u
#define HOSTVIEW_H 600u
#define HOSTVIEW_BYTES (HOSTVIEW_W*HOSTVIEW_H*3u)
static int hostview_frame_ok(const uint8_t *p,unsigned n){
 return n==8u+HOSTVIEW_BYTES&&http_prefix(p,n,"MIOSRGB1");
}
static int hostview_fetch(void){
 return http_fetch("http://10.0.2.2:8223/frame",0)&&http_code==200&&hostview_frame_ok(http_buf+http_body,http_n-http_body);
}
static void hostview_show(void){
 for(;;){
  vga_print("PC:8223 - solicitando imagen del navegador...\n");
  if(!hostview_fetch()){vga_print("[ERROR] Puente no disponible o imagen invalida. Usa hosttest.\n");return;}
  if(!vbe_enter()){vga_print("[ERROR] Modo RGB no disponible.\n");return;}
  vbe_rect(0,0,VBE_W,VBE_H,0x14283d);
  vbe_rect(0,0,VBE_W,40,0x101d30);
  vbe_text(20,12,"MiOS | ARGOS BROWSER - VISTA REMOTA",0xffffff);
  vbe_text(776,12,"SOLO LECTURA",0xc3d6e9);
  vbe_rect(20,46,984,30,0x203950);
  vbe_text(32,53,"PC: 10.0.2.2:8223 | F5/Enter: actualizar | Esc/F10: salir",0xc3d6e9);
  vbe_rect(108,82,808,608,0x42617b);
  const uint8_t *p=http_buf+http_body+8;
  for(unsigned y=0;y<HOSTVIEW_H;y++)for(unsigned x=0;x<HOSTVIEW_W;x++,p+=3)vbe_pixel(112+x,86+y,vbe_rgb(p[0],p[1],p[2]));
  vbe_rect(0,702,VBE_W,66,0x101d30);
  vbe_text(20,711,"F5 / Enter: actualizar | Esc / F10: salir",0xffffff);
  vbe_text(20,735,"Navega en Windows; MiOS muestra la pagina seleccionada.",0xc3d6e9);
  vbe_present();gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);
  int key;do{key=ex_key();}while(key!=27&&key!=309&&key!=304&&key!=10);
  vbe_leave();if(key==27||key==309)break;
 }
 ui_home();
}
static int hostview_command(const char *line){
 if(str_eq_k(line,"help hostview")||str_eq_k(line,"help hosttest")){vga_print("hosttest: HTTP del PC en 10.0.2.2:8223.\nhostview: imagen RGB de navegador del PC, F5 actualiza.\n");return 1;}
 int test=str_eq_k(line,"hosttest"),view=str_eq_k(line,"hostview");if(!test&&!view)return 0;
 if(active_uid){vga_print("Solo administrador.\n");return 1;}
 if(!ready){vga_print("Ejecuta connect primero.\n");return 1;}
 if(test){if(http_fetch("http://10.0.2.2:8223/health",0)&&http_code==200&&http_n-http_body==7&&http_prefix(http_buf+http_body,7,"MIOS OK"))vga_print("[OK] PC 10.0.2.2:8223 - HTTP 200 - MIOS OK\n");else vga_print("[ERROR] No responde el puente de Windows en 8223.\n");return 1;}
 hostview_show();return 1;
}
