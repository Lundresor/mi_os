/* Educational administrator authentication; separate reserved sector. */
static uint32_t auth_rotr(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static void auth_sha(const uint8_t *p,unsigned n,uint8_t *out){
 static const uint32_t K[64]={
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 uint32_t H[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19},w[64]; uint8_t b[64]={0};
 for(unsigned i=0;i<n;i++)b[i]=p[i];b[n]=128;b[62]=(n*8)>>8;b[63]=n*8;
 for(int i=0;i<16;i++)w[i]=((uint32_t)b[4*i]<<24)|((uint32_t)b[4*i+1]<<16)|((uint32_t)b[4*i+2]<<8)|b[4*i+3];
 for(int i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];w[i]=w[i-16]+(auth_rotr(x,7)^auth_rotr(x,18)^(x>>3))+w[i-7]+(auth_rotr(y,17)^auth_rotr(y,19)^(y>>10));}
 uint32_t a=H[0],c=H[2],d=H[3],e=H[4],f=H[5],g=H[6],h=H[7],bb=H[1];
 for(int i=0;i<64;i++){uint32_t t=h+(auth_rotr(e,6)^auth_rotr(e,11)^auth_rotr(e,25))+((e&f)^(~e&g))+K[i]+w[i];uint32_t u=(auth_rotr(a,2)^auth_rotr(a,13)^auth_rotr(a,22))+((a&bb)^(a&c)^(bb&c));h=g;g=f;f=e;e=d+t;d=c;c=bb;bb=a;a=t+u;}
 uint32_t v[8]={a,bb,c,d,e,f,g,h};for(int i=0;i<8;i++){uint32_t x=H[i]+v[i];for(int j=0;j<4;j++)out[i*4+j]=x>>(24-8*j);}
}
static void auth_digest(const char *pw,const uint8_t *salt,uint8_t *out){uint8_t b[48];unsigned n=k_strlen(pw);for(int i=0;i<16;i++)b[i]=salt[i];for(unsigned i=0;i<n;i++)b[16+i]=pw[i];auth_sha(b,16+n,out);for(int r=0;r<20000;r++){for(int i=0;i<32;i++)b[16+i]=out[i];auth_sha(b,48,out);}}
static void auth_wipe(char *p,unsigned n){volatile char *q=p;while(n--)*q++=0;}
static void auth_input(char *p,int secret){int n=0;for(;;){int k=teclado_leer();if(k==10){p[n]=0;vga_putc(10);return;}if(k==8&&n){n--;p[n]=0;if(vga_col>0)vga_col--;else if(vga_row>0){vga_row--;vga_col=79;}VGA_MEM[(vga_row*80+vga_col)*2]=' ';console_cursor(vga_row*80+vga_col);}else if(k>=32&&k<=126&&n<32){p[n++]=k;vga_putc(secret?'*':k);console_cursor(vga_row*80+vga_col);}}}
static union {uint16_t w[256];uint32_t d[128];uint8_t b[512];} auth_rec;
static int auth_load(void){if(ata_probe()!=1||!store_io(6144,auth_rec.w,0))return -1;if(store_blank(auth_rec.w))return 0;return auth_rec.d[0]==0x3141554d && auth_rec.d[13]==store_hash(auth_rec.b,52)?1:-1;}
static int auth_setup(void){char p[33]={0},q[33]={0};vga_print("Configuracion inicial. Usuario: Andres\nNueva contrasena (8-32 caracteres): ");auth_input(p,1);vga_print("Confirmar: ");auth_input(q,1);if(k_strlen(p)<8||!str_eq_k(p,q)){vga_print("Contrasenas invalidas o distintas.\n");auth_wipe(p,33);auth_wipe(q,33);return 0;}if(auth_load()!=0){auth_wipe(p,33);auth_wipe(q,33);return -1;}auth_rec.d[0]=0x3141554d;for(int i=0;i<4;i++){uint32_t lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));auth_rec.d[i+1]=lo^hi^(uint32_t)i*0x9e3779b9u;}auth_digest(p,auth_rec.b+4,auth_rec.b+20);auth_wipe(p,33);auth_wipe(q,33);auth_rec.d[13]=store_hash(auth_rec.b,52);if(!store_io(6144,auth_rec.w,1)||auth_load()!=1)return -1;vga_print("[OK] Administrador configurado.\n");return 1;}

/* Additional accounts: one sector per slot, legacy administrator untouched. */
typedef union {uint16_t w[256]; uint32_t d[128]; uint8_t b[512];} user_record;
static user_record accounts[16];
static int active_uid=0, accounts_ok=0;
static char *account_name(int i){return i?(char*)accounts[i].b+52:"Andres";}
static int valid_name(const char *s){unsigned n=k_strlen(s);if(!n||n>20)return 0;for(unsigned i=0;i<n;i++){char c=s[i];if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(i&&c>='0'&&c<='9')||(i&&c=='_')))return 0;}return 1;}
static int account_find(const char *s){if(str_eq_k(s,"Andres"))return 0;for(int i=1;i<16;i++)if(accounts[i].d[0]==0x3255414d&&str_eq_k(s,account_name(i)))return i;return -1;}
static void home_path(const char *name,char *p){cpy_k(p,"/home/",256);cpy_k(p+6,name,250);}
static int account_load(void){if(ata_probe()!=1)return 0;for(int i=1;i<16;i++)for(int j=0;j<512;j++)accounts[i].b[j]=0;for(int i=1;i<16;i++){user_record *r=&accounts[i];if(!store_io(6144+i,r->w,0))return 0;if(store_blank(r->w))continue;if(r->d[0]!=0x3255414d||r->b[72]!=0||!valid_name((char*)r->b+52)||r->d[19]!=store_hash(r->b,76)||account_find(account_name(i))!=i)return 0;}return 1;}
static int account_save(int i,user_record *r){user_record check;if(ata_probe()!=1||!store_io(6144+i,r->w,1)||!store_io(6144+i,check.w,0))return 0;for(int j=0;j<512;j++)if(check.b[j]!=r->b[j])return 0;if(i)accounts[i]=check;else for(int j=0;j<512;j++)auth_rec.b[j]=check.b[j];return 1;}
static int verify_pw(int i,const char *p){uint8_t h[32],*b=i?accounts[i].b:auth_rec.b;auth_digest(p,b+4,h);unsigned diff=0;for(int j=0;j<32;j++)diff|=h[j]^b[20+j];return !diff;}
static int new_password(user_record *r){char p[33]={0},q[33]={0};vga_print("Nueva contrasena (8-32 caracteres): ");auth_input(p,1);vga_print("Confirmar: ");auth_input(q,1);int ok=k_strlen(p)>=8&&str_eq_k(p,q);if(ok){for(int j=0;j<4;j++){uint32_t lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));r->d[j+1]=lo^hi^(uint32_t)j*0x9e3779b9u;}auth_digest(p,r->b+4,r->b+20);}auth_wipe(p,33);auth_wipe(q,33);if(!ok)vga_print("Contrasenas invalidas o distintas.\n");return ok;}
/* Login uses fixed VGA coordinates; normal password changes retain their prompts. */
static int login_panel;
static void login_text(int row,int col,const char *s,unsigned char attr){while(*s&&col<80){VGA_MEM[(row*80+col)*2]=(unsigned char)*s++;VGA_MEM[(row*80+col)*2+1]=attr;col++;}}
static void login_fill(int row,int col,int width,unsigned char attr){for(int j=0;j<width;j++){VGA_MEM[(row*80+col+j)*2]=' ';VGA_MEM[(row*80+col+j)*2+1]=attr;}}
static void login_field(int row){vga_row=row;vga_col=30;vga_attr=0x1f;console_cursor(row*80+30);}
/* ARGOS emblem: 23x20 virtual dots on 23x10 existing VGA text cells.
 * CP437 0xDF displays the upper half of a character. Its background
 * displays the lower half. Colors 5 and 3 are standard VGA, no palette changes. */
static void login_argos_mark(void){
    static const char dots[20][24]={
        "...........P...........",
        "..........PPP..........",
        "..........PPP..........",
        ".........PPPPP.........",
        ".........PPPPP.........",
        "........PPP.PPP........",
        "........PP.C.PP........",
        ".......PPP.C.PPP.......",
        ".......PP.CCC.PP.......",
        "......PPP.CCCC.PPP.....",
        ".....PPP.CC.CC.PPP.....",
        ".....PP.CCC.CCC.PP.....",
        "....PPP.CC.P.CC.PPP....",
        "....PP.CCC.PP.CC.PP....",
        "...PPP.CC.........PPP..",
        "..PPP.CC.PPPPPPPP.PPP..",
        "..PPP.CC.PPPPPPPPPPPP..",
        ".PPP.CCC.......PPP.PPP.",
        ".PPP.CCCCCCCCCC.PPPPPP.",
        "PPP.CCCCCCCCCCCC.PPPPPP",
    };
    for(int y=0;y<10;y++)for(int x=0;x<23;x++){
        char a=dots[y*2][x],b=dots[y*2+1][x];
        unsigned char top=a=='P'?5:a=='C'?3:0;
        unsigned char bottom=b=='P'?5:b=='C'?3:0;
        unsigned pos=((y+1)*80+x+28)*2;
        VGA_MEM[pos]=top==bottom?(top?0xdb:' '):0xdf;
        VGA_MEM[pos+1]=(unsigned char)(top|(bottom<<4));
    }
}
static void login_draw(int failed){
    vga_clear_screen(0x0f);
    login_fill(0,0,80,0x1f);login_text(0,2,"MiOS LITE | ARGOS",0x1f);login_text(0,57,"ACCESO AL SISTEMA",0x1f);
    login_argos_mark();
    login_text(11,31,"MiOS LITE | ARGOS",0x0b);
    for(int y=12;y<=20;y++)login_fill(y,8,64,0x17);
    for(int y=12;y<=20;y++){
        char l[2]={(char)(y==12?218:y==20?192:179),0};
        char r[2]={(char)(y==12?191:y==20?217:179),0};
        login_text(y,8,l,0x1b);login_text(y,71,r,0x1b);
    }
    for(int x=9;x<71;x++){login_text(12,x,"\xc4",0x1b);login_text(20,x,"\xc4",0x1b);}
    login_text(12,32," INICIAR SESION ",0x1f);
    login_text(14,14,"Usuario",0x1f);login_fill(14,29,34,0x1f);
    login_text(16,14,"Contrasena",0x17);login_fill(16,29,34,0x1f);
    login_text(18,14,failed?"Acceso no autorizado. Intenta nuevamente.":"Enter: confirmar cada campo",failed?0x1e:0x17);
    login_text(19,14,"La contrasena permanece oculta.",0x17);
    login_text(21,8,store_ready?(store_slot>=0||store_legacy?"[OK] Archivos recuperados":"[OK] Disco disponible"):"[AVISO] Almacenamiento no disponible",store_ready?0x0a:0x0e);
    if(!accounts_ok)login_text(22,8,"[AVISO] Cuentas adicionales bloqueadas",0x0e);
    login_text(23,8,"Internet nativo tras iniciar sesion (administrador).",0x07);
    login_fill(24,0,80,0x1f);login_text(24,2,"MiOS Lite | VGA texto 80x25 | Sin espera artificial",0x1f);
    login_field(14);
}
static int session_activate(int i){
    char path[256]="/";if(i<0||i>=16)return 0;
    if(i){home_path(account_name(i),path);if(!vfs_is_dir(path)){if(!login_panel)vga_print("Directorio personal no disponible.\n");return 0;}}
    vga_clear_screen(0x0F);active_uid=i;vfs_actor(i);history_count=0;con_reset();cpy_k(cwd,path,256);ui_load();return 1;
}
static int session_open(int i){char p[33]={0};if(login_panel){login_text(14,14,"Usuario",0x17);login_text(16,14,"Contrasena",0x1f);login_field(16);}else vga_print("Contrasena: ");auth_input(p,1);int ok=i>=0&&verify_pw(i,p);auth_wipe(p,33);if(!ok){if(!login_panel)vga_print("Credenciales incorrectas.\n");return 0;}return session_activate(i);}
static void auth_gate(void){int r=auth_load();while(r==0)r=auth_setup();if(r<0){vga_print("[ERROR] Registro de usuario ilegible. Acceso bloqueado.\n");for(;;)__asm__ volatile("hlt");}accounts_ok=account_load();if(!accounts_ok)vga_print("[ERROR] Cuentas adicionales bloqueadas.\n");int failed=0;for(;;){char u[33]={0};login_draw(failed);auth_input(u,0);int i=account_find(u);if(!accounts_ok&&i!=0)i=-1;login_panel=1;int ok=session_open(i);login_panel=0;auth_wipe(u,33);if(ok)return;failed=1;}}
static int user_resolve(const char *base,const char *input,char *out){if(vfs_resolve_path(base,input,out))return -1;if(!active_uid)return 0;char home[256];home_path(account_name(active_uid),home);unsigned n=k_strlen(home);return starts_with_k(out,home)&&(out[n]==0||out[n]=='/')?0:-1;}
const char *vfs_owner_name(unsigned uid){return uid==0?"Andres":uid<16&&accounts[uid].d[0]?account_name(uid):"(sin cuenta)";}
static int user_command(char *line){
 if(str_eq_k(line,"id")||str_eq_k(line,"groups")){if(str_eq_k(line,"id")){char id[3]={0};if(active_uid>=10){id[0]='1';id[1]='0'+active_uid-10;}else id[0]='0'+active_uid;vga_print("UID: ");vga_print(id);vga_print(" ");}vga_print(account_name(active_uid));vga_print(active_uid?" grupo: usuarios\n":" grupo: administradores\n");return 1;}
 if(starts_with_k(line,"chmod ")||starts_with_k(line,"chown ")){int own=line[2]=='o';char *a=line+6;while(*a==' ')a++;char *b=a;while(*b&&*b!=' ')b++;if(!*b)goto invalid;*b++=0;while(*b==' ')b++;char path[256];if(!*b||user_resolve(cwd,b,path))goto denied;if(own){int u=account_find(a);if(active_uid||u<0||vfs_chown(path,u))goto denied;}else{if(k_strlen(a)!=3)goto invalid;unsigned m=0;for(int j=0;j<3;j++){if(a[j]<'0'||a[j]>'7')goto invalid;m=m*8+a[j]-'0';}if(vfs_chmod(path,m))goto denied;}vga_print("[OK] Permisos o propietario actualizados. Usa sync.\n");return 1;}
 if(str_eq_k(line,"ls -l")||starts_with_k(line,"ls -l ")){char *a=line+5;while(*a==' ')a++;char path[256];if(user_resolve(cwd,*a?a:cwd,path)||vfs_long(path))goto denied;return 1;}

 if(str_eq_k(line,"whoami")){vga_print(account_name(active_uid));vga_print(active_uid?" (usuario)\n":" (administrador)\n");return 1;}
 if(str_eq_k(line,"logout")){history_count=0;vga_clear_screen(0x0F);con_reset();auth_gate();return 1;}
 if(starts_with_k(line,"login ")){int i=account_find(line+6);if(!accounts_ok&&i!=0)i=-1;session_open(i);return 1;}
 if(str_eq_k(line,"users")){if(active_uid||!accounts_ok)goto denied;for(int i=0;i<16;i++)if(!i||accounts[i].d[0]){vga_print(account_name(i));vga_print(i?" (usuario)\n":" (administrador)\n");}return 1;}
 if(starts_with_k(line,"adduser ")){if(active_uid||!accounts_ok)goto denied;char *name=line+8;char path[256];if(!valid_name(name)||account_find(name)>=0)goto invalid;home_path(name,path);if(vfs_exists(path))goto invalid;int i=1;while(i<16&&(accounts[i].d[0]||vfs_uid_used(i)))i++;if(i==16){vga_print("Limite de cuentas.\n");return 1;}user_record r={0};r.d[0]=0x3255414d;cpy_k((char*)r.b+52,name,21);if(!new_password(&r))return 1;r.d[19]=store_hash(r.b,76);if(!vfs_exists("/home")&&vfs_mkdir("/home",0,0))goto invalid;if(vfs_mkdir(path,i,0))goto invalid;uint32_t oldgen=store_gen;store_save();if(store_gen==oldgen){vga_print("Cuenta no creada; revise el guardado.\n");return 1;}if(!account_save(i,&r)){accounts_ok=0;vga_print("Error guardando cuenta.\n");return 1;}vga_print("[OK] Usuario creado.\n");return 1;}
 if(starts_with_k(line,"deluser ")){if(active_uid||!accounts_ok)goto denied;int i=account_find(line+8);if(i<=0)goto invalid;user_record r={0};if(!account_save(i,&r)){accounts_ok=0;goto invalid;}vga_print("[OK] Cuenta eliminada; carpeta conservada.\n");return 1;}
 if(str_eq_k(line,"passwd")||starts_with_k(line,"passwd ")){int i=line[6]?account_find(line+7):active_uid;if(i<0||(active_uid&&i!=active_uid)||(!accounts_ok&&i))goto denied;char p[33]={0};vga_print("Contrasena actual de la sesion: ");auth_input(p,1);int ok=verify_pw(active_uid,p);auth_wipe(p,33);if(!ok)goto denied;user_record r={0};if(i)r=accounts[i];else for(int j=0;j<512;j++)r.b[j]=auth_rec.b[j];if(!new_password(&r))return 1;if(i)r.d[19]=store_hash(r.b,76);else r.d[13]=store_hash(r.b,52);if(!account_save(i,&r)){accounts_ok=0;goto invalid;}vga_print("[OK] Contrasena actualizada.\n");return 1;}
 if(active_uid&&(str_eq_k(line,"diskread")||str_eq_k(line,"disktest")||str_eq_k(line,"memtest")))goto denied;
 return 0;
denied:vga_print("Acceso denegado.\n");return 1;
invalid:vga_print("Error: cuenta, directorio o disco invalido.\n");return 1;
}
