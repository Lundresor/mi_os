/* Phase 5: read-only information; power operations require administrator. */
static void info_num(uint32_t n){char b[11];int i=0;do{b[i++]='0'+n%10;n/=10;}while(n);while(i)vga_putc(b[--i]);}
static void info_field(const char *s,uint32_t n,const char *unit){vga_print(s);info_num(n);vga_print(unit);vga_putc('\n');}
static void info_cpuid(unsigned leaf,unsigned *a,unsigned *b,unsigned *c,unsigned *d){__asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(leaf),"c"(0));}
static void info_cpu(void){unsigned a,b,c,d;char vendor[13];info_cpuid(0,&a,&b,&c,&d);unsigned words[]={b,d,c};for(int i=0;i<12;i++)vendor[i]=(char)(words[i/4]>>(8*(i%4)));vendor[12]=0;vga_print("CPU: ");vga_print(vendor);vga_putc('\n');info_cpuid(0x80000000,&a,&b,&c,&d);if(a>=0x80000004){char brand[49];for(unsigned i=0;i<3;i++){unsigned w[4];info_cpuid(0x80000002+i,w,w+1,w+2,w+3);for(int j=0;j<16;j++)brand[i*16+j]=(char)(w[j/4]>>(8*(j%4)));}brand[48]=0;vga_print(brand);vga_putc('\n');}}
static void info_mem(void){if(!hw_ram_total_kb&&!hw_mmap_regions){vga_print("RAM: no informada por Multiboot\n");return;}info_field("Limite RAM superior: ",hw_ram_total_kb," KiB");info_field("RAM util segun mapa: ",hw_mmap_usable_kb," KiB");}
static void info_df(void){unsigned used=0,bytes=0;const vfs_node_t *n=(const vfs_node_t*)vfs_snapshot();for(int i=0;i<VFS_MAX_NODES;i++)if(n[i].used){used++;if(n[i].type==NODE_FILE)bytes+=n[i].size;}info_field("Maximo por archivo: ",VFS_MAX_DATA," bytes");info_field("Nodos usados: ",used," / 128");info_field("Nodos libres: ",VFS_MAX_NODES-used,"");info_field("Bytes de archivos: ",bytes,"");info_field("Capacidad compartida total: ",VFS_POOL_CAP," bytes");info_field("Capacidad compartida libre: ",VFS_POOL_CAP-bytes," bytes");vga_print(ata_probe()==1?"Disco dedicado: 64 MiB; VFS3 de asignacion dinamica.\n":"Disco dedicado no verificado.\n");}
static uint32_t info_boot_clock;
static uint32_t info_clock(void){unsigned r[]={0,2,4,7,8,9},v[6],w[6],b;for(int t=0;t<1000;t++){if(ui_rtc(10)&128)continue;for(int i=0;i<6;i++)v[i]=ui_rtc(r[i]);b=ui_rtc(11);for(int i=0;i<6;i++)w[i]=ui_rtc(r[i]);if(ui_rtc(10)&128)continue;int ok=1;for(int i=0;i<6;i++)if(v[i]!=w[i])ok=0;if(!ok)continue;unsigned pm=v[2]&128;v[2]&=127;if(!(b&4))for(int i=0;i<6;i++)v[i]=(v[i]>>4)*10+(v[i]&15);if(!(b&2))v[2]=v[2]%12+(pm?12:0);if(v[5]>99||v[4]<1||v[4]>12||v[3]<1||v[3]>31||v[2]>23||v[1]>59||v[0]>59)return 0;unsigned days=0;for(unsigned y=0;y<v[5];y++)days+=365+(y%4==0);unsigned md[]={31,28,31,30,31,30,31,31,30,31,30,31};for(unsigned m=1;m<v[4];m++)days+=md[m-1]+(m==2&&v[5]%4==0);days+=v[3]-1;return days*86400u+v[2]*3600+v[1]*60+v[0]+1;}return 0;}
/* Local display only: RTC is expected to be UTC; TLS and uptime keep raw RTC. */
static int local_offset_hours=-5;
static uint32_t local_clock_shift(uint32_t raw,int off){
 if(!raw||off< -12||off>14)return 0;
 unsigned delta=(unsigned)(off<0?-off:off)*3600u;
 if(off<0)return raw>delta?raw-delta:0;
 if(raw>0xffffffffu-delta)return 0;
 return raw+delta;
}
static int local_clock_format(uint32_t now,char *time,char *date){
 static const unsigned md[]={31,28,31,30,31,30,31,31,30,31,30,31};
 unsigned s=now?now-1:0,days=s/86400u,y=0,m=0;
 if(now){while(y<100&&days>=365u+(y%4==0)){days-=365u+(y%4==0);y++;}}
 if(!now||y==100){cpy_k(time,"--:--",6);cpy_k(date,"--/--/----",11);return 0;}
 while(m<11&&days>=md[m]+(m==1&&y%4==0)){days-=md[m]+(m==1&&y%4==0);m++;}
 cpy_k(time,"00:00",6);cpy_k(date,"00/00/2000",11);
 unsigned vals[]={s/3600u%24,s/60u%60,days+1,m+1,y};
 char *fields[]={time,time+3,date,date+3,date+8};
 for(int i=0;i<5;i++){fields[i][0]=(char)('0'+vals[i]/10);fields[i][1]=(char)('0'+vals[i]%10);}
 return 1;
}
static void local_zone_label(char *b){int off=local_offset_hours;unsigned n=(unsigned)(off<0?-off:off);cpy_k(b,"UTC+00",7);b[3]=off<0?'-':'+';b[4]=(char)('0'+n/10);b[5]=(char)('0'+n%10);}
static int local_zone_parse(const char *p,int *out){int sign=1,n=0;if(*p=='-'||*p=='+'){if(*p=='-')sign=-1;p++;}if(!*p)return 0;for(;*p;p++){if(*p<'0'||*p>'9'||n>14)return 0;n=n*10+*p-'0';if(n>14)return 0;}n*=sign;if(n< -12||n>14)return 0;*out=n;return 1;}
static void ui_clock(int date){uint32_t now=local_clock_shift(info_clock(),local_offset_hours);char t[6],d[11],zone[7];if(!local_clock_format(now,t,d)){vga_print("Reloj no disponible.\n");return;}local_zone_label(zone);vga_print(date?d:t);if(!date){vga_putc(':');ui_two((now-1)%60);}vga_print(" (");vga_print(zone);vga_print(")\n");}
static void local_clock_test(void){
 char t[6],d[11];int n=0;
 struct {uint32_t raw;int off;const char *t,*d;} cases[]={
 {18*3600u+1,-5,"13:00","01/01/2000"},
 {86400u+2*3600u+1,-5,"21:00","01/01/2000"},
 {60*86400u+1,-5,"19:00","29/02/2000"},
 {366*86400u+1,-5,"19:00","31/12/2000"},
 {23*3600u+1,2,"01:00","02/01/2000"}};
 for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){int ok=local_clock_format(local_clock_shift(cases[i].raw,cases[i].off),t,d)&&str_eq_k(t,cases[i].t)&&str_eq_k(d,cases[i].d);n+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(cases[i].d);vga_putc(' ');vga_print(cases[i].t);vga_putc('\n');}
 int off=0,ok=local_zone_parse("-5",&off)&&off==-5&&local_zone_parse("+14",&off)&&off==14&&!local_zone_parse("-13",&off)&&!local_zone_parse("15",&off)&&!local_zone_parse("5x",&off)&&!local_clock_shift(0,-5)&&!local_clock_shift(1,-5)&&!local_clock_shift(0xffffffffu,1);n+=ok;vga_print(ok?"[OK] Zona y limites\n":"[ERROR] Zona y limites\n");info_field("Pruebas locales: ",n,"/6");
}
static void info_uptime(void){uint32_t now=info_clock();if(!info_boot_clock||now<info_boot_clock){vga_print("Tiempo no disponible (RTC).\n");return;}unsigned s=now-info_boot_clock;info_num(s/3600);vga_print(" h ");info_num(s/60%60);vga_print(" min ");info_num(s%60);vga_print(" s (estimado RTC)\n");}
static void info_status(const char *name,int ok){vga_print(name);vga_print(ok?": [OK]\n":": [AVISO]\n");}
/* Non-destructive test: creates a new file only when the name is unused. */
static void info_storagecheck(void){
 static uint8_t b[VFS_TEXT_CAP];const char *p="/prueba64k.txt";uint32_t n=0;
 if(!store_ready){vga_print("Persistencia no disponible. Prueba cancelada.\n");return;}
 if(!vfs_exists(p)){
  for(unsigned i=0;i<sizeof b;i++)b[i]=(i%64==63)?'\n':('A'+i%26);
  if(vfs_create_file(p,active_uid,0)){vga_print("No se pudo crear el archivo de prueba.\n");return;}
  if(vfs_write_file(p,b,sizeof b,0)){vfs_remove_file(p,active_uid);vga_print("Error de escritura.\n");return;}
  vga_print("Archivo de prueba creado. Usa sync y reinicia.\n");
 }
 if(vfs_read_file(p,b,sizeof b,&n)||n!=sizeof b){vga_print("Archivo existente no coincide o no es legible. No modificado.\n");return;}
 for(unsigned i=0;i<n;i++)if(b[i]!=(i%64==63?'\n':'A'+i%26)){vga_print("Patron distinto. Archivo no modificado.\n");return;}
 vga_print("[OK] 65536 bytes verificados en /prueba64k.txt.\n");
}
static void info_storagebig(void){
 const char *p="/prueba8m.bin";const uint8_t *b;uint32_t n=0;
 if(!store_ready){vga_print("Persistencia no disponible.\n");return;}
 if(!vfs_exists(p)){if(vfs_create_file(p,active_uid,0)){vga_print("No se pudo crear archivo.\n");return;}uint8_t chunk[4096];for(unsigned off=0;off<VFS_MAX_DATA;off+=sizeof chunk){for(unsigned i=0;i<sizeof chunk;i++){unsigned j=off+i;chunk[i]=(uint8_t)(j^(j>>8)^(j>>16));}if(vfs_write_file(p,chunk,sizeof chunk,off!=0)){vfs_remove_file(p,active_uid);vga_print("Sin capacidad.\n");return;}}vga_print("Archivo creado. Usa sync y reinicia.\n");}
 if(vfs_read_view(p,&b,&n)||n!=VFS_MAX_DATA){vga_print("Archivo existente no coincide; no modificado.\n");return;}
 for(unsigned i=0;i<n;i++)if(b[i]!=(uint8_t)(i^(i>>8)^(i>>16))){vga_print("Patron distinto; no modificado.\n");return;}
 vga_print("[OK] 8388608 bytes verificados en /prueba8m.bin.\n");
}
static int info_command(char *line){
 if(str_eq_k(line,"clocktest")){local_clock_test();return 1;}
 if(str_eq_k(line,"timezone")||str_eq_k(line,"help timezone")||str_eq_k(line,"help clocktest")){char z[7];local_zone_label(z);vga_print("Zona local: ");vga_print(z);vga_print(" | RTC UTC. timezone -5 (admin, sesion de arranque); clocktest.\n");return 1;}
 if(starts_with_k(line,"timezone ")){int off;if(active_uid)vga_print("Solo administrador.\n");else if(!local_zone_parse(line+9,&off))vga_print("Zona invalida. Horas enteras de -12 a +14.\n");else{local_offset_hours=off;vga_print("[OK] Zona local temporal actualizada.\n");}return 1;}

 if(str_eq_k(line,"storageinfo")){if(active_uid){vga_print("Solo administrador.\n");return 1;}info_df();vga_print(store_legacy?"VFS anterior recuperado; sync migra a VFS3.\n":store_slot>=0?"Formato persistente: VFS3.\n":"Sin copia VFS3 guardada.\n");info_status("Persistencia habilitada",store_ready);info_field("Generacion: ",store_gen,"");return 1;}
 if(str_eq_k(line,"storagebig")){if(active_uid)vga_print("Solo administrador.\n");else info_storagebig();return 1;}
 if(str_eq_k(line,"storagecheck")){if(active_uid)vga_print("Solo administrador.\n");else info_storagecheck();return 1;}
 if(str_eq_k(line,"help storageinfo")||str_eq_k(line,"help storagecheck")||str_eq_k(line,"help storagebig")){vga_print("storageinfo: formato y capacidad. storagecheck: prueba 64 KiB. storagebig: prueba 8 MiB. No sobrescriben. Usa sync y reinicia.\n");return 1;}

 if(str_eq_k(line,"version")){vga_print("MiOS LITE | ARGOS - Fase 16.10-16.16\n");return 1;}
 if(str_eq_k(line,"about")){vga_print("MiOS LITE | Proyecto academico ARGOS\nKernel x86 en C y NASM, GRUB Multiboot.\n");return 1;}
 if(str_eq_k(line,"cpuinfo")){info_cpu();return 1;}
 if(str_eq_k(line,"meminfo")){info_mem();return 1;}
 if(str_eq_k(line,"liteinfo")){info_mem();info_field("Perfil RAM: ",MIOS_RAM_PROFILE," MiB");info_field("Limite cuerpo HTTP: ",MIOS_HTTP_BODY_CAP/1024," KiB");info_field("Arena VFS: ",VFS_POOL_CAP/1024," KiB");info_field("Archivo maximo: ",VFS_MAX_DATA/1024," KiB");info_field("Buffer HTTP: ",MIOS_HTTP_CAP/1024," KiB");vga_print("VFS3 por sectores de 512 B; sin copia completa en RAM.\n");return 1;}
 if(str_eq_k(line,"df")){if(active_uid)vga_print("Solo administrador.\n");else info_df();return 1;}
 if(str_eq_k(line,"uptime")){info_uptime();return 1;}
 if(str_eq_k(line,"history")){for(int i=0;i<history_count;i++){info_num(i+1);vga_print("  ");vga_print(history[i]);vga_putc('\n');}return 1;}
 if(str_eq_k(line,"sysinfo")||str_eq_k(line,"neofetch")){vga_print("=== MiOS LITE | ARGOS ===\nUsuario: ");vga_print(account_name(active_uid));vga_print("\nx86 32 bits | GRUB | VGA 80x25\n");info_cpu();info_mem();vga_print("Tiempo activo: ");info_uptime();vga_print("Tema: ");for(int i=0;i<6;i++)if(ui_attr==ui_colors[i]){vga_print(ui_names[i]);vga_putc('\n');return 1;}vga_print("personalizado\n");return 1;}
 if(str_eq_k(line,"diagnostics")){if(active_uid){vga_print("Solo administrador.\n");return 1;}info_status("Memoria informada",hw_ram_total_kb||hw_mmap_regions);info_status("ATA dedicado",ata_probe()==1);info_status("VFS raiz",vfs_is_dir("/"));info_status("Persistencia habilitada",store_ready);info_status("Cuentas adicionales",accounts_ok);info_status("RTC legible",info_clock()!=0);vga_print("Teclado, permisos y RAM fisica: requieren pruebas manuales.\n");return 1;}
 if(str_eq_k(line,"reboot")||str_eq_k(line,"shutdown")){if(active_uid){vga_print("Solo administrador.\n");return 1;}uint32_t g=store_gen;store_save();if(g==store_gen){vga_print("Operacion cancelada.\n");return 1;}if(line[0]=='r'){for(unsigned i=0;i<1000000;i++)if(!(inb(0x64)&2)){outb(0x64,0xfe);break;}}else{__asm__ volatile("outw %0,%1"::"a"((uint16_t)0x2000),"Nd"((uint16_t)0x4004));}vga_print("Si no se completa, usa los controles de VirtualBox.\n");return 1;}
 if(starts_with_k(line,"help ")){const char *p=line+5;const char *names[]={"ls","cd","chmod","chown","touch","write","cat","cp","mv","rm","sync","theme","shutdown","reboot","df","uptime","history","diagnostics","sysinfo","neofetch","cpuinfo","meminfo","version","about"};const char *usage[]={"ls [-l] [ruta]","cd ruta","chmod 600 archivo","chown usuario archivo","touch archivo","write archivo texto","cat archivo","cp origen destino","mv origen destino","rm archivo","sync: guarda archivos","theme hacker: cambia tema","shutdown: guarda y solicita apagado (admin)","reboot: guarda y reinicia (admin)","df: capacidad VFS (admin)","uptime: tiempo estimado RTC","history: ultimos 8 comandos","diagnostics: comprobaciones basicas (admin)","sysinfo: informacion general","neofetch: resumen visual textual","cpuinfo: CPUID","meminfo: datos Multiboot","version: version MiOS","about: proyecto academico"};for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++)if(str_eq_k(p,names[i])){vga_print(usage[i]);vga_putc('\n');return 1;}vga_print("Ayuda especifica no disponible. Usa help.\n");return 1;}
 return 0;
}
