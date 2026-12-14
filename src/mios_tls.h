/* TLS 1.2 handshake diagnostic, strict X509, no application data. */
#include "mios_tls_roots.h"
static unsigned char tls_buffer[BR_SSL_BUFSIZE_BIDI];
static unsigned tls_attempts,tls_success,tls_error,tls_state,tls_tx,tls_rx,tls_debug;
static int (*tls_download_progress)(unsigned)=0;
static int tls_send_bytes(const unsigned char *p,unsigned n){
 while(n){unsigned z=n>536?536:n;if(ts!=2||una!=snd)return 0;uint32_t seq=snd;snd+=z;
 for(unsigned j=0;j<3&&una!=snd&&ts==2;j++){if(j)tretry++;if(!tcp_emit(24,seq,p,z))return 0;uint32_t start=info_clock();for(unsigned k=0;una!=snd&&ts==2;k++){net_poll();if((k&4095)==0&&tcp_elapsed(start,2u<<j,k))break;}}
 if(una!=snd)return 0;p+=z;n-=z;tls_tx+=z;}return 1;
}
static int tls_handshake_mode(const char *arg,int keep){
 char host[254];unsigned h=0;while(*arg&&*arg!=' '&&h<253){unsigned c=*arg++;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'))return 0;host[h++]=c;}host[h]=0;if(!h||!str_eq_k(arg," 443"))return 0;
 char dest[260];for(unsigned i=0;i<h;i++)dest[i]=host[i];dest[h]=' ';dest[h+1]='4';dest[h+2]='4';dest[h+3]='3';dest[h+4]=0;
 tls_attempts++;tls_error=tls_state=tls_tx=tls_rx=0;uint32_t now=info_clock();if(!now){tls_error=1001;return 0;}now--;uint8_t seed[32];if(!crypto_random(seed,sizeof seed)){tls_error=1002;return 0;}
 br_ssl_client_init_full(&bear_client,&bear_x509,tls_roots,sizeof tls_roots/sizeof tls_roots[0]);br_x509_minimal_set_time(&bear_x509,730485u+now/86400u,now%86400u);br_ssl_engine_set_versions(&bear_client.eng,BR_TLS12,BR_TLS12);br_ssl_engine_set_buffer(&bear_client.eng,tls_buffer,sizeof tls_buffer,1);br_ssl_engine_inject_entropy(&bear_client.eng,seed,sizeof seed);for(unsigned i=0;i<sizeof seed;i++)((volatile uint8_t*)seed)[i]=0;
 if(!br_ssl_client_reset(&bear_client,host,0)){tls_error=br_ssl_engine_last_error(&bear_client.eng);return 0;}if(!tcp_open(dest)){tls_error=1003;return 0;}
 uint32_t start=info_clock();for(unsigned k=0;;k++){net_poll();unsigned s=br_ssl_engine_current_state(&bear_client.eng);tls_state=s;if(s&BR_SSL_CLOSED){tls_error=br_ssl_engine_last_error(&bear_client.eng);break;}if(s&(BR_SSL_SENDAPP|BR_SSL_RECVAPP)){tls_success++;if(!keep)tcp_abort();return 1;}
 size_t n=0;unsigned char *p;if(s&BR_SSL_SENDREC){p=br_ssl_engine_sendrec_buf(&bear_client.eng,&n);if(!n||!tls_send_bytes(p,n)){tls_error=1004;break;}br_ssl_engine_sendrec_ack(&bear_client.eng,n);}
 else if((s&BR_SSL_RECVREC)&&used){p=br_ssl_engine_recvrec_buf(&bear_client.eng,&n);if(n>used)n=used;if(!n){tls_error=1005;break;}for(unsigned i=0;i<n;i++)p[i]=data_rx[i];for(unsigned i=n;i<used;i++)data_rx[i-n]=data_rx[i];used-=n;tls_rx+=n;if(ts==2||ts==5)tcp_emit(16,snd,0,0);br_ssl_engine_recvrec_ack(&bear_client.eng,n);}
 else if(ts!=2){tls_error=1006;break;}if((k&4095)==0&&tcp_elapsed(start,45,k)){tls_error=1007;break;}__asm__ volatile("pause");}
 tcp_abort();return 0;
}
static int tls_handshake(const char *arg){return tls_handshake_mode(arg,0);}
/* Application exchange: require authenticated TLS and close_notify for EOF. */
static int tls_exchange(const char *arg,const uint8_t *req,unsigned len,uint8_t *out,unsigned cap,unsigned *got,unsigned *complete){
 *got=0;*complete=0;if(!tls_handshake_mode(arg,1))return 0;
 unsigned sent=0;uint32_t start=info_clock();unsigned idle=0;uint32_t total_start=start;int ok=0;
 for(unsigned k=0;;k++){idle++;net_poll();if((k&4095)==0&&tls_download_progress&&!tls_download_progress(*got)){tls_error=1009;break;}unsigned s=br_ssl_engine_current_state(&bear_client.eng);tls_state=s;size_t n=0;unsigned char *b;
 if(s&BR_SSL_CLOSED){tls_error=br_ssl_engine_last_error(&bear_client.eng);if(!tls_error&&sent==len){*complete=1;ok=1;}break;}
 if(s&BR_SSL_SENDREC){b=br_ssl_engine_sendrec_buf(&bear_client.eng,&n);if(!n||!tls_send_bytes(b,n)){/* Peer close_notify is authenticated by BearSSL; failure to send our reciprocal alert does not truncate received data. */if(bear_client.eng.shutdown_recv&&sent==len&&*got){*complete=1;ok=1;tls_error=0;}else tls_error=1004;break;}br_ssl_engine_sendrec_ack(&bear_client.eng,n);}
 else if((s&BR_SSL_RECVREC)&&used){b=br_ssl_engine_recvrec_buf(&bear_client.eng,&n);if(n>used)n=used;if(!n){tls_error=1005;break;}for(unsigned i=0;i<n;i++)b[i]=data_rx[i];for(unsigned i=n;i<used;i++)data_rx[i-n]=data_rx[i];used-=n;tls_rx+=n;if(ts==2||ts==5)tcp_emit(16,snd,0,0);br_ssl_engine_recvrec_ack(&bear_client.eng,n);}
 else if(s&BR_SSL_RECVAPP){b=br_ssl_engine_recvapp_buf(&bear_client.eng,&n);if(n>cap-*got){tls_error=1008;break;}for(unsigned i=0;i<n;i++)out[(*got)++]=b[i];br_ssl_engine_recvapp_ack(&bear_client.eng,n);if(tls_download_progress){start=info_clock();idle=0;}if(tls_download_progress&&!tls_download_progress(*got)){tls_error=1009;break;}}
 else if((s&BR_SSL_SENDAPP)&&sent<len){b=br_ssl_engine_sendapp_buf(&bear_client.eng,&n);if(n>len-sent)n=len-sent;for(unsigned i=0;i<n;i++)b[i]=req[sent++];br_ssl_engine_sendapp_ack(&bear_client.eng,n);br_ssl_engine_flush(&bear_client.eng,0);}
 else if(ts!=2&&!used){/* HTTP parser must prove completeness unless peer sent authenticated close_notify. */*complete=bear_client.eng.shutdown_recv!=0;ok=sent==len&&*got>0; if(!ok)tls_error=1006;break;}
 if((k&4095)==0&&(tcp_elapsed(start,45,idle)||(tls_download_progress&&tcp_elapsed(total_start,600,0)))){tls_error=1007;break;}__asm__ volatile("pause");}
 tcp_abort();return ok;
}
static void tls_report(void){if(tls_error==1009)vga_print("TLS: descarga cancelada.\n");if(tls_error==1004)vga_print("TLS: fallo de envio TCP.\n");if(tls_error==1008)vga_print("TLS: respuesta supera capacidad HTTP.\n");if(tls_error==1007)vga_print("TLS: tiempo de espera agotado.\n");if(tls_error==62)vga_print("X509: autoridad no confiable.\n");if(tls_error==1003)vga_print("TCP/DNS: conexion no establecida.\n");vga_print("TLS intentos: ");info_num(tls_attempts);vga_print(" Exitos: ");info_num(tls_success);vga_print(" Error: ");info_num(tls_error);vga_print(" Estado motor: ");info_num(tls_state);vga_print("\nBytes TLS TX: ");info_num(tls_tx);vga_print(" RX: ");info_num(tls_rx);vga_putc('\n');}
static int tls_command(const char *line){if(str_eq_k(line,"certlist")){vga_print("Anclas X509 instaladas: ");info_num(sizeof tls_roots/sizeof tls_roots[0]);vga_putc('\n');return 1;}if(str_eq_k(line,"help tlstest")){vga_print("tlstest HOST 443 | tlsstatus | tlsstats | tlsdebug on/off\nRTC debe estar en UTC. Solo prueba TLS, sin HTTP.\n");return 1;}if(!starts_with_k(line,"tlstest ")&&!str_eq_k(line,"tlsstatus")&&!str_eq_k(line,"tlsstats")&&!str_eq_k(line,"tlsdebug on")&&!str_eq_k(line,"tlsdebug off"))return 0;if(active_uid){vga_print("Solo administrador.\n");return 1;}if(starts_with_k(line,"tlstest ")){int ok=tls_handshake(line+8);vga_print(ok?"[OK] TLS 1.2 negociado, X509 validado. TCP cerrado.\n":"[ERROR] TLS no establecido.\n");tls_report();return 1;}if(starts_with_k(line,"tlsdebug ")){tls_debug=str_eq_k(line,"tlsdebug on");vga_print(tls_debug?"TCP debug ON\n":"TCP debug OFF\n");td=tls_debug;return 1;}tls_report();return 1;}
