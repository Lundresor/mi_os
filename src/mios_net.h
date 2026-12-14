/* Phase 7.1: read-only PCI enumeration, configuration mechanism 1. */
static uint32_t net_pci(unsigned b,unsigned d,unsigned f,unsigned r){
 uint32_t a=0x80000000u|(b<<16)|(d<<11)|(f<<8)|(r&0xfc),v;
 __asm__ volatile("outl %0,%1"::"a"(a),"Nd"((uint16_t)0xcf8));
 __asm__ volatile("inl %1,%0":"=a"(v):"Nd"((uint16_t)0xcfc));return v;
}
static void net_hex(unsigned v,unsigned n){const char *h="0123456789ABCDEF";while(n){n--;vga_putc(h[(v>>(n*4))&15]);}}
static void net_scan(void){unsigned count=0,supported=0;
 vga_print("=== MiOS | Diagnostico PCI de red ===\n");
 for(unsigned b=0;b<256;b++)for(unsigned d=0;d<32;d++){
  if((net_pci(b,d,0,0)&0xffff)==0xffff)continue;
  unsigned nf=(net_pci(b,d,0,12)&0x00800000)?8:1;
  for(unsigned f=0;f<nf;f++){
   uint32_t id=net_pci(b,d,f,0);if((id&0xffff)==0xffff)continue;
   uint32_t cls=net_pci(b,d,f,8);if((cls>>24)!=2)continue;
   count++;vga_print("PCI ");net_hex(b,2);vga_putc(':');net_hex(d,2);vga_putc('.');net_hex(f,1);
   vga_print(" ID ");net_hex(id&0xffff,4);vga_putc(':');net_hex(id>>16,4);vga_putc('\n');
   if(id==0x100e8086u){supported++;vga_print("[OK] Intel 82540EM (E1000) detectada.\n");}else vga_print("Adaptador distinto al objetivo 82540EM.\n");
   vga_print("BAR0: 0x");net_hex(net_pci(b,d,f,16),8);vga_print(" IRQ: ");info_num(net_pci(b,d,f,60)&255);vga_putc('\n');
  }
 }
 if(!count)vga_print("[AVISO] No se detectaron adaptadores PCI de red.\n");
 if(!supported)vga_print("Selecciona Intel PRO/1000 MT Desktop en VirtualBox.\n");
 vga_print("Ethernet: usa netinit. IP manual.\n");
}
/* E1000 legacy descriptors, flat physical addressing, polling only. */
struct nrxd { uint64_t addr; uint16_t len,csum; uint8_t status,errors; uint16_t special; } __attribute__((packed));
struct ntxd { uint64_t addr; uint16_t len; uint8_t cso,cmd,status,css; uint16_t special; } __attribute__((packed));
static volatile struct nrxd nr[16] __attribute__((aligned(128)));
static volatile struct ntxd nt[16] __attribute__((aligned(128)));
static uint8_t rb[16][2048] __attribute__((aligned(16))),tb[16][2048] __attribute__((aligned(16)));
static volatile uint32_t *nm;
static unsigned nb,nd,nf,ready,ri,ti,rxcount,txcount,errcount;
static uint8_t mac[6];
static uint32_t er(unsigned r){return nm[r/4];}
static void ew(unsigned r,uint32_t v){nm[r/4]=v; (void)nm[2];}
static void barrier_net(void){__asm__ volatile("":::"memory");}
static void pci_enable_net(void){uint32_t a=0x80000004u|(nb<<16)|(nd<<11)|(nf<<8);uint16_t c=net_pci(nb,nd,nf,4);c|=6; __asm__ volatile("outl %0,%1"::"a"(a),"Nd"((uint16_t)0xcf8));__asm__ volatile("outw %0,%1"::"a"(c),"Nd"((uint16_t)0xcfc));}
static int net_locate(void){for(nb=0;nb<256;nb++)for(nd=0;nd<32;nd++)for(nf=0;nf<8;nf++){if(net_pci(nb,nd,nf,0)==0x100e8086u){uint32_t a=net_pci(nb,nd,nf,16);if(!a||a==0xffffffffu||(a&7))return 0;nm=(volatile uint32_t*)(a&~15u);return 1;}if(nf==0&&!(net_pci(nb,nd,0,12)&0x00800000))break;}return 0;}
static void net_mac_print(void){for(unsigned i=0;i<6;i++){if(i)vga_putc(':');net_hex(mac[i],2);}vga_putc('\n');}
static void proto_rx(const uint8_t *p,unsigned n);
static void net_poll(void){if(!ready)return;for(unsigned j=0;j<16;j++){if(!(nr[ri].status&1))break;barrier_net();if(nr[ri].errors||!(nr[ri].status&2)||nr[ri].len>2048)errcount++;else {rxcount++;proto_rx(rb[ri],nr[ri].len);}nr[ri].status=0;barrier_net();ew(0x2818,ri);ri=(ri+1)%16;}}
static void net_init(void){if(ready){vga_print("Ya inicializado.\n");return;}if(!net_locate()){vga_print("[ERROR] E1000 no disponible.\n");return;}pci_enable_net();ew(0xd8,0xffffffff);ew(0,er(0)|(1u<<26));unsigned t;for(t=0;t<2000000;t++)if(!(er(0)&(1u<<26)))break;if(t==2000000){vga_print("[ERROR] Reset sin respuesta.\n");return;}ew(0xd8,0xffffffff);(void)er(0xc0);ew(0,er(0)|0x40);uint32_t lo=er(0x5400),hi=er(0x5404);if(!(hi&0x80000000u)||(!lo&&!(hi&65535))){vga_print("[ERROR] MAC invalida.\n");return;}for(unsigned i=0;i<4;i++)mac[i]=lo>>(8*i);mac[4]=hi;mac[5]=hi>>8;
 for(unsigned i=0;i<16;i++){nr[i]=(struct nrxd){.addr=(uint32_t)rb[i]};nt[i]=(struct ntxd){.addr=(uint32_t)tb[i],.status=1};}ri=ti=rxcount=txcount=errcount=0;
 ew(0x100,0);ew(0x400,0);for(unsigned i=0;i<128;i++)ew(0x5200+4*i,0);
 ew(0x2800,(uint32_t)nr);ew(0x2804,0);ew(0x2808,sizeof nr);ew(0x2810,0);ew(0x2818,15);
 ew(0x3800,(uint32_t)nt);ew(0x3804,0);ew(0x3808,sizeof nt);ew(0x3810,0);ew(0x3818,0);
 ew(0x410,0x0060200a);barrier_net();ew(0x400,0x0004010a);ew(0x100,0x04008002);ready=1;vga_print("[OK] E1000 inicializada. MAC: ");net_mac_print();}
static void net_test(void){if(!ready){vga_print("Ejecuta netinit primero.\n");return;}if(!(er(8)&2)){vga_print("[ERROR] Enlace caido.\n");return;}if(!(nt[ti].status&1)){vga_print("[ERROR] TX ocupado.\n");return;}
 /* ARP probe for default VirtualBox NAT gateway, sender IP 0.0.0.0. */
 uint8_t *p=tb[ti];for(unsigned i=0;i<60;i++)p[i]=0;for(unsigned i=0;i<6;i++){p[i]=255;p[6+i]=mac[i];p[22+i]=mac[i];}p[12]=8;p[13]=6;p[15]=1;p[16]=8;p[18]=6;p[19]=4;p[21]=1;p[38]=10;p[40]=2;p[41]=2;
 unsigned slot=ti;nt[slot].len=60;nt[slot].cmd=11;nt[slot].status=0;barrier_net();ti=(ti+1)%16;ew(0x3818,ti);unsigned j;for(j=0;j<3000000;j++){net_poll();if(nt[slot].status&1)break;}if(j==3000000){errcount++;vga_print("[ERROR] TX sin confirmacion.\n");return;}if(nt[slot].status&14){errcount++;vga_print("[ERROR] TX fallo.\n");return;}txcount++;vga_print("[OK] Descriptor TX completado (ARP de prueba).\n");for(j=0;j<200000;j++)net_poll();vga_print("RX validas: ");info_num(rxcount);vga_putc('\n');}

static uint32_t ip=0x0a00020f,mask=0xffffff00,gw=0x0a000202;
static uint32_t dns=0x0a000203, lease, server; static unsigned dhcp_active, dhcp_bound, dhcp_reply; static uint32_t xid, offered, omask, ogw, odns, olease, oserver;
static uint8_t gateway_mac[6]; static unsigned arp_ok,ipv4_rx,udp_rx; static uint16_t ipid;
static unsigned be16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t be32(const uint8_t *p){return ((uint32_t)be16(p)<<16)|be16(p+2);}
static void put16(uint8_t *p,unsigned v){p[0]=v>>8;p[1]=v;}
static void put32(uint8_t *p,uint32_t v){put16(p,v>>16);put16(p+2,v);}
static unsigned checksum(const uint8_t *p,unsigned n){unsigned sum=0;while(n>=2){sum+=be16(p);p+=2;n-=2;}if(n)sum+=(unsigned)*p<<8;while(sum>>16)sum=(sum&65535)+(sum>>16);return (~sum)&65535;}
static void ip_print(uint32_t a){for(int i=3;i>=0;i--){info_num((a>>(8*i))&255);if(i)vga_putc('.');}}
static int frame_send(const uint8_t *p,unsigned n){if(!ready||!(er(8)&2)||n>1514||!(nt[ti].status&1))return 0;unsigned slot=ti;for(unsigned i=0;i<n;i++)tb[slot][i]=p[i];for(unsigned i=n;i<60;i++)tb[slot][i]=0;nt[slot].len=n<60?60:n;nt[slot].cmd=11;nt[slot].status=0;barrier_net();ti=(ti+1)%16;ew(0x3818,ti);for(unsigned j=0;j<3000000;j++){if(nt[slot].status&1){if(nt[slot].status&14){errcount++;return 0;}txcount++;return 1;}}errcount++;return 0;}
static void arp_send(unsigned op,const uint8_t *dest,uint32_t target){uint8_t p[42]={0};for(unsigned i=0;i<6;i++){p[i]=dest[i];p[i+6]=mac[i];p[i+22]=mac[i];if(op==2)p[i+32]=dest[i];}put16(p+12,0x806);put16(p+14,1);put16(p+16,0x800);p[18]=6;p[19]=4;put16(p+20,op);put32(p+28,ip);put32(p+38,target);frame_send(p,42);}
static void dhcp_receive(const uint8_t *p,unsigned n){
 if(!dhcp_active||n<240||p[0]!=2||p[1]!=1||p[2]!=6||be32(p+4)!=xid||be32(p+236)!=0x63825363)return;
 for(unsigned i=0;i<6;i++)if(p[28+i]!=mac[i])return;
 unsigned type=0;uint32_t m=0,g=0,d=0,l=0,sv=0;
 for(unsigned i=240;i<n;){unsigned k=p[i++];if(k==255)break;if(!k)continue;if(i>=n)return;unsigned z=p[i++];if(z>n-i)return;
 if(k==53&&z==1)type=p[i];if(k==1&&z==4)m=be32(p+i);if(k==3&&z>=4)g=be32(p+i);if(k==6&&z>=4)d=be32(p+i);if(k==51&&z==4)l=be32(p+i);if(k==54&&z==4)sv=be32(p+i);i+=z;}
 if(dhcp_active==1&&type==2&&sv&&be32(p+16)){offered=be32(p+16);oserver=sv;omask=m;ogw=g;odns=d;olease=l;dhcp_reply=2;}
 if(dhcp_active==2&&sv==oserver){if(type==6)dhcp_reply=6;else if(type==5&&be32(p+16)==offered){if(m)omask=m;if(g)ogw=g;if(d)odns=d;if(l)olease=l;dhcp_reply=5;}}
}
static int dhcp_send(unsigned type){uint8_t p[342]={0};uint8_t *b=p+42;for(unsigned i=0;i<6;i++){p[i]=255;p[i+6]=mac[i];b[28+i]=mac[i];}put16(p+12,0x800);p[14]=0x45;p[22]=64;p[23]=17;put32(p+30,0xffffffff);put16(p+18,++ipid);put16(p+34,68);put16(p+36,67);b[0]=1;b[1]=1;b[2]=6;put32(b+4,xid);put16(b+10,0x8000);put32(b+236,0x63825363);unsigned i=240;b[i++]=53;b[i++]=1;b[i++]=type;b[i++]=61;b[i++]=7;b[i++]=1;for(unsigned j=0;j<6;j++)b[i++]=mac[j];if(type==3){b[i++]=50;b[i++]=4;put32(b+i,offered);i+=4;b[i++]=54;b[i++]=4;put32(b+i,oserver);i+=4;}b[i++]=55;b[i++]=4;b[i++]=1;b[i++]=3;b[i++]=6;b[i++]=51;b[i++]=255;put16(p+16,328);put16(p+38,308);put16(p+24,checksum(p+14,20));return frame_send(p,sizeof p);}
static void dhcp_connect(void){if(!ready)net_init();if(!ready)return;for(unsigned wait=0;wait<10000000 && !(er(8)&2);wait++){net_poll();__asm__ volatile("pause");}if(!(er(8)&2)){vga_print("[ERROR] Enlace caido; intenta dhcp nuevamente.\n");return;}unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));xid=lo^hi^be32(mac);dhcp_active=1;dhcp_reply=0;vga_print("DHCP DISCOVER...\n");for(unsigned a=0;a<3&&!dhcp_reply;a++){if(!dhcp_send(1))break;for(unsigned j=0;j<3000000&&!dhcp_reply;j++)net_poll();}if(dhcp_reply!=2){vga_print("[ERROR] Sin DHCP OFFER.\n");dhcp_active=0;return;}vga_print("[OK] DHCP OFFER: ");ip_print(offered);vga_print("\nDHCP REQUEST...\n");dhcp_active=2;dhcp_reply=0;for(unsigned a=0;a<3&&!dhcp_reply;a++){if(!dhcp_send(3))break;for(unsigned j=0;j<3000000&&!dhcp_reply;j++)net_poll();}dhcp_active=0;if(dhcp_reply!=5||!omask||!ogw||!odns){vga_print("[ERROR] ACK ausente o configuracion incompleta.\n");return;}ip=offered;mask=omask;gw=ogw;dns=odns;lease=olease;server=oserver;arp_ok=0;dhcp_bound=1;vga_print("[OK] DHCP ACK. IP: ");ip_print(ip);vga_putc('\n');}
static unsigned ping_sent,ping_received,ping_timeouts,ping_wait,ping_reply;
static uint32_t ping_target;
static uint16_t ping_id,ping_seq;
static void icmp_receive(const uint8_t *q,unsigned h,unsigned l,const uint8_t *eth){
 const uint8_t *c=q+h;unsigned z=l-h;
 if(z<8||checksum(c,z)||c[1])return;
 if(c[0]==0&&ping_wait&&be32(q+12)==ping_target&&be16(c+4)==ping_id&&be16(c+6)==ping_seq&&z==16&&be32(c+8)==0x4d694f53&&be32(c+12)==((uint32_t)ping_id<<16|ping_seq)){ping_reply=1;return;}
 if(c[0]==8&&z<=1480){uint8_t f[1514]={0};for(unsigned i=0;i<6;i++){f[i]=eth[i+6];f[i+6]=mac[i];}put16(f+12,0x800);f[14]=0x45;put16(f+16,20+z);put16(f+18,++ipid);f[22]=64;f[23]=1;put32(f+26,ip);put32(f+30,be32(q+12));put16(f+24,checksum(f+14,20));for(unsigned i=0;i<z;i++)f[34+i]=c[i];f[34]=0;put16(f+36,0);put16(f+36,checksum(f+34,z));frame_send(f,34+z);}
}
static void dns_receive(const uint8_t *q,unsigned h,unsigned u);
static void tcp_receive(const uint8_t *q,unsigned h,unsigned l);
static void proto_rx(const uint8_t *p,unsigned n){if(n<14)return;unsigned type=be16(p+12);if(type==0x806&&n>=42&&be16(p+14)==1&&be16(p+16)==0x800&&p[18]==6&&p[19]==4){unsigned op=be16(p+20);if(op==2&&be32(p+28)==gw&&be32(p+38)==ip){unsigned match=1;for(unsigned i=0;i<6;i++)if(p[32+i]!=mac[i]||p[22+i]!=p[6+i])match=0;if(match){for(unsigned i=0;i<6;i++)gateway_mac[i]=p[22+i];arp_ok=1;}}if(op==1&&be32(p+38)==ip)arp_send(2,p+22,be32(p+28));}else if(type==0x800&&n>=34){const uint8_t *q=p+14;unsigned h=(q[0]&15)*4,l=be16(q+2);if((q[0]>>4)!=4||h<20||l<h||l>n-14||checksum(q,h)||(be32(q+16)!=ip&&!(dhcp_active&&(be32(q+16)==0xffffffff||q[9]==17)))||(be16(q+6)&0x3fff))return;ipv4_rx++;if(q[9]==6)tcp_receive(q,h,l);if(q[9]==1)icmp_receive(q,h,l,p);if(q[9]==17&&l>=h+8){unsigned u=be16(q+h+4);if(u>=8&&u<=l-h){unsigned sum=0;for(unsigned i=12;i<20;i+=2)sum+=be16(q+i);sum+=17+u;for(unsigned i=0;i+1<u;i+=2)sum+=be16(q+h+i);if(u&1)sum+=(unsigned)q[h+u-1]<<8;while(sum>>16)sum=(sum&65535)+(sum>>16);if(!be16(q+h+6)||sum==65535){udp_rx++;dns_receive(q,h,u);if(be16(q+h)==67&&be16(q+h+2)==68)dhcp_receive(q+h+8,u-8);}}}}}
static int resolve_gateway(void){uint8_t bc[6]={255,255,255,255,255,255};arp_ok=0;arp_send(1,bc,gw);for(unsigned j=0;j<3000000&&!arp_ok;j++)net_poll();return arp_ok;}
static int parse_ip(const char **s,uint32_t *out){uint32_t a=0;for(unsigned i=0;i<4;i++){unsigned v=0,k=0;while(**s>='0'&&**s<='9'){v=v*10+*(*s)++-'0';if(++k>3||v>255)return 0;}if(!k)return 0;a=(a<<8)|v;if(i<3&&*(*s)++!='.')return 0;}*out=a;return 1;}
static void udp_test(void){if(!resolve_gateway()){vga_print("[ERROR] ARP sin respuesta.\n");return;}uint8_t p[54]={0};for(unsigned i=0;i<6;i++){p[i]=gateway_mac[i];p[i+6]=mac[i];}put16(p+12,0x800);p[14]=0x45;put16(p+16,40);put16(p+18,++ipid);p[22]=64;p[23]=17;put32(p+26,ip);put32(p+30,gw);put16(p+24,checksum(p+14,20));put16(p+34,49152);put16(p+36,49153);put16(p+38,20);p[42]='M';p[43]='i';p[44]='O';p[45]='S';vga_print(frame_send(p,54)?"[OK] IPv4/UDP TX completado; respuesta no garantizada.\n":"[ERROR] UDP TX fallo.\n");}
static int proto_command(const char *line){if(str_eq_k(line,"ipconfig")){vga_print(dhcp_bound?"IP DHCP: ":"IP manual: ");ip_print(ip);vga_print(" Mascara: ");ip_print(mask);vga_print("\nGateway: ");ip_print(gw);vga_print(" DNS: ");ip_print(dns);if(dhcp_bound){vga_print("\nServidor DHCP: ");ip_print(server);vga_print(" Lease segundos: ");info_num(lease);}vga_putc('\n');return 1;}if(str_eq_k(line,"arp")){if(!arp_ok)vga_print("Tabla ARP vacia.\n");else{ip_print(gw);vga_putc(' ');for(unsigned i=0;i<6;i++){if(i)vga_putc(':');net_hex(gateway_mac[i],2);}vga_putc('\n');}return 1;}if(str_eq_k(line,"help ipconfig")||str_eq_k(line,"help ipset")||str_eq_k(line,"help arp")||str_eq_k(line,"help arptest")||str_eq_k(line,"help udptest")){vga_print("ipconfig | ipset IP | arp | arptest | udptest | netreset\nIP manual /24, gateway NAT 10.0.2.2.\n");return 1;}if(!starts_with_k(line,"ipset ")&&!str_eq_k(line,"arptest")&&!str_eq_k(line,"udptest")&&!str_eq_k(line,"netreset"))return 0;if(active_uid){vga_print("Solo administrador.\n");return 1;}if(starts_with_k(line,"ipset ")){const char *q=line+6;uint32_t a;if(!parse_ip(&q,&a)||*q||(a&mask)!=(gw&mask)||!(a&255)||(a&255)==255||a==gw){vga_print("IP invalida para NAT /24.\n");return 1;}ip=a;arp_ok=0;dhcp_bound=0;vga_print("IP configurada.\n");return 1;}if(str_eq_k(line,"netreset")){ip=0x0a00020f;mask=0xffffff00;gw=0x0a000202;dns=0x0a000203;dhcp_bound=0;arp_ok=ipv4_rx=udp_rx=0;vga_print("Configuracion IP restablecida.\n");return 1;}if(!ready){vga_print("Ejecuta netinit primero.\n");return 1;}if(str_eq_k(line,"arptest")){vga_print(resolve_gateway()?"[OK] Respuesta ARP del gateway.\n":"[ERROR] ARP sin respuesta.\n");}else udp_test();return 1;}
static void ping_run(uint32_t target){
 if(!ready||!(er(8)&2)){vga_print("Ejecuta connect primero.\n");return;}
 if(target==ip||!target||target==0xffffffffu||(target>>28)>=14){vga_print("Destino no admitido.\n");return;}
 if((target&mask)==(ip&mask)&&target!=gw){vga_print("Ping local solo admite gateway en esta version.\n");return;}
 if(!resolve_gateway()){vga_print("[ERROR] ARP sin respuesta.\n");return;}
 unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));ping_id=(uint16_t)(lo^hi);ping_target=target;
 for(unsigned a=0;a<4;a++){
 uint8_t f[50]={0};for(unsigned i=0;i<6;i++){f[i]=gateway_mac[i];f[i+6]=mac[i];}put16(f+12,0x800);f[14]=0x45;put16(f+16,36);put16(f+18,++ipid);f[22]=64;f[23]=1;put32(f+26,ip);put32(f+30,target);put16(f+24,checksum(f+14,20));f[34]=8;put16(f+38,ping_id);put16(f+40,++ping_seq);put32(f+42,0x4d694f53);put32(f+46,((uint32_t)ping_id<<16)|ping_seq);put16(f+36,checksum(f+34,16));ping_reply=0;ping_wait=1;
 if(!frame_send(f,sizeof f)){ping_wait=0;vga_print("[ERROR] TX ICMP.\n");break;}ping_sent++;
 for(unsigned j=0;j<5000000&&!ping_reply;j++){net_poll();__asm__ volatile("pause");}ping_wait=0;
 if(ping_reply){ping_received++;vga_print("[OK] Respuesta de ");ip_print(target);vga_putc('\n');}else{ping_timeouts++;vga_print("[AVISO] Sin respuesta ICMP.\n");}
 }
}
static unsigned dns_wait,dns_done,dns_queries,dns_answers,dns_fail;
static uint16_t dns_id,dns_port;
static uint32_t dns_result,dns_peer,dns_candidates[8]; static unsigned dns_count;
static char dns_name[254];
static uint32_t dns_ttl; static unsigned dns_hits;
static struct {char name[254]; uint32_t addr[8],until,created,local,resolver; unsigned count;} dc[8]; static unsigned dc_next;
static int dns_decode(const uint8_t *p,unsigned n,unsigned *pos,char *out){unsigned k=*pos,w=0,jumps=0,end=0;while(k<n){unsigned z=p[k++];if(!z){*pos=end?end:k;out[w]=0;return 1;}if((z&192)==192){if(k>=n||++jumps>32)return 0;unsigned t=((z&63)<<8)|p[k++];if(!end)end=k;if(t>=n)return 0;k=t;continue;}if(z>63||z>n-k||w+z+1>253)return 0;if(w)out[w++]='.';while(z--){unsigned c=p[k++];out[w++]=(c>='A'&&c<='Z')?c+32:c;}}return 0;}
static void dns_receive(const uint8_t *q,unsigned h,unsigned u){const uint8_t *p=q+h+8;unsigned n=u-8;if(!dns_wait||be32(q+12)!=dns_peer||be32(q+16)!=ip||be16(q+h)!=53||be16(q+h+2)!=dns_port||n<12||be16(p)!=dns_id)return;unsigned flags=be16(p+2);if(!(flags&0x8000)||(flags&0x7800)||be16(p+4)!=1)return;unsigned k=12;char name[254],alias[254],wanted[254]; for(unsigned j=0;j<254;j++)wanted[j]=dns_name[j];if(!dns_decode(p,n,&k,name)||!str_eq_k(name,dns_name)||k+4>n||be16(p+k)!=1||be16(p+k+2)!=1)return;k+=4;if((flags&0x020f)){dns_done=2;return;}unsigned count=be16(p+6),start=k;for(unsigned depth=0;depth<8;depth++){unsigned changed=0;k=start;for(unsigned i=0;i<count;i++){if(!dns_decode(p,n,&k,name)||k+10>n)return;unsigned type=be16(p+k),cl=be16(p+k+2),len=be16(p+k+8); uint32_t ttl=be32(p+k+4);k+=10;if(len>n-k)return;if(cl==1&&str_eq_k(name,wanted)){if(type==1&&len==4){if(ttl<dns_ttl)dns_ttl=ttl;uint32_t a=be32(p+k); unsigned dup=0; for(unsigned j=0;j<dns_count;j++)if(dns_candidates[j]==a)dup=1; if(!dup&&dns_count<8)dns_candidates[dns_count++]=a;}if(type==5){if(ttl<dns_ttl)dns_ttl=ttl;unsigned a=k;if(!dns_decode(p,n,&a,alias)||a!=k+len)return;for(unsigned j=0;j<254;j++){wanted[j]=alias[j];if(!alias[j])break;}changed=1;break;}}k+=len;}if(dns_count){dns_result=dns_candidates[0];dns_done=1;return;}if(!changed)break;}dns_done=2;}
static int dns_once(const char *name,uint32_t *out,uint32_t resolver,unsigned seconds){if(!ready||!(er(8)&2)){vga_print("Ejecuta connect primero.\n");return 0;}uint8_t f[320]={0};unsigned k=54,w=0,label=k++;for(;*name;name++){unsigned c=*name;if(c=='.'){if(k-label<2)return 0;f[label]=k-label-1;label=k++;}else{if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-')||k-label>63||w>=253)return 0;f[k++]=c;}if(w>=253)return 0;dns_name[w++]=(c>='A'&&c<='Z')?c+32:c;}if(k-label<2||!w)return 0;dns_name[w]=0;f[label]=k-label-1;f[k++]=0;put16(f+k,1);put16(f+k+2,1);k+=4;if((resolver&mask)==(ip&mask)&&resolver!=gw){vga_print("DNS local distinto del gateway no admitido.\n");return 0;}if(!resolve_gateway()){vga_print("ARP sin respuesta.\n");return 0;}unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));dns_id=lo^hi;dns_port=49152+(lo&16383);dns_peer=resolver;for(unsigned i=0;i<6;i++){f[i]=gateway_mac[i];f[i+6]=mac[i];}put16(f+12,0x800);f[14]=0x45;put16(f+16,k-14);put16(f+18,++ipid);f[22]=64;f[23]=17;put32(f+26,ip);put32(f+30,resolver);put16(f+24,checksum(f+14,20));put16(f+34,dns_port);put16(f+36,53);put16(f+38,k-34);put16(f+42,dns_id);put16(f+44,0x100);put16(f+46,1);dns_wait=1;dns_done=0;dns_count=0;dns_ttl=3600;dns_queries++;uint32_t start=info_clock();if(frame_send(f,k))for(unsigned j=0;j<100000000u&&!dns_done;j++){net_poll();if((j&4095)==0){uint32_t now=info_clock();if(start&&now&&now>=start&&now-start>=seconds)break;}__asm__ volatile("pause");}dns_wait=0;if(dns_done==1){dns_answers++;*out=dns_result;return 1;}dns_fail++;return 0;}
static int dns_lookup(const char *name,uint32_t *out){
 if(!ready||!(er(8)&2)){vga_print("Ejecuta connect primero.\n");return 0;}
 char key[254]; unsigned n=0; while(name[n]&&n<253){unsigned c=name[n];key[n++]=(c>='A'&&c<='Z')?c+32:c;} if(name[n]||!n)return 0;key[n]=0;
 uint32_t now=info_clock(); for(unsigned i=0;i<8;i++)if(now&&dc[i].count&&now>=dc[i].created&&now<dc[i].until&&dc[i].local==ip&&dc[i].resolver==dns&&str_eq_k(key,dc[i].name)){dns_count=dc[i].count;for(unsigned j=0;j<dns_count;j++)dns_candidates[j]=dc[i].addr[j];*out=dns_candidates[0];dns_hits++;return 1;}
 for(unsigned j=0;j<4;j++){uint32_t resolver=j<2?dns:0x01010101u;if(dns_once(key,out,resolver,2u<<(j%2))){now=info_clock();if(now&&dns_ttl){unsigned i=dc_next++%8;for(unsigned k=0;k<=n;k++)dc[i].name[k]=key[k];dc[i].count=dns_count;for(unsigned k=0;k<dns_count;k++)dc[i].addr[k]=dns_candidates[k];dc[i].created=now;dc[i].until=now+dns_ttl;dc[i].local=ip;dc[i].resolver=dns;}return 1;}}
 vga_print("[ERROR] DNS sin respuesta util.\n");return 0;
}

/* TCP experimental: una conexion, sondeo, ventana limitada. */
static unsigned ts,tp,tl,txseg,rxseg,tretry;
static unsigned td, tr_seen,tr_peer,tr_port,tr_bad,tr_flags,tr_ack,tr_rst,tr_tx,tr_timeout;
static unsigned tcp_elapsed(uint32_t start,unsigned sec,unsigned loops){uint32_t now=info_clock();return (start&&now&&(uint32_t)(now-start)>=sec)||loops>=100000000u;}
static uint32_t peer,snd,una,rcv,local;
static unsigned used; static uint8_t data_rx[8192];
static unsigned tcp_sum(const uint8_t *p,unsigned n,uint32_t a,uint32_t b){unsigned s=(a>>16)+(a&65535)+(b>>16)+(b&65535)+6+n;for(unsigned i=0;i+1<n;i+=2)s+=be16(p+i);if(n&1)s+=(unsigned)p[n-1]<<8;while(s>>16)s=(s&65535)+(s>>16);return (~s)&65535;}
static int tcp_emit(unsigned flags,uint32_t seq,const uint8_t *d,unsigned n){uint8_t f[600]={0};unsigned h=(flags&2)?24:20;if(n>536)return 0;for(unsigned i=0;i<6;i++){f[i]=gateway_mac[i];f[i+6]=mac[i];}put16(f+12,0x800);f[14]=0x45;put16(f+16,20+h+n);put16(f+18,++ipid);f[22]=64;f[23]=6;put32(f+26,local);put32(f+30,peer);put16(f+24,checksum(f+14,20));uint8_t *p=f+34;put16(p,tl);put16(p+2,tp);put32(p+4,seq);put32(p+8,rcv);p[12]=(h/4)<<4;p[13]=flags;put16(p+14,sizeof data_rx-used);if(h==24){p[20]=2;p[21]=4;put16(p+22,536);}for(unsigned i=0;i<n;i++)p[h+i]=d[i];put16(p+16,tcp_sum(p,h+n,local,peer));if(!frame_send(f,34+h+n))return 0;txseg++;return 1;}
static void tcp_receive(const uint8_t *q,unsigned h,unsigned l){if(!ts)return;tr_seen++;if(l<h+20||be32(q+12)!=peer||be32(q+16)!=local)return;tr_peer++;const uint8_t *p=q+h;unsigned n=l-h,k=(p[12]>>4)*4,fl=p[13];if(be16(p)!=tp||be16(p+2)!=tl)return;tr_port++;if(k<20||k>n||tcp_sum(p,n,peer,local)){tr_bad++;return;}tr_flags=fl;uint32_t seq=be32(p+4),ack=be32(p+8);rxseg++;if(ts==1){if((fl&0x16)==0x12&&ack==snd){una=ack;rcv=seq+1;ts=2;tcp_emit(16,snd,0,0);}else if((fl&20)==20&&ack==snd){tr_rst++;ts=0;}else tr_ack++;return;}if(fl&4){if(seq==rcv)ts=0;return;}if(!(fl&16))return;if((int32_t)(ack-una)>=0&&(int32_t)(snd-ack)>=0)una=ack;if(ts==3&&una==snd)ts=4;if(seq!=rcv){tcp_emit(16,snd,0,0);return;}unsigned len=n-k;if(len>sizeof data_rx-used){tcp_emit(16,snd,0,0);return;}for(unsigned i=0;i<len;i++)data_rx[used++]=p[k+i];rcv+=len;if(fl&1){rcv++;ts=5;}if(len||(fl&1))tcp_emit(16,snd,0,0);}
static void tcp_wait(void){for(unsigned j=0;j<3000000;j++){net_poll();__asm__ volatile("pause");}}
static void tcp_abort(void){if(ts>=2&&ready&&ip==local&&arp_ok)tcp_emit(20,snd,0,0);ts=0;used=0;}
static void tcp_trace(void){vga_print("Destino: ");ip_print(peer);vga_putc(':');info_num(tp);vga_print("\nTX SYN: ");info_num(tr_tx);vga_print(" Esperas agotadas: ");info_num(tr_timeout);vga_print("\nTCP IPv4: ");info_num(tr_seen);vga_print(" IP coincide: ");info_num(tr_peer);vga_print(" Puertos: ");info_num(tr_port);vga_print("\nChecksum/cabecera: ");info_num(tr_bad);vga_print(" ACK/flags inesperados: ");info_num(tr_ack);vga_print(" RST: ");info_num(tr_rst);vga_print("\nUltimos flags: 0x");net_hex(tr_flags,2);vga_putc('\n');}
static int tcp_open(const char *arg){char host[254];unsigned i=0,port=0;while(*arg&&*arg!=' '&&i<253)host[i++]=*arg++;host[i]=0;while(*arg==' ')arg++;if(!i||!*arg)return 0;while(*arg>='0'&&*arg<='9'){port=port*10+*arg++-'0';if(port>65535)return 0;}if(*arg||!port||!ready||!(er(8)&2))return 0;tcp_abort();const char *q=host;uint32_t a; if(parse_ip(&q,&a)&&!*q){dns_candidates[0]=a;dns_count=1;}else if(!dns_lookup(host,&a))return 0;if(!resolve_gateway())return 0;for(unsigned c=0;c<dns_count;c++){a=dns_candidates[c];if((a&mask)==(ip&mask)&&a!=gw)continue;unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));local=ip;peer=a;tp=port;tl=49152+(lo&16383);una=lo^hi;snd=una+1;rcv=0;ts=1;tr_seen=tr_peer=tr_port=tr_bad=tr_flags=tr_ack=tr_rst=tr_tx=tr_timeout=0;for(unsigned j=0;j<3&&ts==1;j++){if(j)tretry++;if(!tcp_emit(2,una,0,0))break;tr_tx++;uint32_t start=info_clock();for(unsigned k=0;ts==1;k++){net_poll();if((k&4095)==0&&tcp_elapsed(start,2u<<j,k))break;}if(ts==1)tr_timeout++;}if(td)tcp_trace();if(ts==2)return 1;ts=0;}return 0;}
static int tcp_command(const char *line){if(starts_with_k(line,"help tcp")){vga_print("tcpconnect HOST PORT | tcptest HOST PORT | tcpsend TEXTO | tcprecv | tcpclose | tcpstatus | tcpstats | tcpdebug on/off | tcptrace | tcpconfig\n");return 1;}if(!starts_with_k(line,"tcp"))return 0;if(active_uid){vga_print("Solo administrador.\n");return 1;}if(str_eq_k(line,"tcpdebug on")||str_eq_k(line,"tcpdebug off")){td=str_eq_k(line,"tcpdebug on");vga_print(td?"TCP debug ON\n":"TCP debug OFF\n");return 1;}if(str_eq_k(line,"tcptrace")){tcp_trace();return 1;}if(str_eq_k(line,"tcpconfig")){vga_print("TCP: 3 SYN, RTC 2/4/8 s, limite de sondeo, MSS 536, hasta 8 IP DNS.\n");return 1;}if(starts_with_k(line,"tcpconnect ")||starts_with_k(line,"tcptest ")){int test=starts_with_k(line,"tcptest ");vga_print(tcp_open(line+(test?8:11))?"[OK] TCP establecido.\n":"[ERROR] TCP no establecido.\n");if(test)tcp_abort();return 1;}if(str_eq_k(line,"tcpstatus")){net_poll();vga_print(ts==2?"TCP ESTABLISHED\n":ts==5?"TCP FIN recibido\n":ts?"TCP cierre/negociacion\n":"TCP CLOSED\n");return 1;}if(str_eq_k(line,"tcpstats")){vga_print("TCP TX: ");info_num(txseg);vga_print(" RX: ");info_num(rxseg);vga_print(" Reintentos: ");info_num(tretry);vga_putc('\n');return 1;}if(starts_with_k(line,"tcpsend ")){if(ts!=2||!ready||ip!=local||una!=snd){vga_print("TCP no disponible.\n");return 1;}const uint8_t *p=(const uint8_t*)line+8;unsigned n=0;while(p[n]&&n<536)n++;if(!n||p[n])return 1;uint32_t seq=snd;snd+=n;for(unsigned j=0;j<3&&una!=snd&&ts==2;j++){if(j)tretry++;tcp_emit(24,seq,p,n);for(unsigned k=0;k<3000000&&una!=snd&&ts==2;k++)net_poll();}vga_print(una==snd?"[OK] Datos confirmados.\n":"[ERROR] Sin ACK.\n");if(una!=snd)tcp_abort();return 1;}if(str_eq_k(line,"tcprecv")){if(ts==2&&!used)tcp_wait();for(unsigned i=0;i<used;i++){unsigned c=data_rx[i];vga_putc(c==10|| (c>=32&&c<127)?c:'.');}vga_putc('\n');used=0;if(ts==2||ts==5)tcp_emit(16,snd,0,0);return 1;}if(str_eq_k(line,"tcpclose")){if(ts==2||ts==5){unsigned old=ts;ts=3;uint32_t seq=snd++;tcp_emit(17,seq,0,0);tcp_wait();if(ts==5|| (old==5&&una==snd))ts=0;}tcp_abort();vga_print("TCP cerrado.\n");return 1;}return 0;}

static int net_command(const char *line){
 if(tcp_command(line))return 1;
 if(!active_uid&&(str_eq_k(line,"disconnect")||str_eq_k(line,"netstop")||str_eq_k(line,"connect")||str_eq_k(line,"dhcp")||str_eq_k(line,"renew")||str_eq_k(line,"netreset")||starts_with_k(line,"ipset ")))tcp_abort();
 if(str_eq_k(line,"dnsflush")){if(active_uid){vga_print("Solo administrador.\n");return 1;}for(unsigned i=0;i<8;i++)dc[i].count=0;vga_print("Cache DNS limpia.\n");return 1;}
 if(str_eq_k(line,"dnscache")){vga_print("Cache aciertos: ");info_num(dns_hits);vga_putc('\n');return 1;}
 if(str_eq_k(line,"dnsconfig")){vga_print("DNS DHCP/manual: ");ip_print(dns);vga_print(" | alternativo 1.1.1.1; cache TTL\n");return 1;}
 if(str_eq_k(line,"dnsstats")){vga_print("DNS consultas: ");info_num(dns_queries);vga_print(" Respuestas: ");info_num(dns_answers);vga_print(" Fallos: ");info_num(dns_fail);vga_putc('\n');return 1;}
 if(str_eq_k(line,"help dns")||str_eq_k(line,"dns")||str_eq_k(line,"nslookup")){vga_print("dns DOMINIO | nslookup DOMINIO | dnsstats\n");return 1;}
 if(starts_with_k(line,"dns ")||starts_with_k(line,"nslookup ")){if(active_uid){vga_print("Solo administrador.\n");return 1;}uint32_t a;if(dns_lookup(line+(line[0]=='d'?4:9),&a)){vga_print("[OK] DNS: ");ip_print(a);vga_putc('\n');}else vga_print("Consulta no completada.\n");return 1;}
 if(str_eq_k(line,"help ping")||str_eq_k(line,"help pingstats")){vga_print("ping IP: cuatro solicitudes ICMP. pingstats: contadores.\n");return 1;}
 if(str_eq_k(line,"pingstats")){vga_print("ICMP enviados: ");info_num(ping_sent);vga_print(" Respuestas: ");info_num(ping_received);vga_print(" Sin respuesta: ");info_num(ping_timeouts);vga_putc('\n');return 1;}
 if(str_eq_k(line,"ping")||starts_with_k(line,"ping ")){if(active_uid){vga_print("Solo administrador.\n");return 1;}if(str_eq_k(line,"ping")){vga_print("Uso: ping IP\n");return 1;}const char *q=line+5;uint32_t a;if((parse_ip(&q,&a)&&!*q)||dns_lookup(line+5,&a))ping_run(a);return 1;}

 if(str_eq_k(line,"help dhcp")||str_eq_k(line,"help connect")||str_eq_k(line,"help renew")||str_eq_k(line,"help disconnect")){vga_print("connect / dhcp / renew: negociar DHCP desde cero. disconnect: detener Ethernet.\n");return 1;}
 if(str_eq_k(line,"connect")||str_eq_k(line,"dhcp")||str_eq_k(line,"renew")){if(active_uid)vga_print("Solo administrador.\n");else dhcp_connect();return 1;}
 if(str_eq_k(line,"disconnect"))line="netstop";
 if(proto_command(line))return 1;
 if(str_eq_k(line,"netinfo")){net_scan();if(ready){vga_print("MAC: ");net_mac_print();}return 1;}
 if(str_eq_k(line,"netstatus")){vga_print(ready?"Ethernet inicializada. ":"Ethernet no inicializada.\n");if(ready)vga_print((er(8)&2)?(dhcp_bound?"Enlace activo. IP DHCP.\n":"Enlace activo. IP manual.\n"):"Enlace caido.\n");return 1;}
 if(str_eq_k(line,"netstats")){net_poll();vga_print("TX: ");info_num(txcount);vga_print(" RX: ");info_num(rxcount);vga_print(" Errores: ");info_num(errcount);vga_print(" IPv4 RX: ");info_num(ipv4_rx);vga_print(" UDP RX: ");info_num(udp_rx);vga_putc('\n');return 1;}
 if(str_eq_k(line,"netinit")||str_eq_k(line,"netstop")||str_eq_k(line,"nettest")){if(active_uid){vga_print("Solo administrador.\n");return 1;}if(str_eq_k(line,"netinit"))net_init();else if(str_eq_k(line,"nettest"))net_test();else{if(ready){ew(0x100,0);ew(0x400,0);ew(0xd8,0xffffffff);ready=0;arp_ok=0;dhcp_bound=0;}vga_print("Ethernet detenida.\n");}return 1;}
 if(starts_with_k(line,"help net")){vga_print("netinfo netstatus netstats: diagnostico.\nnetinit nettest netstop: administrador.\n");return 1;}return 0;
}
