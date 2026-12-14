/* Bounded HTTP client with strict response framing. */
#include "mios_forms.h"
#include "mios_dom_text.h"
#include "mios_sessions.h"
#include "mios_cookie_net.h"
#include "mios_websession.h"
#include "mios_scripts.h"
#include "mios_scriptnet.h"
#include "mios_webpreview.h"
#include "mios_readmode.h"
static int mjs_doc_verified_view(const unsigned char *,unsigned);
static void mjs_doc_verified_test(void);
static int mjs_verified_run(const char *src,char *out);
static void mjs_verifiedtest(void);
static int mjs_web_transform(const md_doc *,char [MWP_MAX][MWP_LINE]);
static void mjs_webpreviewtest(void);
static void mjs_webdemo(void);
static void mjs_webdemotest(void);
static void mjs_webrealtime(void);
static void mjs_webrealtimetest(void);
static unsigned http_secure,https_requests,https_success;
/* Profile-dependent body limit plus 256 KiB for framing. */
static uint8_t http_buf[MIOS_HTTP_CAP]; static unsigned http_n,http_code,http_body,http_ok,http_requests,http_success;
static int http_prefix(const uint8_t *p,unsigned n,const char *s){unsigned i=0;while(s[i]){if(i>=n||p[i]!=(unsigned char)s[i])return 0;i++;}return 1;}
static unsigned http_expected,http_received,http_framing,http_closed;
static int http_token(const uint8_t *p,unsigned n,const char *s){unsigned i=0;while(s[i]){if(i>=n)return 0;unsigned c=p[i];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)s[i])return 0;i++;}return i==n;}
/* Validate all chunks before compacting the body in place. */
static int http_chunks(int compact){unsigned p=http_body,w=http_body;while(p<http_n){unsigned n=0,digits=0;while(p<http_n){unsigned c=http_buf[p],v;if(c>='0'&&c<='9')v=c-'0';else if(c>='a'&&c<='f')v=c-'a'+10;else if(c>='A'&&c<='F')v=c-'A'+10;else break;if(n>(sizeof http_buf-v)/16u)return 0;n=n*16+v;p++;digits++;}if(!digits)return 0;if(p<http_n&&http_buf[p]==';'){while(p<http_n&&http_buf[p]!=13){if(http_buf[p]<32||http_buf[p]==127)return 0;p++;}}if(p+2>http_n||http_buf[p]!=13||http_buf[p+1]!=10)return 0;p+=2;if(!n){for(;;){unsigned e=p;while(e+1<http_n&&!(http_buf[e]==13&&http_buf[e+1]==10))e++;if(e+1>=http_n)return 0;if(e==p){if(e+2!=http_n)return 0;if(compact)http_n=w;return 1;}unsigned colon=p;while(colon<e&&http_buf[colon]!=':')colon++;if(colon==p||colon==e)return 0;p=e+2;}}if(n>http_n-p||http_n-p-n<2||http_buf[p+n]!=13||http_buf[p+n+1]!=10)return 0;if(compact)for(unsigned i=0;i<n;i++)http_buf[w+i]=http_buf[p+i];w+=n;p+=n+2;}return 0;}
static int http_frame(int head,unsigned complete){unsigned length=0,has=0,chunk=0;http_closed=complete;http_received=http_n-http_body;for(unsigned i=0;i<http_body;){unsigned e=i;while(e<http_body&&http_buf[e]!=10)e++;unsigned end=e;if(end>i&&http_buf[end-1]==13)end--;unsigned j=i;while(j<end&&http_buf[j]!=':')j++;if(j<end){unsigned p=j+1;while(p<end&&(http_buf[p]==' '||http_buf[p]==9))p++;while(end>p&&(http_buf[end-1]==' '||http_buf[end-1]==9))end--;if(http_token(http_buf+i,j-i,"content-length")){if(has++||p==end)return 0;while(p<end){unsigned c=http_buf[p++];if(c<'0'||c>'9'||length>(sizeof http_buf-(c-'0'))/10u)return 0;length=length*10+c-'0';}}else if(http_token(http_buf+i,j-i,"transfer-encoding")){if(chunk++||!http_token(http_buf+p,end-p,"chunked")){vga_print("HTTP: transferencia no compatible.\n");return 0;}}else if(http_token(http_buf+i,j-i,"content-encoding")&&!head&&!http_token(http_buf+p,end-p,"identity")){vga_print("HTTP: compresion no compatible.\n");return 0;}}i=e+1;}http_expected=length;http_framing=has?1:chunk?2:3;if(has&&chunk){vga_print("HTTP: longitud y transferencia ambiguas.\n");return 0;}if(head||http_code==204||http_code==304){http_framing=4;return http_received==0;}if(chunk){if(!http_chunks(0)||!http_chunks(1)){vga_print("HTTP: bloques incompletos o invalidos.\n");return 0;}return 1;}if(has)return length==http_received;if(!complete){vga_print("HTTP: falta cierre autenticado y longitud.\n");return 0;}return 1;}
/* Explicit decimal HTTP ports; TLS remains restricted to 443. */
static int http_authority(const char *url, char *host, char *authority, char *port, const char **rest){
 unsigned h=0,a=0,p=0,num=0;int secure=starts_with_k(url,"https://");
 if(secure)url+=8;else if(starts_with_k(url,"http://"))url+=7;
 while(*url&&*url!='/'&&*url!='?'&&*url!=':'){
  unsigned c=(unsigned char)*url++;if(h>=253||!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'))return 0;
  host[h++]=c;authority[a++]=c;
 }
 if(!h)return 0;host[h]=0;
 if(*url==':'){
  authority[a++]=*url++;
  while(*url>='0'&&*url<='9'){
   if(p>=5)return 0;unsigned c=(unsigned char)*url++;num=num*10+c-'0';if(num>65535)return 0;
   port[p++]=c;authority[a++]=c;
  }
  if(!p||!num||(*url&&*url!='/'&&*url!='?')||(secure&&num!=443))return 0;
  /* TLS transport requires literal 443. */
  if(secure){port[0]='4';port[1]='4';port[2]='3';p=3;}
 }else{const char *d=secure?"443":"80";while(*d)port[p++]=*d++;}
 authority[a]=0;port[p]=0;*rest=url;return 1;
}
/* Drain the receive window into the existing HTTP buffer, then advertise space. */
static int http_plain_read(unsigned *complete){
 unsigned idle=0;uint32_t start=info_clock(),last=start;
 for(unsigned k=0;;k++,idle++){
  net_poll();
  if(used){if(used>sizeof http_buf-http_n)return 0;for(unsigned i=0;i<used;i++)http_buf[http_n+i]=data_rx[i];http_n+=used;used=0;idle=0;last=info_clock();if(ts==2||ts==5)tcp_emit(16,snd,0,0);}
  if(ts==5||!ts){*complete=ts==5;return http_n!=0;}
  if((k&4095)==0&&(tcp_elapsed(last,15,idle)||tcp_elapsed(start,90,k)))return http_n!=0;
 }
}
static int http_fetch_cookie_mode_limit(const char *url,int head,const ms_cookie *cookie,int session,unsigned cap){char host[254],authority[260],port[6],target[4096],req[8192],arg[260];unsigned t=0,r=0,a=0;http_n=http_code=http_body=http_ok=http_expected=http_received=http_framing=http_closed=0;http_requests++;http_secure=starts_with_k(url,"https://");if(http_secure)https_requests++;if(!http_authority(url,host,authority,port,&url)){vga_print("HTTP: host o puerto invalido (HTTPS solo 443).\n");return 0;}if(!*url||*url=='?')target[t++]='/';while(*url){unsigned c=*url++;if(c<=32||c>=127||c=='#'||t>=4095)return 0;target[t++]=c;}target[t]=0;char cookie_header[256];cookie_header[0]=0;if(cookie&&(head||!(session?ms_header(cookie,host,http_secure,cookie_header,sizeof cookie_header):mc_send(cookie,host,target,http_secure,cookie_header,sizeof cookie_header))))return 0;const char *parts[]={head?"HEAD ":"GET ",target," HTTP/1.1\r\nHost: ",authority,"\r\nConnection: close\r\nAccept-Encoding: identity\r\nUser-Agent: MiOS/2.0\r\n",cookie_header,"\r\n"};for(unsigned j=0;j<7;j++)for(unsigned i=0;parts[j][i];i++){if(r>=sizeof req-1){vga_print("Solicitud demasiado larga.\n");return 0;}req[r++]=parts[j][i];}for(unsigned i=0;host[i];i++)arg[a++]=host[i];arg[a++]=' ';for(unsigned i=0;port[i];i++)arg[a++]=port[i];arg[a]=0;unsigned complete=0;if(http_secure){if(!tls_exchange(arg,(const uint8_t*)req,r,http_buf,cap,&http_n,&complete)){vga_print("HTTPS: fallo TLS/transporte.\n");tls_report();return 0;}}else{if(r>536){vga_print("HTTP sin TLS: solicitud supera 536 bytes.\n");return 0;}if(!tcp_open(arg)){vga_print("HTTP: fallo DNS/TCP.\n");return 0;}uint32_t seq=snd;snd+=r;for(unsigned j=0;j<3&&una!=snd&&ts==2;j++){if(j)tretry++;tcp_emit(24,seq,(const uint8_t*)req,r);uint32_t start=info_clock();for(unsigned k=0;una!=snd&&ts==2;k++){net_poll();if((k&4095)==0&&tcp_elapsed(start,2u<<j,k))break;}}if(una!=snd){vga_print("HTTP: solicitud sin ACK.\n");tcp_abort();return 0;}int received=http_plain_read(&complete);tcp_abort();if(!received){vga_print("HTTP: sin respuesta o limite de memoria.\n");return 0;}}if(!http_prefix(http_buf,http_n,"HTTP/1.")||http_n<12||http_buf[8]!=' ')return 0;for(unsigned i=9;i<12;i++){if(http_buf[i]<'0'||http_buf[i]>'9')return 0;http_code=http_code*10+http_buf[i]-'0';}for(unsigned i=0;i+3<http_n;i++)if(http_buf[i]==13&&http_buf[i+1]==10&&http_buf[i+2]==13&&http_buf[i+3]==10){http_body=i+4;break;}if(!http_body)return 0;if(!http_frame(head,complete)){vga_print("HTTP: respuesta incompleta o invalida.\n");return 0;}if(http_n-http_body>MIOS_HTTP_BODY_CAP){vga_print("HTTP: cuerpo supera limite del perfil RAM.\n");return 0;}http_ok=1;http_success++;if(http_secure)https_success++;return 1;}
static int http_fetch_cookie_mode(const char *url,int head,const ms_cookie *cookie,int session){return http_fetch_cookie_mode_limit(url,head,cookie,session,sizeof http_buf);}
static int http_fetch_cookie(const char *url,int head,const ms_cookie *cookie){return http_fetch_cookie_mode(url,head,cookie,0);}
static int http_fetch_once(const char *url,int head){return http_fetch_cookie(url,head,0);}
/* Redirects: bounded, no HTTPS downgrade, no credentials or fragments sent. */
static char http_final[4096],http_location[4096];
static unsigned http_redirects;
static int http_redirect_code(void){return http_code==301||http_code==302||http_code==303||http_code==307||http_code==308;}
static int http_get_location(void){unsigned found=0;http_location[0]=0;for(unsigned i=0;i<http_body;){unsigned e=i;while(e<http_body&&http_buf[e]!=10)e++;unsigned j=i;const char *key="location:";while(*key&&j<e){unsigned c=http_buf[j];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned)*key)break;j++;key++;}if(!*key){if(found++)return 0;while(j<e&&(http_buf[j]==' '||http_buf[j]==9))j++;unsigned end=e;while(end>j&&(http_buf[end-1]==13||http_buf[end-1]==' '||http_buf[end-1]==9))end--;unsigned n=0;while(j<end&&http_buf[j]!='#'){unsigned c=http_buf[j++];if(c<=32||c>=127||c==92||n>=4095)return 0;http_location[n++]=c;}http_location[n]=0;if(!n)return 0;}i=e+1;}return found==1;}
static int http_join_url(const char *base,const char *loc,char *out){unsigned n=0,i=0;int secure=starts_with_k(base,"https://");const char *scheme=secure?"https://":"http://";if(starts_with_k(loc,"https://")||starts_with_k(loc,"http://")){if(secure&&starts_with_k(loc,"http://"))return 0;unsigned z=0;while(loc[z]){if(z>=4095)return 0;z++;}cpy_k(out,loc,4096);return 1;}while(scheme[n]){out[n]=scheme[n];n++;}if(loc[0]=='/'&&loc[1]=='/'){loc+=2;}else{const char *b=base;if(starts_with_k(b,"https://"))b+=8;else if(starts_with_k(b,"http://"))b+=7;while(b[i]&&b[i]!='/'&&b[i]!='?'){if(n>=4095)return 0;out[n++]=b[i++];}if(loc[0]!='/'){unsigned end=i;while(b[end]&&b[end]!='?')end++;if(loc[0]!='?'){while(end>i&&b[end-1]!='/')end--;if(end==i){if(n>=4095)return 0;out[n++]='/';}}else if(end==i){if(n>=4095)return 0;out[n++]='/';}while(i<end){if(n>=4095)return 0;out[n++]=b[i++];}}}while(*loc){if(n>=4095)return 0;out[n++]=*loc++;}out[n]=0;return 1;}
/* Account forms cannot be used safely in the current text-only browser. */
static int wb_account_url(const char *url){
 char host[254],authority[260],port[6];const char *rest;
 if(!http_authority(url,host,authority,port,&rest))return 0;
 unsigned n=k_strlen(host);if(n&&host[n-1]=='.')n--;
 return http_token((const uint8_t*)host,n,"accounts.google.com");
}
static int http_fetch_policy(const char *url,int head,int browser){char next[4096];http_redirects=0;http_location[0]=0;unsigned z=0;while(url[z]){if(z>=4095){vga_print("URL demasiado larga.\n");return 0;}z++;}cpy_k(http_final,url,4096);for(;;){if(browser&&wb_account_url(http_final)){
 http_n=http_code=http_body=http_ok=http_expected=http_received=http_framing=http_closed=0;
 vga_print("Navegador: inicio de sesion de Google no compatible.\nNo introduzcas credenciales en MiOS.\n");return 0;}
 if(!http_fetch_once(http_final,head)){if(http_secure&&tls_error==1008){vga_print("Limite del buffer HTTP (KiB): ");info_num(sizeof http_buf/1024);vga_print(". Cuerpo maximo (KiB): ");info_num(MIOS_HTTP_BODY_CAP/1024);vga_putc('\n');}vga_print("Fallo en URL: ");vga_print(http_final);vga_putc('\n');vga_print("HTTP codigo: ");info_num(http_code);vga_putc('\n');return 0;}if(!http_redirect_code())return 1;if(!http_get_location()){vga_print("Redireccion sin Location valida.\n");return 0;}if(!browser){vga_print("Location: ");vga_print(http_location);vga_putc('\n');}if(http_redirects>=5||!http_join_url(http_final,http_location,next)||str_eq_k(next,http_final)){vga_print("Redireccion rechazada o limite alcanzado.\n");return 0;}http_redirects++;cpy_k(http_final,next,4096);}}
static int http_fetch(const char *url,int head){return http_fetch_policy(url,head,0);}
static int http_tag_at(unsigned i,const char *t){for(;*t;t++,i++){if(i>=http_n)return 0;unsigned c=http_buf[i];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned)*t)return 0;}return i<http_n&&(http_buf[i]=='>'||http_buf[i]==' '||http_buf[i]=='\t'||http_buf[i]=='\n'||http_buf[i]=='\r');}
/* Convert Unicode to the VGA CP437 character set. */
static unsigned http_glyph(unsigned c){
 switch(c){case 0xe1:return 160;case 0xe9:return 130;case 0xed:return 161;case 0xf3:return 162;case 0xfa:return 163;case 0xf1:return 164;case 0xd1:return 165;case 0xc9:return 144;case 0xfc:return 129;case 0xdc:return 154;case 0xbf:return 168;case 0xa1:return 173;case 0xc1:return 'A';case 0xcd:return 'I';case 0xd3:return 'O';case 0xda:return 'U';case 0xa0:return ' ';case 0x2013:case 0x2014:return '-';default:return c>=32&&c<127?c:'?';}}
/* HTML whitespace is not a printable VGA glyph. Preserve LF as a line break. */
static unsigned http_text_clean(unsigned c){
 if(c==9||c==12||c==11||c==0xa0||(c>=0x2000&&c<=0x200a)||c==0x202f||c==0x205f||c==0x3000)return ' ';
 if(c==13||c==0xad||c==0x061c||c==0xfeff||(c>=0x200b&&c<=0x200f)||(c>=0x202a&&c<=0x202e)||(c>=0x2060&&c<=0x206f)||(c>=0xfe00&&c<=0xfe0f)||(c<32&&c!=10)||(c>=127&&c<=159))return 0;
 if(c==0x2028||c==0x2029)return 10;
 return c;
}
static void http_readtexttest(void){unsigned n=0;
#define RT(l,e) do{int ok=!!(e);n+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
 RT("Tabulaciones y espacios",http_text_clean(9)==' '&&http_text_clean(12)==' '&&http_text_clean(0xa0)==' ');
 RT("Controles invisibles",!http_text_clean(1)&&!http_text_clean(127)&&!http_text_clean(0x200b));
 RT("Marcas de direccion",!http_text_clean(0x202e)&&!http_text_clean(0x2067));
 RT("Separadores Unicode",http_text_clean(0x2028)==10&&http_text_clean(0x2029)==10);
 RT("Acentos espanoles",http_glyph(http_text_clean(0xe1))==160&&http_glyph(http_text_clean(0xf1))==164);
 RT("Saltos de linea",http_text_clean(10)==10&&!http_text_clean(13));
 RT("Signo literal conservado",http_text_clean('?')=='?');
 RT("Caracter no representable",http_glyph(http_text_clean(0x4e2d))=='?');
#undef RT
 info_field("Lectura HTML: ",n,"/8");
}
static int http_contains(unsigned start,unsigned end,const char *s){for(unsigned i=start;i<end;i++)if(http_prefix(http_buf+i,end-i,s))return 1;return 0;}
static unsigned http_entity(unsigned *i){unsigned p=*i+1,e=p;while(e<http_n&&e-p<16&&http_buf[e]!=';'&&http_buf[e]!=' '&&http_buf[e]!='<')e++;if(e>=http_n||http_buf[e]!=';')return '&';unsigned c=0;if(http_buf[p]=='#'){p++;unsigned base=10;if(p<e&&(http_buf[p]=='x'||http_buf[p]=='X')){base=16;p++;}if(p==e)return '&';for(;p<e;p++){unsigned d=http_buf[p],v;if(d>='0'&&d<='9')v=d-'0';else if(d>='a'&&d<='f')v=d-'a'+10;else if(d>='A'&&d<='F')v=d-'A'+10;else return '&';if(v>=base||c>0x10ffff/base)return '&';c=c*base+v;}}else{const char *names[]={"amp","lt","gt","quot","apos","nbsp","aacute","eacute","iacute","oacute","uacute","ntilde","Ntilde","uuml","Aacute","Eacute","Iacute","Oacute","Uacute","iquest","iexcl","mdash","ndash"};const unsigned vals[]={38,60,62,34,39,160,225,233,237,243,250,241,209,252,193,201,205,211,218,191,161,8212,8211};for(unsigned j=0;j<sizeof(vals)/sizeof(vals[0]);j++){unsigned k=0;while(names[j][k]&&p+k<e&&http_buf[p+k]==(unsigned char)names[j][k])k++;if(!names[j][k]&&p+k==e){c=vals[j];break;}}if(!c)return '&';}*i=e;return c;}
/* Identify explicit server challenges; never try to bypass them. */
/* Inert diagnostics: matching bytes are evidence, not proof of a visible challenge. */
static const char *const sc_markers[]={
    "Habilita JavaScript para usar la",
    "Activa JavaScript para seguir",
    "Enable JavaScript to use search",
    "Enable JavaScript to continue",
    "Verifying your request",
    "Demuestra que no eres un robot",
    "verify your session",
    "anomaly-modal",
    "Unfortunately, bots use DuckDuckGo too",
    "Our systems have detected unusual traffic",
    "id=\"gs_captcha_ccl\"",
    "id=\"captcha-form\"",
    "id='captcha-form'",
    "<title>Sorry",
};
#define SC_COMMON_MARKERS 9
#define SC_MARKER_COUNT (sizeof sc_markers / sizeof sc_markers[0])
static unsigned sc_evidence(const unsigned char *buf,unsigned start,unsigned end,unsigned limit){
    if(start>=end)return 0;
    unsigned mask=0;
    if(limit>SC_MARKER_COUNT)limit=SC_MARKER_COUNT;
    for(unsigned j=0;j<limit;j++)for(unsigned i=start;i<end;i++){
        if(http_prefix(buf+i,end-i,sc_markers[j])){mask|=1u<<j;break;}
    }
    return mask;
}
static int wb_challenge(unsigned start){return sc_evidence(http_buf,start,http_n,SC_COMMON_MARKERS)!=0;}
#include "mios_readlinks.h"
#include "mios_readclip.h"
static int rl_choose(unsigned start,unsigned end,char *out);
static int http_view_range(unsigned start,unsigned end,int strip,int browser,int reading,char *reading_url){static char lines[4096][80];unsigned row=0,col=0,tag=0,block=0;int latin=http_contains(0,http_body,"ISO-8859-1")||http_contains(0,http_body,"iso-8859-1");int verify=strip&&wb_challenge(start);if(verify){cpy_k(lines[row++],"El servidor exige JavaScript o una verificacion no compatible.",80);cpy_k(lines[row++],"MiOS no ejecuta JavaScript. No son resultados de busqueda.",80);}for(unsigned i=start;i<end&&row<4096;i++){unsigned c=http_buf[i];if(strip&&c=='<'){if(http_prefix(http_buf+i,http_n-i,"<!--")){i+=4;while(i<http_n&&!http_prefix(http_buf+i,http_n-i,"-->"))i++;if(i<http_n)i+=2;continue;}if(http_tag_at(i+1,"style")||http_tag_at(i+1,"script")){int script=http_tag_at(i+1,"script");while(++i<http_n){if(http_buf[i]=='<'&&http_tag_at(i+1,script?"/script":"/style")){while(i<http_n&&http_buf[i]!='>')i++;break;}}continue;}block=http_tag_at(i+1,"br")||http_tag_at(i+1,"/p")||http_tag_at(i+1,"/div")||http_tag_at(i+1,"/li")||http_tag_at(i+1,"/h1")||http_tag_at(i+1,"/h2")||http_tag_at(i+1,"/h3")||http_tag_at(i+1,"/h4")||http_tag_at(i+1,"/tr")||http_tag_at(i+1,"/ul")||http_tag_at(i+1,"/section");tag=1;continue;}if(strip&&tag){if(c=='>'){tag=0;c=block?10:' ';}else continue;}if(strip&&c=='&')c=http_entity(&i);else if(strip&&!latin&&c>=194&&c<=244){unsigned need=c<224?1:c<240?2:3;unsigned v=c& (need==1?31:need==2?15:7);unsigned j=0;while(j<need&&i+1+j<http_n&&(http_buf[i+1+j]&192)==128){v=(v<<6)|(http_buf[i+1+j]&63);j++;}if(j==need){i+=j;c=v;}else c='?';}if(strip){c=http_text_clean(c);if(!c)continue;}else if(c==13)continue;if(strip&&c==' '&&(!col||lines[row][col-1]==' '))continue;if(strip&&c==10&&!col)continue;if(c==10||col==79){
 if(reading&&c!=10&&c!=' '&&row+1<4096){unsigned cut=mr_break(lines[row],col);if(cut<col){unsigned tail=col-cut-1;for(unsigned z=0;z<tail;z++)lines[row+1][z]=lines[row][cut+1+z];lines[row++][cut]=0;col=tail;}else{lines[row++][col]=0;col=0;}}
 else{lines[row++][col]=0;col=0;if(row==4096)break;if(c==10||(reading&&c==' '))continue;}
 }lines[row][col++]=strip?http_glyph(c):((c>=32&&c<127)?c:' ');}if(row<4096){lines[row++][col]=0;}unsigned top=0,match=0;int result=0;char query[64]={0};const char *notice="B: buscar | N: siguiente coincidencia";for(;;){ex_screen(reading?" MiOS LITE | LECTURA ACADEMICA (HTML PARCIAL)":http_secure?" MiOS | HTTPS - X509 OK":" MiOS | HTTP - visor de texto");if(reading)ex_text(1,0,80,notice,ui_attr);for(unsigned y=0;y<21;y++)ex_text(y+2,0,80,top+y<row?lines[top+y]:"",reading&&query[0]&&top+y==match?0x1e:ui_attr);ex_text(24,0,80,browser?" L Leer | F5/P CPL3 | F6 Forms | F7 Links | F8 DOM | F9 Scripts | Esc":reading?" Flechas/Pg | Inicio/Fin | B/N buscar | F7 enlaces | F6 guardar | F4 atras | Esc":row==4096?" Vista limitada | Esc: volver | PgUp/PgDn: pagina":" Esc: volver | Flechas: desplazar | PgUp/PgDn: pagina",0x1f);int k=ex_key();if(reading&&k==305){notice=rc_save(lines,row,top);continue;}if(reading&&k==306&&reading_url){if(rl_choose(start,end,reading_url)){result=306;break;}continue;}if(reading&&k==303){result=303;break;}if(k==27||k==309||(browser&&(k=='l'||k=='L'||k==304||k=='p'||k=='P'||k==306||k==305||k==307||k==308))){result=k;break;}if(reading&&(k=='b'||k=='B'||k=='n'||k=='N')){
  int fresh=k=='b'||k=='B';char tmp[64];if(fresh){if(!ex_input("Buscar texto en una linea (Esc cancela):",tmp,sizeof tmp))continue;cpy_k(query,tmp,sizeof query);}if(!query[0]){notice="Primero usa B para buscar.";continue;}
  unsigned startline=fresh?top:(match+1<row?match+1:0),found=0;
  for(unsigned z=0;z<row;z++){unsigned i=(startline+z)%row;if(mr_match(lines[i],query)){match=i;top=i>mr_last(row)?mr_last(row):i;found=1;break;}}
  notice=found?"Coincidencia resaltada | N: siguiente (busqueda circular)":"Sin coincidencias en las lineas visibles del documento.";if(!found)query[0]=0;continue;
 }if(reading&&k==260){top=0;continue;}if(reading&&k==261){top=mr_last(row);continue;}
 if(k==256&&top)top--;if(k==257&&top+21<row)top++;if(k==310)top=top>21?top-21:0;if(k==311||k==10)top=mr_next(top,row,21);}ui_home();return result;}
static int http_view_mode(unsigned start,int strip,int browser){return http_view_range(start,http_n,strip,browser,0,0);}
static void http_view(unsigned start,int strip){(void)http_view_mode(start,strip,0);}
#define HTTP_HOST_PAGE "http://10.0.2.2:8223/"
/* Bounded HTML link list: only HTTP(S), no script or automatic actions. */
static int wb_space(unsigned c){return c==32||c==9||c==10||c==13||c==12;}
static unsigned wb_tag_end(unsigned p){unsigned q=0;for(;p<http_n;p++){unsigned c=http_buf[p];if(q){if(c==q)q=0;}else if(c=='\''||c=='"')q=c;else if(c=='>')return p;}return http_n;}
static int wb_href(unsigned p,unsigned end,unsigned *a,unsigned *b){while(p<end){while(p<end&&(wb_space(http_buf[p])||http_buf[p]=='/'))p++;unsigned s=p;while(p<end&&!wb_space(http_buf[p])&&http_buf[p]!='='&&http_buf[p]!='/')p++;if(p==s){p++;continue;}int href=http_token(http_buf+s,p-s,"href");while(p<end&&wb_space(http_buf[p]))p++;if(p==end||http_buf[p]!='=')continue;p++;while(p<end&&wb_space(http_buf[p]))p++;if(p==end)return 0;unsigned q=http_buf[p];if(q=='\''||q=='"'){s=++p;while(p<end&&http_buf[p]!=q)p++;if(p==end)return 0;}else{s=p;while(p<end&&!wb_space(http_buf[p]))p++;}if(href){*a=s;*b=p;return p>s;}if(q=='\''||q=='"')p++;}return 0;}
static int wb_link_url(unsigned a,unsigned b,char *out){char loc[4096],host[254],authority[260],port[6];const char *rest;unsigned n=0;while(a<b&&wb_space(http_buf[a]))a++;while(b>a&&wb_space(http_buf[b-1]))b--;for(unsigned i=a;i<b;i++){unsigned c=http_buf[i];if(c=='&'){unsigned old=i;c=http_entity(&i);if(i>=b){i=old;c='&';}}if(c=='#')break;if(c<=32||c>=127||c=='\\'||n>=sizeof loc-1)return 0;loc[n++]=c;}loc[n]=0;if(!n)return 0;/* Reject other schemes, including javascript/mailto/data. */for(unsigned i=0;i<n&&loc[i]!='/'&&loc[i]!='?';i++)if(loc[i]==':'&&!starts_with_k(loc,"https://")&&!starts_with_k(loc,"http://"))return 0;if(!http_join_url(http_final,loc,out)||!http_authority(out,host,authority,port,&rest))return 0;return 1;}
static unsigned wb_links(unsigned *a,unsigned *b,unsigned cap){unsigned count=0;char url[4096];for(unsigned i=http_body;i<http_n&&count<cap;i++){if(http_buf[i]!='<')continue;if(http_prefix(http_buf+i,http_n-i,"<!--")){i+=4;while(i<http_n&&!http_prefix(http_buf+i,http_n-i,"-->"))i++;if(i<http_n)i+=2;continue;}unsigned end=wb_tag_end(i+1);if(end>=http_n)break;if(http_tag_at(i+1,"script")||http_tag_at(i+1,"style")){const char *close=http_tag_at(i+1,"script")?"/script":"/style";i=end;while(++i<http_n)if(http_buf[i]=='<'&&http_tag_at(i+1,close)){i=wb_tag_end(i+1);break;}continue;}if(http_tag_at(i+1,"a")&&wb_href(i+2,end,&a[count],&b[count])&&wb_link_url(a[count],b[count],url))count++;i=end;}return count;}
static int wb_choose_link(char *out){unsigned a[32],b[32],n=wb_links(a,b,32),sel=0,top=0;char url[4096];for(;;){ex_screen(" MiOS LITE | ENLACES DE LA PAGINA");ex_text(2,0,80,n?"Enlaces HTTP(S) disponibles (maximo 32).":"No hay enlaces compatibles.",ui_attr);for(unsigned y=0;y<16&&top+y<n;y++){unsigned j=top+y;wb_link_url(a[j],b[j],url);ex_text(y+4,1,78,url,j==sel?0x1e:ui_attr);}ex_text(24,0,80," Flechas: elegir | Enter: abrir enlace | Esc/F10: volver",0x1f);int k=ex_key();if(k==27||k==309)return 0;if(k==256&&sel)sel--;if(k==257&&sel+1<n)sel++;if(k==310)sel=sel>16?sel-16:0;if(k==311&&n)sel=sel+16<n?sel+16:n-1;if(sel<top)top=sel;if(sel>=top+16)top=sel-15;if(k==10&&n)return wb_link_url(a[sel],b[sel],out);}}
static int wb_address(char *url,const char *input){unsigned n=k_strlen(input);if(!n||n>=4087)return 0;if(str_eq_k(input,"host")||str_eq_k(input,"pc8223")||str_eq_k(input,"hostpage")){cpy_k(url,HTTP_HOST_PAGE,4096);return 1;}if(starts_with_k(input,"https://")||starts_with_k(input,"http://")){cpy_k(url,input,4096);return 1;}for(unsigned i=0;i<n;i++)if(wb_space((unsigned char)input[i]))return 0;cpy_k(url,"https://",4096);cpy_k(url+8,input,4088);return 1;}
/* Console CP437 -> UTF-8 -> URL form encoding. No truncated query. */
static const uint16_t wb_cp437[128]={
    0x00c7,0x00fc,0x00e9,0x00e2,0x00e4,0x00e0,0x00e5,0x00e7,
    0x00ea,0x00eb,0x00e8,0x00ef,0x00ee,0x00ec,0x00c4,0x00c5,
    0x00c9,0x00e6,0x00c6,0x00f4,0x00f6,0x00f2,0x00fb,0x00f9,
    0x00ff,0x00d6,0x00dc,0x00a2,0x00a3,0x00a5,0x20a7,0x0192,
    0x00e1,0x00ed,0x00f3,0x00fa,0x00f1,0x00d1,0x00aa,0x00ba,
    0x00bf,0x2310,0x00ac,0x00bd,0x00bc,0x00a1,0x00ab,0x00bb,
    0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,
    0x2555,0x2563,0x2551,0x2557,0x255d,0x255c,0x255b,0x2510,
    0x2514,0x2534,0x252c,0x251c,0x2500,0x253c,0x255e,0x255f,
    0x255a,0x2554,0x2569,0x2566,0x2560,0x2550,0x256c,0x2567,
    0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256b,
    0x256a,0x2518,0x250c,0x2588,0x2584,0x258c,0x2590,0x2580,
    0x03b1,0x00df,0x0393,0x03c0,0x03a3,0x03c3,0x00b5,0x03c4,
    0x03a6,0x0398,0x03a9,0x03b4,0x221e,0x03c6,0x03b5,0x2229,
    0x2261,0x00b1,0x2265,0x2264,0x2320,0x2321,0x00f7,0x2248,
    0x00b0,0x2219,0x00b7,0x221a,0x207f,0x00b2,0x25a0,0x00a0
};
static int wb_query_encode(char *out,unsigned cap,const char *prefix,const char *input){
    const char *hex="0123456789ABCDEF";unsigned n=0;int nonblank=0;
    if(!cap)return 0;out[0]=0;
    for(;*prefix;prefix++){if(n+1>=cap)goto bad;out[n++]=*prefix;}
    for(;*input;input++){
        unsigned c=(unsigned char)*input,b[3],z=0;
        if(c<32||c==127)goto bad;
        if(c!=' ')nonblank=1;
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~'||c==' '){
            if(n+1>=cap)goto bad;out[n++]=c==' '?'+':c;continue;
        }
        if(c>=128)c=wb_cp437[c-128];
        if(c<128){b[z++]=c;}else if(c<2048){b[z++]=0xc0|(c>>6);b[z++]=0x80|(c&63);}else{b[z++]=0xe0|(c>>12);b[z++]=0x80|((c>>6)&63);b[z++]=0x80|(c&63);}
        for(unsigned j=0;j<z;j++){if(cap-n<=3)goto bad;out[n++]='%';out[n++]=hex[b[j]>>4];out[n++]=hex[b[j]&15];}
    }
    if(!nonblank)goto bad;out[n]=0;return 1;
 bad:out[0]=0;return 0;
}
static int wb_query(char *url,const char *prefix,const char *input){return wb_query_encode(url,4096,prefix,input);}
/* Strict, bounded Content-Type check: a single HTML MIME field. */
static int sc_html_header(const unsigned char *buf,unsigned end){
    unsigned seen=0,html=0;
    for(unsigned i=0;i<end;){unsigned e=i;while(e<end&&buf[e]!=10)e++;unsigned z=e;if(z>i&&buf[z-1]==13)z--;unsigned j=i;while(j<z&&buf[j]!=':')j++;
        if(j<z&&http_token(buf+i,j-i,"content-type")){
            if(seen++)return 0;unsigned a=j+1;while(a<z&&(buf[a]==' '||buf[a]==9))a++;unsigned b=a;while(b<z&&buf[b]!=';'&&buf[b]!=' '&&buf[b]!=9)b++;
            html=http_token(buf+a,b-a,"text/html")||http_token(buf+a,b-a,"application/xhtml+xml");
            while(b<z&&(buf[b]==' '||buf[b]==9))b++;if(b<z&&buf[b]!=';')return 0;
        }i=e+1;
    }return seen==1&&html;
}
/* Pure classification: 0 complete, 1 blocked, 2 HTTP error, 3 redirect,
   4 no authenticated complete response, 5 non-HTML or empty. */
static unsigned sc_kind(int ok,int secure,unsigned code,int same,int blocked,int html,int body){
    if(!ok||!secure)return 4;if(blocked||code==403||code==429)return 1;if(code!=200)return 2;if(!same)return 3;if(!html||!body)return 5;return 0;
}
static void sc_query_test(void){
    char o[128];unsigned passed=0,total=0;
#define SCT(name,expr) do{total++;if(expr){passed++;vga_print("[OK] ");}else vga_print("[ERROR] ");vga_print(name "\n");}while(0)
    SCT("ASCII y espacios",wb_query_encode(o,sizeof o,"q=","sistema operativo")&&str_eq_k(o,"q=sistema+operativo"));
    SCT("Enie minuscula",wb_query_encode(o,sizeof o,"q=","ni\244o")&&str_eq_k(o,"q=ni%C3%B1o"));
    SCT("Enie mayuscula",wb_query_encode(o,sizeof o,"q=","\245")&&str_eq_k(o,"q=%C3%91"));
    SCT("Acentos CP437",wb_query_encode(o,sizeof o,"q=","\240\202\241\242\243")&&str_eq_k(o,"q=%C3%A1%C3%A9%C3%AD%C3%B3%C3%BA"));
    SCT("Grado y negacion",wb_query_encode(o,sizeof o,"q=","\370\252")&&str_eq_k(o,"q=%C2%B0%C2%AC"));
    SCT("Separadores codificados",wb_query_encode(o,sizeof o,"q=","a&b=+%#|")&&str_eq_k(o,"q=a%26b%3D%2B%25%23%7C"));
    SCT("Unicode de tres bytes",wb_query_encode(o,sizeof o,"q=","\263")&&str_eq_k(o,"q=%E2%94%82"));
    SCT("Consulta vacia",!wb_query_encode(o,sizeof o,"q=","")&&!o[0]&&!wb_query_encode(o,sizeof o,"q=","  ")&&!o[0]);
    SCT("Control rechazado",!wb_query_encode(o,sizeof o,"q=","a\r")&&!o[0]);
    SCT("Limite exacto",wb_query_encode(o,9,"q=","\244")&&str_eq_k(o,"q=%C3%B1"));
    SCT("Sin truncamiento",!wb_query_encode(o,8,"q=","\244")&&!o[0]);
    SCT("Prefijo excedido",!wb_query_encode(o,2,"q=","a")&&!o[0]);
    static const unsigned char html[]="HTTP/1.1 200 OK\r\nContent-Type: Text/HTML; charset=UTF-8\r\n\r\n";
    static const unsigned char pdf[]="HTTP/1.1 200 OK\r\nContent-Type: application/pdf\r\nX-Note: text/html\r\n\r\n";
    static const unsigned char dup[]="Content-Type: text/html\r\nContent-Type: text/html\r\n\r\n";
    SCT("MIME HTML valido",sc_html_header(html,sizeof html-1));
    SCT("MIME ajeno y duplicado rechazados",!sc_html_header(pdf,sizeof pdf-1)&&!sc_html_header(dup,sizeof dup-1));
    SCT("Respuesta valida",sc_kind(1,1,200,1,0,1,1)==0);
    SCT("Bloqueo o CAPTCHA",sc_kind(1,1,429,1,0,1,1)==1&&sc_kind(1,1,200,1,1,1,1)==1);
    SCT("Error y redireccion",sc_kind(1,1,503,1,0,1,1)==2&&sc_kind(1,1,200,0,0,1,1)==3);
    SCT("Respuesta incompleta o no HTML",sc_kind(0,1,200,1,0,1,1)==4&&sc_kind(1,0,200,1,0,1,1)==4&&sc_kind(1,1,200,1,0,0,1)==5&&sc_kind(1,1,200,1,0,1,0)==5);
#undef SCT
    vga_print("Scholar diagnostico local: ");info_num(passed);vga_putc('/');info_num(total);vga_putc('\n');
}
/* Scholar: manual queries, bounded result selector, no automatic retries. */
static int sc_class(unsigned p,unsigned end,const char *name){
    while(p<end){
        while(p<end&&wb_space(http_buf[p]))p++;
        unsigned s=p;while(p<end&&!wb_space(http_buf[p])&&http_buf[p]!='=')p++;
        if(p==s){p++;continue;}
        int cls=http_token(http_buf+s,p-s,"class");
        while(p<end&&wb_space(http_buf[p]))p++;
        if(p==end||http_buf[p]!='=')continue;
        p++;while(p<end&&wb_space(http_buf[p]))p++;
        if(p==end)break;
        unsigned q=http_buf[p],a=p;if(q=='\''||q=='"'){a=++p;while(p<end&&http_buf[p]!=q)p++;if(p==end)return 0;}
        else {while(p<end&&!wb_space(http_buf[p]))p++;}
        if(cls){for(unsigned i=a;i<p;){while(i<p&&wb_space(http_buf[i]))i++;unsigned j=i;while(i<p&&!wb_space(http_buf[i]))i++;if(i>j&&http_token(http_buf+j,i-j,name))return 1;}}
        if(q=='\''||q=='"')p++;
    }return 0;
}
static int sc_page(const char *url){return starts_with_k(url,"https://scholar.google.com/scholar?")||str_eq_k(url,"https://scholar.google.com/scholar");}
static int sc_blocked(void){return http_code==403||http_code==429||sc_evidence(http_buf,http_body,http_n,SC_MARKER_COUNT)!=0;}
typedef struct {unsigned a,b,t,e;} sc_result;
/* Only H3 elements marked gs_rt; keep headings separate from valid title links. */
static unsigned sc_scan(sc_result *out,unsigned cap,unsigned *headings){
    unsigned n=0,begin=0,a=0,b=0;int in=0,linked=0;char url[4096];*headings=0;
    for(unsigned i=http_body;i<http_n;i++){
        if(http_buf[i]!='<')continue;
        if(http_prefix(http_buf+i,http_n-i,"<!--")){i+=4;while(i<http_n&&!http_prefix(http_buf+i,http_n-i,"-->"))i++;if(i<http_n)i+=2;continue;}
        unsigned end=wb_tag_end(i+1);if(end>=http_n)break;
        if(http_tag_at(i+1,"script")||http_tag_at(i+1,"style")){const char *close=http_tag_at(i+1,"script")?"/script":"/style";i=end;while(++i<http_n)if(http_buf[i]=='<'&&http_tag_at(i+1,close)){i=wb_tag_end(i+1);break;}continue;}
        if(http_tag_at(i+1,"h3")){in=sc_class(i+3,end,"gs_rt");begin=end+1;linked=0;}
        else if(in&&http_tag_at(i+1,"/h3")){(*headings)++;if(linked&&n<cap){out[n].a=a;out[n].b=b;out[n].t=begin;out[n].e=i;n++;}in=0;}
        else if(in&&!linked&&n<cap&&http_tag_at(i+1,"a")&&wb_href(i+2,end,&a,&b)&&wb_link_url(a,b,url)&&starts_with_k(url,"https://"))linked=1;
        i=end;
    }return n;
}
static void sc_title(unsigned a,unsigned b,char *out,unsigned cap){
    unsigned n=0;if(!cap)return;
    for(unsigned i=a;i<b&&n+1<cap;i++){
        unsigned c=http_buf[i];if(c=='<'){unsigned end=wb_tag_end(i+1);if(end>=b)break;i=end;continue;}
        if(c=='&'){unsigned old=i;c=http_entity(&i);if(i>=b){i=old;c='&';}}
        else if(c>=194&&c<=244){unsigned need=c<224?1:c<240?2:3,v=c&(need==1?31:need==2?15:7),j=0;while(j<need&&i+1+j<b&&(http_buf[i+1+j]&192)==128){v=(v<<6)|(http_buf[i+1+j]&63);j++;}if(j==need){i+=j;c=v;}else c='?';}
        if(wb_space(c)||c==160){if(!n||out[n-1]==' ')continue;c=' ';}
        out[n++]=http_glyph(c);
    }while(n&&out[n-1]==' ')n--;out[n]=0;
}
static unsigned sc_current(int same){return sc_kind(http_ok,http_secure,http_code,same,sc_blocked(),sc_html_header(http_buf,http_body),http_n>http_body);}
static const char *sc_state(unsigned headings,unsigned links,unsigned kind){
    if(kind==1)return "Scholar: acceso restringido o verificacion requerida.";
    if(kind==2)return "Scholar: error HTTP; no son resultados.";
    if(kind==3)return "Scholar: redireccion a otra pagina; resultados no confirmados.";
    if(kind==4)return "Scholar: respuesta incompleta o HTTPS no validado.";
    if(kind==5)return "Scholar: respuesta vacia o MIME no HTML.";
    if(links)return "Scholar: titulos con enlace HTTPS detectados (F7).";
    if(headings)return "Scholar: titulos detectados sin enlace HTTPS compatible.";
    return "Scholar: sin titulos reconocidos; no confirma ausencia de resultados.";
}
static void sc_number(unsigned y,const char *label,unsigned value){char b[11];unsigned n=0;do{b[n++]='0'+value%10;value/=10;}while(value);for(unsigned i=0;i<n/2;i++){char c=b[i];b[i]=b[n-1-i];b[n-1-i]=c;}b[n]=0;ex_text(y,0,49,label,ui_attr);ex_text(y,50,30,b,ui_attr);}
static void sc_evidence_test(void){
    unsigned pass=0,total=0;
#define SET(l,e) do{int ok=!!(e);pass+=ok;total++;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l "\n");}while(0)
    static const unsigned char normal[]="<html><h3 class=gs_rt>Articulo</h3></html>";
    static const unsigned char js[]="<noscript>Enable JavaScript to continue</noscript>";
    static const unsigned char cap[]="<form id=\"captcha-form\">";
    static const unsigned char both[]="Verifying your request id='captcha-form'";
    SET("HTML normal sin marca",!sc_evidence(normal,0,sizeof normal-1,SC_MARKER_COUNT));
    SET("Marca JavaScript exacta",sc_evidence(js,0,sizeof js-1,SC_MARKER_COUNT)==(1u<<3));
    SET("Marca CAPTCHA exacta",sc_evidence(cap,0,sizeof cap-1,SC_MARKER_COUNT)==(1u<<11));
    SET("Dos marcas independientes",sc_evidence(both,0,sizeof both-1,SC_MARKER_COUNT)==((1u<<4)|(1u<<12)));
    SET("Limite de marcas generales",!sc_evidence(cap,0,sizeof cap-1,SC_COMMON_MARKERS));
    SET("Cuerpo vacio o fuera de rango",!sc_evidence(js,8,8,SC_MARKER_COUNT)&&!sc_evidence(js,9,8,SC_MARKER_COUNT));
    SET("Sin lectura de marca truncada",!sc_evidence(js,0,20,SC_MARKER_COUNT));
    SET("Conserva restriccion HTTP",sc_kind(1,1,403,1,0,1,1)==1&&sc_kind(1,1,429,1,0,1,1)==1);
#undef SET
    vga_print("Scholar evidencia local: ");info_num(pass);vga_putc('/');info_num(total);vga_putc('\n');
}
static void sc_evidence_view(void){
    unsigned mask=sc_evidence(http_buf,http_body,http_n,SC_MARKER_COUNT),y=5;
    ex_screen(" MiOS LITE | SCHOLAR - EVIDENCIA DEL DIAGNOSTICO");
    sc_number(2,"HTTP codigo:",http_code);
    ex_text(3,0,80,"Marcas literales encontradas en el cuerpo HTML:",ui_attr);
    for(unsigned j=0;j<SC_MARKER_COUNT;j++)if(mask&(1u<<j))ex_text(y++,0,80,sc_markers[j],ui_attr);
    if(!mask)ex_text(y,0,80,"Ninguna marca literal conocida.",ui_attr);
    ex_text(20,0,80,"Una marca puede estar en codigo inactivo; no prueba un CAPTCHA visible.",0x0e);
    ex_text(21,0,80,"Solo inspeccion local. No se ejecutan scripts ni se envia otra consulta.",ui_attr);
    ex_text(24,0,80," Pulsa una tecla para regresar al diagnostico",0x1f);ex_key();
}
static void sc_report(unsigned headings,unsigned links,unsigned kind){
    ex_screen(" MiOS LITE | GOOGLE ACADEMICO - DIAGNOSTICO");
    ex_text(2,0,80,sc_state(headings,links,kind),0x1e);
    ex_text(4,0,80,"URL final:",ui_attr);ex_text(5,0,80,http_final,ui_attr);
    sc_number(7,"HTTP codigo:",http_code);
    sc_number(8,"Bytes del cuerpo recibido:",http_n>=http_body?http_n-http_body:0);
    sc_number(9,"Redirecciones:",http_redirects);
    if(kind){ex_text(10,0,80,"Titulos gs_rt: NO ANALIZADOS (restriccion/error).",ui_attr);ex_text(11,0,80,"Enlaces: NO ANALIZADOS.",ui_attr);}
    else{sc_number(10,"Titulos HTML gs_rt detectados:",headings);sc_number(11,"Titulos con enlace HTTPS (maximo 32):",links);}
    ex_text(13,0,80,http_ok&&http_secure?"HTTPS: respuesta completa y TLS validado.":"HTTPS: respuesta no confirmada.",ui_attr);
    ex_text(15,0,80,"Consulta directa, sin intermediario ni reintentos automaticos.",ui_attr);
    if(kind){ex_text(17,0,80,"Sin publicaciones confirmadas. Acciones de pagina deshabilitadas.",0x0e);ex_text(19,0,80,"No ingreses credenciales ni intentes evitar verificaciones.",ui_attr);}
    else{ex_text(17,0,80,"F7 en visor: titulos con enlace. No ejecuta scripts externos.",ui_attr);ex_text(19,0,80,"Los titulos detectados no equivalen a articulos descargados.",ui_attr);}
    ex_text(24,0,80," F6: evidencia | Enter: respuesta textual | Esc: volver",0x1f);
}
static int sc_choose(char *out){
    sc_result r[32];unsigned h=0,n=sc_scan(r,32,&h),sel=0,top=0;char label[79],url[4096];
    for(;;){ex_screen(" MiOS LITE | GOOGLE ACADEMICO - PUBLICACIONES");
        ex_text(2,0,80,n?"Titulos con enlace HTTPS (maximo 32).":"No se detectaron titulos con enlace HTTPS.",ui_attr);
        for(unsigned y=0;y<8&&top+y<n;y++){unsigned j=top+y;sc_title(r[j].t,r[j].e,label,sizeof label);ex_text(4+y*2,1,78,label[0]?label:"(Titulo sin texto)",j==sel?0x1e:ui_attr);if(wb_link_url(r[j].a,r[j].b,url))ex_text(5+y*2,3,76,url,ui_attr);}
        ex_text(22,0,80,"F8: todos los enlaces (PDF/HTML si existen)",ui_attr);
        ex_text(24,0,80," Flechas: elegir | Enter: abrir titulo | Esc/F10: volver",0x1f);
        int k=ex_key();if(k==27||k==309)return 0;if(k==307)return wb_choose_link(out);
        if(k==256&&sel)sel--;if(k==257&&sel+1<n)sel++;if(k==310)sel=sel>8?sel-8:0;if(k==311&&n)sel=sel+8<n?sel+8:n-1;
        if(sel<top)top=sel;if(sel>=top+8)top=sel-7;if(k==10&&n)return wb_link_url(r[sel].a,r[sel].b,out);
    }
}

/* Inert forms: local preview and read-only inspection of received HTML. */
static const char mf_demo_html[]="<html><body><form action='/buscar' method='get'><input type='search' name='q'><input name='autor'><input type='submit'></form></body></html>";
static int mf_view(mf_doc *d,int local,const char *base,char *out){
 unsigned sel=0,field=0;char query[4096],input[80];const char *msg=local==1?"Laboratorio local. F5 prepara consulta sin enviarla.":local==2?"Prueba HTTPS publica. No escribas datos personales.":local==3?"Busqueda publica: F5 revisa destino antes de enviar.":"Inspeccion de HTML recibido. No se envian datos.";
 for(;;){int edit=local==1||(local>1&&d->count&&!d->flags&&ms_url(base,&d->form[sel],query,sizeof query));ex_screen(" MiOS LITE | FORMULARIOS DE TEXTO");ex_text(2,0,80,msg,ui_attr);if(!d->count)ex_text(4,0,80,"No se detectaron formularios en el limite de lectura.",ui_attr);else{mf_form *f=&d->form[sel];ex_text(4,0,12,"Formulario",ui_attr);char num[4]={(char)('1'+sel),'/',(char)('0'+d->count),0};ex_text(4,12,4,num,ui_attr);ex_text(5,0,10,"Metodo:",ui_attr);ex_text(5,10,20,f->method,ui_attr);ex_text(6,0,10,"Accion:",ui_attr);ex_text(6,10,69,f->action[0]?f->action:"(documento actual)",ui_attr);
 if(d->flags||f->flags||(local>1&&!edit))ex_text(8,0,80,"[!] Perfil no compatible o sensible; sin edicion ni envio.",0x0e);else ex_text(8,0,80,edit?"Campos de texto: Enter para editar":"Campos de texto detectados (solo lectura)",ui_attr);
 for(unsigned i=0;i<f->count;i++){unsigned a=(edit&&i==field)?0x1e:ui_attr;ex_text(10+i,1,32,f->field[i].name,a);ex_text(10+i,35,44,edit?f->field[i].value:"[texto]",a);}
 }
 ex_text(24,0,80,edit?" Izq/Der: form | Arr/Ab: campo | Enter editar | F2 limpia | F5 vista | Esc":" Izq/Der: formulario | Esc/F10: volver | Sin envio ni JavaScript",0x1f);
 int k=ex_key();if(k==27||k==309)break;if(!d->count)continue;mf_form *f=&d->form[sel];if(k==258&&sel){sel--;field=0;}else if(k==259&&sel+1<d->count){sel++;field=0;}else if(k==256&&field)field--;else if(k==257&&field+1<f->count)field++;else if(edit&&!d->flags&&!f->flags&&f->count&&k==10){if(ex_input("Nuevo valor ASCII (Esc cancela):",input,sizeof input)){int valid=1;for(unsigned j=0;input[j];j++)if((unsigned char)input[j]>126||(unsigned char)input[j]<32)valid=0;if(valid)cpy_k(f->field[field].value,input,sizeof f->field[field].value);else msg="Solo ASCII en este laboratorio.";}}else if(edit&&k==301&&!d->flags&&!f->flags&&f->count)f->field[field].value[0]=0;else if(local==1&&k==304&&!d->flags&&mf_query(f,query,sizeof query)){ex_screen(" MiOS LITE | CONSULTA GET LOCAL (NO ENVIADA)");for(unsigned i=0,pos=0;query[pos]&&i<16;i++){ex_text(3+i,0,79,query+pos,ui_attr);unsigned n=k_strlen(query+pos);pos+=n>79?79:n;}ex_text(24,0,80," Pulsa una tecla para volver. Sin red.",0x1f);ex_key();}
 else if(local>1&&edit&&k==304&&ms_url(base,f,query,sizeof query)){
  ex_screen(" MiOS LITE | CONFIRMAR GET HTTPS");ex_text(2,0,80,"Datos publicos: se enviaran a esta direccion. No claves ni datos privados.",ui_attr);
  for(unsigned i=0,pos=0;query[pos]&&i<20;i++){ex_text(3+i,0,79,query+pos,ui_attr);unsigned n=k_strlen(query+pos);pos+=n>79?79:n;}
  ex_text(24,0,80," Enter: enviar UNA consulta | Esc: cancelar | Sin redireccion automatica",0x1f);
  if(ex_key()==10){cpy_k(out,query,4096);ui_home();return 1;}
 }
 }
 ui_home();return 0;
}
static void mf_demo(void){mf_doc d;mf_parse((const unsigned char*)mf_demo_html,sizeof mf_demo_html-1,&d);mf_view(&d,1,0,0);}
static void mf_test(void){unsigned pass=0;mf_doc d;char q[128];
#define MF_TEST(label,cond) do{int ok=!!(cond);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');}while(0)
#define MF_PARSE(s) mf_parse((const unsigned char*)(s),sizeof(s)-1,&d)
 MF_PARSE(mf_demo_html);MF_TEST("Formulario GET y dos campos",d.count==1&&!d.flags&&!d.form[0].flags&&d.form[0].count==2);
 cpy_k(d.form[0].field[0].value,"sistemas & red",80);MF_TEST("Codificacion GET",mf_query(&d.form[0],q,sizeof q)&&str_eq_k(q,"q=sistemas+%26+red&autor="));
 MF_TEST("Limite de salida",!mf_query(&d.form[0],q,8)&&!q[0]);
 MF_PARSE("<!-- <form></form> --><SCRIPT>'<form></form>'</SCRIPT><FORM METHOD=GET><INPUT TYPE=search NAME=q></FORM>");MF_TEST("Comentarios, scripts y mayusculas",d.count==1&&!d.flags&&d.form[0].count==1);
 MF_PARSE("<form><input type=password name=p value=secret><input type=hidden name=x></form>");MF_TEST("Campos sensibles no almacenados",d.count==1&&d.form[0].flags&MF_SENSITIVE&&d.form[0].count==0&&!mf_query(&d.form[0],q,sizeof q));
 MF_PARSE("<form method=post><input name=q></form>");MF_TEST("POST no compatible",d.form[0].flags&MF_UNSUPPORTED);
 MF_PARSE("<form><input name=q name=x></form>");MF_TEST("Atributos duplicados rechazados",d.form[0].flags&MF_MALFORMED);
 MF_PARSE("<form><input name=q>");MF_TEST("HTML truncado",d.flags&MF_MALFORMED);
 MF_PARSE("<form><input name=q></form><form><input name=b></form>");MF_TEST("Dos formularios",d.count==2&&!d.flags);
 MF_PARSE("<form><input name=q disabled><input name=x></form>");MF_TEST("Campo deshabilitado omitido",d.form[0].count==1&&str_eq_k(d.form[0].field[0].name,"x"));
 MF_PARSE("<form><input name=a><input name=b><input name=c><input name=d><input name=e><input name=f><input name=g><input name=h><input name=i></form>");MF_TEST("Limite de ocho campos",d.form[0].count==8&&d.form[0].flags&MF_LIMIT);
#undef MF_PARSE
#undef MF_TEST
 info_field("Formularios: ",pass,"/11");
}
/* Read-only projection. No network, values, cookies or script execution. */
static void md_web(void){
 if(!http_ok||http_code!=200||http_body>=http_n||wb_challenge(http_body)||(sc_page(http_final)&&sc_blocked())||wb_account_url(http_final)||(!http_contains(0,http_body,"text/html")&&!http_contains(0,http_body,"application/xhtml+xml"))){ex_screen(" MiOS LITE | DOM DE TEXTO");ex_text(3,0,80,"Respuesta HTML no disponible o restringida.",ui_attr);ex_key();return;}
 md_doc d;md_parse(http_buf+http_body,http_n-http_body,&d,0);unsigned sel=0,top=0;
 for(;;){ex_screen(" MiOS LITE | DOM DE TEXTO (SOLO LECTURA)");ex_text(2,0,80,(d.flags&~MD_TEXT_CLIPPED)?"Vista parcial: limites o HTML no compatible.":(d.flags&MD_TEXT_CLIPPED)?"Elementos compatibles; texto abreviado a 39 caracteres.":"Elementos compatibles; scripts y valores de campos omitidos.",ui_attr);
  ex_text(4,0,18,"ETIQUETA",0x1f);ex_text(4,18,24,"ID",0x1f);ex_text(4,42,38,"TEXTO",0x1f);
  for(unsigned j=0;j<12&&top+j<d.count;j++){md_node *x=&d.node[top+j];unsigned a=top+j==sel?0x1e:ui_attr;ex_text(5+j,0,18,x->tag,a);ex_text(5+j,18,24,x->id,a);ex_text(5+j,42,38,x->text,a);}
  if(d.count){md_node *x=&d.node[sel];ex_text(18,0,80,"Elemento seleccionado:",0x1f);ex_text(19,0,80,x->text,ui_attr);ex_text(20,0,80,x->attr,ui_attr);}else ex_text(6,0,80,"No hay elementos compatibles.",ui_attr);
  ex_text(24,0,80," Flechas: seleccionar | Esc/F10: volver | Sin JS ni envio",0x1f);int k=ex_key();if(k==27||k==309)break;if(k==256&&sel)sel--;if(k==257&&sel+1<d.count)sel++;if(sel<top)top=sel;if(sel>=top+12)top=sel-11;
 }
}
static int mf_web(char *out){if(!http_ok||http_code!=200||http_body>=http_n||wb_challenge(http_body)||(sc_page(http_final)&&sc_blocked())||wb_account_url(http_final)){vga_print("[AVISO] Respuesta ausente, bloqueada o no compatible.\n");return 0;}if(!http_contains(0,http_body,"text/html")&&!http_contains(0,http_body,"application/xhtml+xml")){vga_print("[AVISO] Respuesta no identificada como HTML.\n");return 0;}mf_doc d;mf_parse(http_buf+http_body,http_n-http_body,&d);return mf_view(&d,out?3:0,http_final,out);}

static int ms_fetch(const char *url){http_redirects=0;http_location[0]=0;cpy_k(http_final,url,4096);return http_fetch_once(http_final,0);}
static void mf_net(void){
 static const char demo[]="<form action='/get' method='get'><input name='q'><input name='autor'></form>";
 mf_doc d;char url[4096];if(!ready){vga_print("Ejecuta connect primero.\n");return;}
 mf_parse((const unsigned char*)demo,sizeof demo-1,&d);
 if(!mf_view(&d,2,"https://httpbingo.org/",url))return;
 if(!ms_fetch(url)){vga_print("Fallo de consulta GET.\n");return;}
 vga_print("HTTP ");info_num(http_code);vga_putc('\n');
 if(http_code==200)http_view(http_body,0);
 else vga_print("Respuesta no 200. No se siguen redirecciones.\n");
}
static void ms_test(void){unsigned pass=0;ms_cookie c;char hdr[256],url[256];mf_doc d;
#define MS_T(label,cond) do{int ok=!!(cond);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');}while(0)
 const char *sample="sid=abc123; Secure; HttpOnly; Path=/";
 MS_T("Cookie temporal valida",ms_parse(&c,"example.org",sample));
 MS_T("Mismo host HTTPS",ms_header(&c,"EXAMPLE.ORG",1,hdr,sizeof hdr)&&str_eq_k(hdr,"Cookie: sid=abc123\r\n"));
 MS_T("Otro dominio rechazado",!ms_header(&c,"other.org",1,hdr,sizeof hdr));
 MS_T("Subdominio rechazado",!ms_header(&c,"a.example.org",1,hdr,sizeof hdr));
 MS_T("HTTP rechazado",!ms_header(&c,"example.org",0,hdr,sizeof hdr));
 MS_T("Limite cabecera",!ms_header(&c,"example.org",1,hdr,8)&&!hdr[0]);
 MS_T("Domain rechazado",!ms_parse(&c,"example.org","sid=x; Secure; HttpOnly; Path=/; Domain=example.org"));
 MS_T("CRLF rechazado",!ms_parse(&c,"example.org","sid=x\r\nX: y; Secure; HttpOnly; Path=/"));
 MS_T("Persistencia rechazada",!ms_parse(&c,"example.org","sid=x; Secure; HttpOnly; Path=/; Max-Age=10"));
 MS_T("Path no compatible",!ms_parse(&c,"example.org","sid=x; Secure; HttpOnly; Path=/foo"));
 MS_T("Limpieza",ms_parse(&c,"example.org",sample)&&(mf_zero(&c,sizeof c),!ms_header(&c,"example.org",1,hdr,sizeof hdr)));
 mf_parse((const unsigned char*)mf_demo_html,sizeof mf_demo_html-1,&d);cpy_k(d.form[0].field[0].value,"sistemas & red",80);
 MS_T("GET HTTPS mismo host",ms_url("https://example.org/index",&d.form[0],url,sizeof url)&&str_eq_k(url,"https://example.org/buscar?q=sistemas+%26+red&autor="));
 MS_T("GET HTTP rechazado",!ms_url("http://example.org/",&d.form[0],url,sizeof url));
 cpy_k(d.form[0].action,"//other.org/search",160);MS_T("Destino externo rechazado",!ms_url("https://example.org/",&d.form[0],url,sizeof url));
 cpy_k(d.form[0].action,"/buscar",160);cpy_k(d.form[0].field[1].name,"password",40);MS_T("Campo no permitido",!ms_url("https://example.org/",&d.form[0],url,sizeof url));
#undef MS_T
 info_field("Sesion/GET local: ",pass,"/15");
}

static void mc_net(void){
 ms_cookie c;mf_zero(&c,sizeof c);
 if(!ready){vga_print("Ejecuta connect primero.\n");return;}
 ex_screen(" MiOS LITE | PRUEBA DE SESION HTTPS");
 ex_text(3,0,80,"HTTPBingo: se enviara solo una cookie publica de prueba.",ui_attr);
 ex_text(5,0,80,"Sin cuentas, sin datos privados, sin redirecciones.",ui_attr);
 ex_text(24,0,80," Enter: probar | Esc: cancelar",0x1f);
 if(ex_key()!=10){ui_home();return;}ui_home();
 unsigned pass=0;http_redirects=0;http_location[0]=0;
 cpy_k(http_final,MC_SET,4096);
 if(!http_fetch_cookie(http_final,0,0)||!mc_read(&c,http_buf,http_body,MC_HOST,http_secure,http_code)){vga_print("[ERROR] Set-Cookie ausente o incompatible.\n");goto end;}
 vga_print("[OK] Cookie recibida por HTTPS\n");pass++;
 cpy_k(http_final,MC_URL,4096);
 if(!http_fetch_cookie(http_final,0,&c)||http_code!=200||!mc_echo(http_buf+http_body,http_n-http_body,1)){vga_print("[ERROR] El servidor no confirmo la cookie.\n");goto end;}
 vga_print("[OK] Cookie reenviada y confirmada\n");pass++;
 mf_zero(&c,sizeof c);
 if(!http_fetch_cookie(http_final,0,0)||http_code!=200||!mc_echo(http_buf+http_body,http_n-http_body,0)){vga_print("[ERROR] No se pudo verificar sesion limpia.\n");goto end;}
 vga_print("[OK] Nueva consulta sin cookie\n");pass++;
 end:mf_zero(&c,sizeof c);vga_print("Cookie de prueba descartada.\n");info_field("Sesion HTTPS: ",pass,"/3");
}
static void mc_test(void){unsigned pass=0;ms_cookie c;char hdr[256];
#define MC_T(label,cond) do{int ok=!!(cond);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');}while(0)
#define MC_R(s,host,tls,status) mc_read(&c,(const unsigned char*)(s),sizeof(s)-1,host,tls,status)
#define MC_GOOD "HTTP/1.1 200 OK\r\nSet-Cookie: mios_lite=argos18; Secure; HttpOnly; Path=/\r\n\r\n"
 MC_T("Cabecera HTTPS valida",MC_R(MC_GOOD,MC_HOST,1,200));
 MC_T("Envio solo a /cookies",mc_send(&c,MC_HOST,"/cookies",1,hdr,sizeof hdr)&&str_eq_k(hdr,"Cookie: mios_lite=argos18\r\n"));
 MC_T("Otro host rechazado",!mc_send(&c,"example.org","/cookies",1,hdr,sizeof hdr)&&!hdr[0]);
 MC_T("Ruta distinta rechazada",!mc_send(&c,MC_HOST,"/get",1,hdr,sizeof hdr));
 MC_T("HTTP rechazado",!mc_send(&c,MC_HOST,"/cookies",0,hdr,sizeof hdr));
 MC_T("Cabecera duplicada rechazada",!MC_R("HTTP/1.1 200 OK\r\nSet-Cookie: mios_lite=argos18; Secure; HttpOnly; Path=/\r\nSet-Cookie: x=y\r\n\r\n",MC_HOST,1,200));
 MC_T("Cuerpo no es cabecera",!MC_R(MC_GOOD "body",MC_HOST,1,200));
 MC_T("Redireccion rechazada",!MC_R(MC_GOOD,MC_HOST,1,302));
 MC_T("Recepcion HTTP rechazada",!MC_R(MC_GOOD,MC_HOST,0,200));
 MC_T("Otro origen rechazado",!MC_R(MC_GOOD,"example.org",1,200));
 MC_T("Cabecera truncada rechazada",!MC_R("HTTP/1.1 200 OK\r\nSet-Cookie: mios_lite=argos18; Secure; HttpOnly; Path=/\r\n",MC_HOST,1,200));
 MC_T("Plegado de cabecera rechazado",!MC_R("HTTP/1.1 200 OK\r\n Set-Cookie: mios_lite=argos18; Secure; HttpOnly; Path=/\r\n\r\n",MC_HOST,1,200));
 MC_T("Eco JSON exacto",mc_echo((const unsigned char*)"{\"mios_lite\": \"argos18\"}",sizeof("{\"mios_lite\": \"argos18\"}")-1,1));
 MC_T("Eco falso rechazado",!mc_echo((const unsigned char*)"{\"mios_lite\":\"otro\"}",sizeof("{\"mios_lite\":\"otro\"}")-1,1));
 MC_T("Sesion vacia",mc_echo((const unsigned char*)"{}",2,0)&&!mc_echo((const unsigned char*)"{}",2,1));
 MC_T("Limpieza",MC_R(MC_GOOD,MC_HOST,1,200)&&(mf_zero(&c,sizeof c),!mc_send(&c,MC_HOST,"/cookies",1,hdr,sizeof hdr)));
#undef MC_GOOD
#undef MC_R
#undef MC_T
 info_field("Sesion HTTPS local: ",pass,"/16");
}

static int mw_url_host(const char *url,char *host){char authority[260],port[6];const char *rest;return starts_with_k(url,"https://")&&http_authority(url,host,authority,port,&rest)&&str_eq_k(port,"443")&&!wb_account_url(url);}
static int mw_browser_fetch(mw_session *s,const char *url){
 char host[254];if(!mw_url_host(url,host)||!mw_match(s,host,1)){mw_clear(s);return http_fetch_policy(url,0,1);}
 http_redirects=0;http_location[0]=0;cpy_k(http_final,url,4096);
 if(!http_fetch_cookie_mode(http_final,0,s->cookie.name[0]?&s->cookie:0,1)){mw_clear(s);return 0;}
 if(http_redirect_code()){mw_clear(s);vga_print("Sesion cerrada: redireccion no seguida. Abre sin sesion.\n");return 0;}
 if(http_code!=200||wb_challenge(http_body)||(sc_page(http_final)&&sc_blocked())){mw_clear(s);return 1;}
 if(mw_receive(s,http_buf,http_body,host,1,http_code)<0)vga_print("Sesion cerrada: cookie fuera del perfil.\n");
 return 1;
}
static void mw_net(void){mw_session s;mw_clear(&s);unsigned pass=0;
 if(!ready){vga_print("Ejecuta connect primero.\n");return;}
 ex_screen(" MiOS LITE | PRUEBA SESION WEB");ex_text(3,0,80,"HTTPBingo: cookie publica de prueba. Sin cuentas ni redirecciones.",ui_attr);ex_text(24,0,80," Enter: probar | Esc: cancelar",0x1f);if(ex_key()!=10){ui_home();return;}ui_home();
 if(!mw_start(&s,MC_HOST)||!mw_browser_fetch(&s,MC_SET)||!mc_test_cookie(&s.cookie)){vga_print("[ERROR] Cookie de prueba no aceptada.\n");goto end;}
 vga_print("[OK] Cookie recibida por gestor web\n");pass++;
 if(!mw_browser_fetch(&s,MC_URL)||!s.host[0]||http_code!=200||!mc_echo(http_buf+http_body,http_n-http_body,1)){vga_print("[ERROR] Cookie no confirmada.\n");goto end;}
 vga_print("[OK] Cookie confirmada por el servidor\n");pass++;
 mw_clear(&s);if(!mw_browser_fetch(&s,MC_URL)||http_code!=200||!mc_echo(http_buf+http_body,http_n-http_body,0)){vga_print("[ERROR] Consulta limpia no confirmada.\n");goto end;}
 vga_print("[OK] Consulta sin cookie tras cerrar\n");pass++;
 end:mw_clear(&s);info_field("Sesion web HTTPS: ",pass,"/3");
}
static void md_clip_test(void){unsigned pass=0;md_doc d;
#define MDC(label,src,expr) do{static const char html[]=src;md_parse((const unsigned char*)html,sizeof html-1,&d,1);int ok=(expr);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');}while(0)
 MDC("Parrafo largo abreviado","<!doctype html><html><head><style>p{color:red}</style></head><body><p>ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefg</p><script src=/s.js></script></body></html>",d.flags==MD_TEXT_CLIPPED&&d.count==1&&mf_len(d.node[0].text)==39);
 MDC("Elemento siguiente conservado","<p>ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefg</p><p id='next'>OK</p>",d.flags==MD_TEXT_CLIPPED&&d.count==2&&md_same(d.node[1].text,"OK"));
 MDC("Truncado sigue rechazado","<p>ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefg",(d.flags&MD_BAD)!=0);
 MDC("ID duplicado sigue rechazado","<p id='x'>ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefg</p><p id='x'>OK</p>",(d.flags&MD_DUP)!=0);
#undef MDC
 info_field("DOM texto: ",pass,"/4");
}
static void mw_test(void){unsigned pass=0;mw_session s;char h[256];
#define MW_T(label,expr) do{int ok=(expr);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');}while(0)
#define MW_R(x,host,tls,code) mw_receive(&s,(const unsigned char*)(x),sizeof(x)-1,host,tls,code)
#define MW_GOOD "HTTP/1.1 200 OK\r\nSet-Cookie: study=argos; Secure; HttpOnly; Path=/\r\n\r\n"
#define MW_EMPTY "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n"
 MW_T("Origen explicito",mw_start(&s,"Example.org")&&mw_match(&s,"example.org",1));
 MW_T("Cookie valida",MW_R(MW_GOOD,"example.org",1,200)==1&&ms_header(&s.cookie,"example.org",1,h,sizeof h)&&str_eq_k(h,"Cookie: study=argos\r\n"));
 MW_T("Sin Set-Cookie conserva",MW_R(MW_EMPTY,"example.org",1,200)==0&&s.cookie.name[0]);
 MW_T("Otro dominio no recibe",!mw_match(&s,"other.org",1)&&!ms_header(&s.cookie,"other.org",1,h,sizeof h));
 MW_T("Subdominio no recibe",!mw_match(&s,"sub.example.org",1));
 MW_T("HTTP no recibe",!mw_match(&s,"example.org",0)&&!ms_header(&s.cookie,"example.org",0,h,sizeof h));
 MW_T("Redireccion limpia",MW_R(MW_GOOD,"example.org",1,302)<0&&!s.host[0]&&!s.cookie.name[0]);
 MW_T("Domain rechazado",mw_start(&s,"example.org")&&MW_R("HTTP/1.1 200 OK\r\nSet-Cookie: x=y; Secure; HttpOnly; Path=/; Domain=example.org\r\n\r\n","example.org",1,200)<0&&!s.host[0]);
 MW_T("Multiples cookies rechazadas",mw_start(&s,"example.org")&&MW_R("HTTP/1.1 200 OK\r\nSet-Cookie: x=y; Secure; HttpOnly; Path=/\r\nSet-Cookie: z=w; Secure; HttpOnly; Path=/\r\n\r\n","example.org",1,200)<0&&!s.host[0]);
 MW_T("Cabecera truncada rechazada",mw_start(&s,"example.org")&&MW_R("HTTP/1.1 200 OK\r\nSet-Cookie: x=y","example.org",1,200)<0&&!s.host[0]);
 MW_T("Reinicio descarta cookie",mw_start(&s,"example.org")&&MW_R(MW_GOOD,"example.org",1,200)==1&&mw_start(&s,"other.org")&&!s.cookie.name[0]);
 mw_clear(&s);MW_T("Limpieza completa",!s.host[0]&&!s.cookie.name[0]&&!s.cookie.value[0]);info_field("Sesion web local: ",pass,"/12");
#undef MW_GOOD
#undef MW_EMPTY
#undef MW_R
#undef MW_T
}

static unsigned mscr_tests(void){
 mscr_doc d;char out[128];unsigned pass=0;int ok;
#define SCP(s) mscr_parse((const unsigned char*)(s),sizeof(s)-1,&d)
#define SCT(l,e) do{ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
#define SCL(s) mscr_local_source((const unsigned char*)(s),sizeof(s)-1,out,sizeof out)
 SCP("<script>2+2</script>");SCT("Script interno",!d.flags&&d.count==1&&d.items[0].kind==MSCR_INLINE&&d.items[0].len==3);
 SCP("<SCRIPT SRC='/a.js'></SCRIPT>");SCT("Script externo",!d.flags&&d.count==1&&d.items[0].kind==MSCR_EXTERNAL);
 SCP("<script type=module>import x from 'a'</script>");SCT("Modulo",!d.flags&&d.count==1&&d.items[0].kind==MSCR_MODULE);
 SCP("<script type='application/ld+json'>{}</script>");SCT("Bloque de datos",!d.flags&&d.count==1&&d.items[0].kind==MSCR_DATA);
 SCP("<!--<script>1</script>--><style> <script>2</script> </style><textarea><script>3</script></textarea>");SCT("Comentarios y texto inerte",!d.flags&&!d.count);
 SCP("<script>1</scriptx>2</script>");SCT("Cierre exacto",!d.flags&&d.count==1&&d.items[0].len==12);
 SCP("<script>2+2");SCT("Script truncado",d.flags&MSCR_BAD);
 SCP("<script src=a src=b></script>");SCT("Atributos duplicados",d.flags&MSCR_UNSUPPORTED);
 SCP("<template><script>1</script></template>");SCT("Contexto no compatible",d.flags&MSCR_UNSUPPORTED);
 SCP("<script></script><script></script><script></script><script></script><script></script><script></script><script></script><script></script><script></script>");SCT("Limite de ocho scripts",d.count==8&&(d.flags&MSCR_LIMIT));
 SCT("Codigo local exacto",SCL("<p>Hola</p><script>2+2</script>")&&str_eq_k(out,"2+2"));
 SCT("Externo, atributos y multiples rechazados",!SCL("<script src=a></script>")&&!SCL("<script type=module>1</script>")&&!SCL("<script>1</script><script>2</script>"));
 SCT("Limite de entrada",!mscr_local_source((const unsigned char*)"<script>1234</script>",21,out,4));
 SCT("Codigo ambiguo rechazado",!SCL("<script><!--2+2</script>"));
#undef SCL
#undef SCT
#undef SCP
 info_field("Scripts HTML: ",pass,"/14");return pass;
}
static unsigned msn_tests(void){
 unsigned pass=0;char out[MSN_URL];const char *base="https://example.org/a/b/index.html?q=x";mscr_doc d;
#define MST(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
#define MSR(r,s) (msn_resolve(base,r,out,sizeof out)&&str_eq_k(out,s))
#define MSM(s) msn_mime((const unsigned char*)s,sizeof(s)-1)
 MST("Ruta relativa",MSR("main.js","https://example.org/a/b/main.js"));
 MST("Ruta raiz",MSR("/js/main.js","https://example.org/js/main.js"));
 MST("Normalizacion",MSR(".././main.js","https://example.org/a/main.js"));
 MST("Origen HTTPS absoluto",MSR("https://EXAMPLE.org/a.js","https://example.org/a.js"));
 MST("Origen relativo al protocolo",MSR("//example.org/a.js","https://example.org/a.js"));
 MST("Dominio externo rechazado",!msn_resolve(base,"https://other.org/a.js",out,sizeof out)&&!msn_resolve(base,"//sub.example.org/a.js",out,sizeof out));
 MST("HTTP y esquemas rechazados",!msn_resolve(base,"http://example.org/a.js",out,sizeof out)&&!msn_resolve(base,"javascript:1",out,sizeof out));
 MST("Credenciales y puerto rechazados",!msn_resolve(base,"https://u@example.org/a.js",out,sizeof out)&&!msn_resolve(base,"https://example.org:443/a.js",out,sizeof out));
 MST("Rutas ambiguas rechazadas",!msn_resolve(base,"../../../a.js",out,sizeof out)&&!msn_resolve(base,"%2e%2e/a.js",out,sizeof out)&&!msn_resolve(base,"a\\b.js",out,sizeof out)&&!msn_resolve(base,"a.js?q=x",out,sizeof out));
 MST("Capacidad de salida",!msn_resolve(base,"a.js",out,8));
 const char *html="<base href='/other/'><script src='/a.js'></script>";mscr_parse((const unsigned char*)html,mf_len(html),&d);
 MST("SRC conservado y base detectada",!d.flags&&d.has_base&&d.count==1&&str_eq_k(d.items[0].src,"/a.js"));
 MST("MIME JavaScript",MSM("HTTP/1.1 200 OK\r\nContent-Type: application/javascript; charset=utf-8\r\n\r\n"));
 MST("MIME HTML rechazado",!MSM("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n"));
 MST("MIME duplicado o ausente",!MSM("HTTP/1.1 200 OK\r\nContent-Type: text/javascript\r\nContent-Type: text/javascript\r\n\r\n")&&!MSM("HTTP/1.1 200 OK\r\n\r\n"));
 MST("Cabecera truncada o plegada",!MSM("HTTP/1.1 200 OK\r\nContent-Type: text/javascript\r\n")&&!MSM("HTTP/1.1 200 OK\r\nContent-Type: text/javascript\r\n x\r\n\r\n"));
 MST("Cuerpo ASCII limitado",msn_body((const unsigned char*)"2+2\n",4)&&!msn_body((const unsigned char*)"\0",1)&&!msn_body((const unsigned char*)"",0));
#undef MSM
#undef MSR
#undef MST
 info_field("Scripts externos: ",pass,"/16");return pass;
}
static void msn_net(void){
 const char *url="https://cdn.jsdelivr.net/npm/is-number@7.0.0/index.min.js";
 if(!ready){vga_print("Ejecuta connect primero.\n");return;}
 ex_screen(" MiOS LITE | PRUEBA HTTPS DE SCRIPT INERTE");ex_text(3,0,80,url,ui_attr);ex_text(5,0,80,"GET publico fijo. Sin cookies, sin redireccion, sin ejecucion.",ui_attr);ex_text(7,0,80,"Limite total 16 KiB; cuerpo ASCII maximo 4 KiB.",ui_attr);ex_text(24,0,80," Enter: probar | Esc: cancelar",0x1f);if(ex_key()!=10){ui_home();return;}ui_home();
 cpy_k(http_final,url,4096);http_redirects=0;http_location[0]=0;
 unsigned pass=0;
 if(http_fetch_cookie_mode_limit(http_final,0,0,0,MSN_WIRE)&&http_secure){
  vga_print("[OK] HTTPS validado y respuesta completa.\n");pass++;
  if(http_code==200){vga_print("[OK] HTTP 200 sin redireccion.\n");pass++;
   if(msn_mime(http_buf,http_body)){vga_print("[OK] Content-Type JavaScript.\n");pass++;
    if(msn_body(http_buf+http_body,http_n-http_body)){vga_print("[OK] Cuerpo ASCII limitado: ");info_num(http_n-http_body);vga_print(" bytes.\n");pass++;}else vga_print("[ERROR] Cuerpo vacio, no ASCII o superior a 4 KiB.\n");
   }else vga_print("[ERROR] Content-Type no compatible.\n");
  }else {vga_print("[ERROR] HTTP ");info_num(http_code);vga_putc('\n');}
 }else vga_print("[ERROR] HTTPS incompleto o no compatible.\n");
 /* Erase the probe's HTTP buffer, invalidate the last document. */
 for(unsigned i=0;i<MSN_WIRE;i++)((volatile unsigned char*)http_buf)[i]=0;
 http_n=http_body=http_ok=0;http_final[0]=0;http_location[0]=0;
 vga_print("[OK] Respuesta descartada. JS web OFF.\n");pass++;
 info_field("Script HTTPS: ",pass,"/5");
}

static void mscr_web(void){
 if(!http_ok||http_code!=200||http_body>=http_n||wb_challenge(http_body)||(sc_page(http_final)&&sc_blocked())||wb_account_url(http_final)||!http_contains(0,http_body,"text/html")){
  ex_screen(" MiOS LITE | SCRIPTS HTML");ex_text(3,0,80,"Respuesta HTML no disponible o restringida.",ui_attr);ex_text(24,0,80," Esc: volver",0x1f);ex_key();return;
 }
 mscr_doc d;mscr_parse(http_buf+http_body,http_n-http_body,&d);
 static const char *const kind[]={"?","Interno JS","Externo JS","Modulo","Datos / otro tipo","No compatible"};
 unsigned selected=0;char resolved[MSN_URL];
 for(;;){ex_screen(" MiOS LITE | SCRIPTS HTML (SOLO INSPECCION)");ex_text(2,0,80,d.flags?"Inventario parcial: resolucion desactivada.":"Inventario limitado a 8 scripts y 16 KiB.",ui_attr);
 ex_text(4,0,80,"TIPO                   SRC (fragmento)",0x1f);
 for(unsigned i=0;i<d.count;i++){unsigned attr=i==selected?0x1e:ui_attr;ex_text(6+i,0,22,kind[d.items[i].kind],attr);ex_text(6+i,24,56,d.items[i].src[0]?d.items[i].src:"-",attr);}
 if(!d.count)ex_text(6,0,80,"No se encontraron scripts en el fragmento analizado.",ui_attr);
 if(d.count){mscr_item *x=&d.items[selected];ex_text(15,0,80,"Direccion HTTPS del mismo origen (solo inspeccion):",0x1f);
 if(!d.flags&&!d.has_base&&x->kind==MSCR_EXTERNAL&&msn_resolve(http_final,x->src,resolved,sizeof resolved)){for(unsigned j=0;j<7&&j*80<mf_len(resolved);j++)ex_text(16+j,0,80,resolved+j*80,ui_attr);}
 else ex_text(16,0,80,d.has_base?"Etiqueta base: resolucion no compatible.":"No compatible, no externo o distinto origen.",ui_attr);}
 ex_text(23,0,80,"JavaScript web OFF. Sin descarga ni ejecucion desde aqui.",ui_attr);ex_text(24,0,80," Flechas: elegir | Esc/F10: volver",0x1f);int k=ex_key();if(k==27||k==309)break;if(k==256&&selected)selected--;if(k==257&&selected+1<d.count)selected++;}

}

/* This does not execute page code. It passes selected public text to a fixed local routine. */
static void mwp_browser(int session_active){
 md_doc d;char host[254];const char *rest;char out[MWP_MAX][MWP_LINE];
 ex_screen(" MiOS LITE | VISTA HTML CPL3 (EXPERIMENTAL)");
 if(active_uid||session_active||!http_ok||!http_secure||http_code!=200||http_body>=http_n||!msn_origin(http_final,host,&rest)||wb_challenge(http_body)||(sc_page(http_final)&&sc_blocked())||wb_account_url(http_final)||!mwp_mime(http_buf,http_body)||!mwp_collect(http_buf+http_body,http_n-http_body,&d)){
  ex_text(3,0,80,"Vista no disponible: requiere HTML HTTPS compatible, sin sesion activa.",ui_attr);ex_text(5,0,80,"La pagina original sigue intacta. Esc o cualquier tecla: volver.",ui_attr);ex_key();return;
 }
 ex_text(3,0,80,"Procesar texto recibido con una funcion fija de MiOS en Ring 3.",ui_attr);
 ex_text(5,0,80,"Sin scripts de la pagina, cookies, enlaces activos ni campos de formulario.",ui_attr);
 ex_text(7,0,80,"Enter: procesar | Esc: cancelar. Guarda con sync antes de probar.",ui_attr);
 if(ex_key()!=10)return;
 if(!mjs_web_transform(&d,out)){ex_screen(" MiOS LITE | VISTA HTML CPL3");ex_text(3,0,80,"[ERROR] Procesamiento interrumpido; contexto descartado.",ui_attr);ex_key();return;}
 unsigned sel=0;
 for(;;){ex_screen(" MiOS LITE | VISTA HTML CPL3 (SOLO LECTURA)");
  ex_text(2,0,80,"Texto recibido por HTTPS; formato fijo de MiOS ejecutado en Ring 3.",ui_attr);
  ex_text(3,0,80,d.flags&MD_TEXT_CLIPPED?"Fragmentos abreviados a 39 caracteres.":"Vista limitada a ocho elementos textuales.",ui_attr);
  for(unsigned i=0;i<d.count;i++)ex_text(5+i,0,80,out[i],i==sel?0x1e:ui_attr);
  ex_text(16,0,80,"Texto original del elemento:",0x1f);ex_text(17,0,80,d.node[sel].text,ui_attr);
  ex_text(21,0,80,"Contexto descartado. JavaScript de Internet OFF.",ui_attr);
  ex_text(24,0,80," Flechas: elegir | Esc/F10: volver a la pagina",0x1f);
  int k=ex_key();if(k==27||k==309)break;if(k==256&&sel)sel--;if(k==257&&sel+1<d.count)sel++;
 }
}
static int rl_choose(unsigned start,unsigned end,char *out){
 rl_span spans[RL_MAX];char url[4096];const unsigned char *p=http_buf+http_body;
 int count=rl_scan(p,http_n-http_body,start-http_body,end-http_body,http_final,spans,RL_MAX);
 unsigned sel=0,top=0,n=count>0?(unsigned)count:0;
 for(;;){ex_screen(" MiOS LITE | ENLACES DE LECTURA HTTPS");
  ex_text(2,0,80,count<0?"HTML no compatible para enlaces; lectura intacta.":n?"Enlaces de la region academica (maximo 32).":"Sin enlaces HTTPS compatibles.",ui_attr);
  for(unsigned y=0;y<16&&top+y<n;y++){unsigned j=top+y;rl_span s=spans[j];if(rl_url(p+s.a,s.b-s.a,http_final,url))ex_text(4+y,1,78,url,j==sel?0x1e:ui_attr);}
  ex_text(24,0,80," Flechas/Pg: elegir | Enter: abrir | Esc/F10: volver",0x1f);
  int k=ex_key();if(k==27||k==309)return 0;if(k==256&&sel)sel--;if(k==257&&sel+1<n)sel++;if(k==260)sel=0;if(k==261&&n)sel=n-1;if(k==310)sel=sel>16?sel-16:0;if(k==311&&n)sel=sel+16<n?sel+16:n-1;if(sel<top)top=sel;if(sel>=top+16)top=sel-15;
  if(k==10&&n){rl_span s=spans[sel];return rl_url(p+s.a,s.b-s.a,http_final,out);}
 }
}
static int mr_read(char *out){
 unsigned a,b;
 if(http_ok&&http_secure&&http_code==200&&http_body<http_n&&mwp_mime(http_buf,http_body)&&!wb_challenge(http_body)&&!wb_account_url(http_final)&&!sc_page(http_final)&&mr_article(http_buf+http_body,http_n-http_body,&a,&b)){
  return http_view_range(http_body+a,http_body+b,1,0,1,out);
 }
 ex_screen(" MiOS LITE | LECTURA ACADEMICA");ex_text(3,0,80,"Sin region main/article compatible o respuesta restringida.",ui_attr);ex_text(5,0,80,"La vista original sigue disponible. Esc: volver.",ui_attr);ex_key();return 0;
}
static unsigned mr_test(void){unsigned pass=0,a,b;
#define RM(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
#define RF(s) mr_find((const unsigned char*)s,sizeof(s)-1,&a,&b)
 RM("Main sin menu",RF("<nav>menu</nav><main>texto</main><footer>x</footer>")&&a==21&&b==26);
 RM("Article alternativo",RF("<article>abc</article>")&&a==9&&b==12);
 RM("Comentarios inertes",RF("<!--<main>falso</main>--><main>real</main>")&&b-a==4);
 RM("Script inerte",RF("<script>'<main>falso</main>'</script><MAIN>real</MAIN>")&&b-a==4);
 RM("Atributo entre comillas",RF("<main title='a>b'>real</main>")&&b-a==4);
 RM("Main incompleto rechazado",!RF("<main>incompleto"));
 RM("Sin region no inventa",!RF("<div>texto</div>"));
#undef RF
#undef RM
 info_field("Lectura academica: ",pass,"/7");return pass;
}
static unsigned mr_fix_test(void){unsigned pass=0,a,b;
#define FIX(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
#define AR(s) mr_article((const unsigned char*)s,sizeof(s)-1,&a,&b)
#define MT(s) mwp_mime_type((const unsigned char*)s,sizeof(s)-1,"text/plain")
 FIX("Texto plano valido",MT("HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n\r\n"));
 FIX("MIME distinto rechazado",!MT("HTTP/1.1 200 OK\r\nContent-Type: application/javascript\r\n\r\n"));
 FIX("MIME duplicado rechazado",!MT("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Type: text/plain\r\n\r\n"));
 FIX("Region Wiki sin idiomas",AR("<main><div>idiomas</div><div class='foo mw-parser-output bar'><p>articulo</p></div></main>")==2&&b-a==15);
 FIX("Div anidado",AR("<main><div class='mw-parser-output'><div>abc</div>def</div></main>")==2&&b-a==17);
 FIX("ID alternativo",AR("<main><div id='mw-content-text'>abc</div></main>")==2&&b-a==3);
 FIX("Clase exacta",AR("<main><div class='xmw-parser-output'>abc</div></main>")==1);
 FIX("Comentario falso ignorado",AR("<main><!--<div class='mw-parser-output'>x</div>--><div class='mw-parser-output'>abc</div></main>")==2&&b-a==3);
 FIX("Region incompleta rechazada",!AR("<main><div class='mw-parser-output'>abc"));
 FIX("Corte por palabras",mr_break("uno dos tres",12)==7);
 FIX("Palabra larga sin espacio",mr_break("abcdefghijkl",12)==79);
#undef MT
#undef AR
#undef FIX
 info_field("Correccion lectura/HTTPS: ",pass,"/11");return pass;
}
static void mr_net(void){
 char src[sizeof(MR_CODE)],out[80];unsigned pass=0;int verified=0;
 if(!ready){vga_print("Ejecuta connect primero.\n");return;}
 ex_screen(" MiOS LITE | RECURSO HTTPS VERIFICADO CPL3");ex_text(3,0,80,"HTTPBingo: programa propio fijo transportado como texto plano.",ui_attr);ex_text(5,0,80,"Sin cookies, sin redireccion, sin codigo arbitrario.",ui_attr);ex_text(7,0,80,"Guarda con sync. Enter: probar | Esc: cancelar",ui_attr);if(ex_key()!=10){ui_home();return;}ui_home();
 cpy_k(http_final,MR_URL,4096);http_redirects=0;http_location[0]=0;
 if(http_fetch_cookie_mode_limit(http_final,0,0,0,MSN_WIRE)&&http_secure&&http_code==200){vga_print("[OK] HTTPS completo, HTTP 200.\n");pass++;
  if(mwp_mime_type(http_buf,http_body,"text/plain")){vga_print("[OK] MIME texto plano (fixture).\n");pass++;
   if(mr_exact(http_buf+http_body,http_n-http_body)){for(unsigned i=0;i<sizeof src-1;i++)src[i]=(char)http_buf[http_body+i];src[sizeof src-1]=0;verified=1;pass++;vga_print("[OK] Contenido exacto autorizado.\n");}
   else {vga_print("[ERROR] Contenido distinto, no se ejecuta.\nEsperados: ");info_num(sizeof(MR_CODE)-1);vga_print(" Recibidos: ");info_num(http_n-http_body);vga_putc('\n');unsigned i=0;while(i<http_n-http_body&&i<sizeof(MR_CODE)-1&&http_buf[http_body+i]==(unsigned char)MR_CODE[i])i++;vga_print("Prefijo identico (bytes): ");info_num(i);vga_putc('\n');}
  }else vga_print("[ERROR] MIME no compatible.\n");
 }else vga_print("[ERROR] HTTPS o estado HTTP no compatible.\n");
 for(unsigned i=0;i<MSN_WIRE;i++)((volatile unsigned char*)http_buf)[i]=0;
 http_n=http_body=http_ok=0;http_final[0]=http_location[0]=0;
 if(verified){if(mjs_verified_run(src,out)){vga_print("[OK] DOM CPL3: ");vga_print(out);vga_putc('\n');pass++;}else vga_print("[ERROR] Ejecucion protegida fallida.\n");}
 for(unsigned i=0;i<sizeof src;i++)((volatile char*)src)[i]=0;
 info_field("Recurso verificado HTTPS: ",pass,"/4");
}
static void mr_doc_net(void){
 unsigned pass=0;int verified=0;
 unsigned char doc[sizeof(MR_DOC)-1];
 if(!ready){vga_print("Ejecuta connect primero.\n");return;}
 ex_screen(" MiOS LITE | DOCUMENTO HTTPS DE PRUEBA");
 ex_text(3,0,80,"HTTPBingo: HTML propio fijo, transportado como texto plano.",ui_attr);
 ex_text(5,0,80,"Sin cookies ni redirecciones. Solo se ejecuta si coincide completo.",ui_attr);
 ex_text(7,0,80,"Guarda con sync. Enter: probar | Esc: cancelar",ui_attr);
 if(ex_key()!=10){ui_home();return;}ui_home();
 cpy_k(http_final,MR_DOC_URL,4096);http_redirects=0;http_location[0]=0;
 if(http_fetch_cookie_mode_limit(http_final,0,0,0,MSN_WIRE)&&http_secure&&http_code==200){pass++;vga_print("[OK] HTTPS completo, HTTP 200.\n");
  if(mwp_mime_type(http_buf,http_body,"text/plain")){pass++;vga_print("[OK] MIME texto plano.\n");
   if(mr_doc_exact(http_buf+http_body,http_n-http_body)){for(unsigned i=0;i<sizeof doc;i++)doc[i]=http_buf[http_body+i];verified=1;pass++;vga_print("[OK] HTML exacto autorizado.\n");}
   else vga_print("[ERROR] HTML distinto; no se ejecuta.\n");
  }else vga_print("[ERROR] MIME no compatible.\n");
 }else vga_print("[ERROR] HTTPS o estado HTTP no compatible.\n");
 for(unsigned i=0;i<MSN_WIRE;i++)((volatile unsigned char*)http_buf)[i]=0;
 http_n=http_body=http_ok=0;http_final[0]=http_location[0]=0;
 if(verified){int ok=mjs_doc_verified_view(doc,sizeof doc);ui_home();if(ok){pass++;vga_print("[OK] DOM CPL3 verificado y contexto cerrado.\n");}else vga_print("[ERROR] Ejecucion protegida fallida.\n");}
 for(unsigned i=0;i<sizeof doc;i++)((volatile unsigned char*)doc)[i]=0;
 info_field("Documento verificado HTTPS: ",pass,"/4");
}
static void mr_nav_test(void){unsigned pass=0;
#define RN(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
 RN("Busqueda ASCII sin distinguir mayusculas",mr_match("Sistema operativo","OPERATIVO"));
 RN("Busqueda ausente y vacia",!mr_match("abc","xyz")&&!mr_match("abc",""));
 RN("Coincidencia final",mr_match("abc def","def"));
 RN("Documento corto",mr_last(12)==0&&mr_next(0,12,21)==0);
 RN("Ultima pantalla completa",mr_last(50)==29&&mr_next(21,50,21)==29);
 RN("Avance limitado",mr_next(29,50,21)==29&&mr_next(0,50,21)==21);
#undef RN
 info_field("Navegacion lectura: ",pass,"/6");
}
static void http_browser_start(int local){static char history[8][4096];char url[4096],input[4096],candidate[4096];mw_session session;mw_clear(&session);unsigned count=0;int index=-1,go=local,from_history=0,form_request=0;const char *msg="Internet nativo | sin imagenes ni JavaScript.";cpy_k(url,local==1?HTTP_HOST_PAGE:"https://example.org",4096);if(local==2){ex_screen(" MiOS LITE | GOOGLE ACADEMICO");ex_text(3,0,80,"Busqueda manual directa en Google Academico (sin JavaScript).",ui_attr);if(!ex_input("Buscar publicaciones (UTF-8 desde consola):",input,128)){ui_home();return;}if(!wb_query(url,"https://scholar.google.com/scholar?hl=es&q=",input)){ui_home();vga_print("Consulta vacia o invalida.\n");return;}}for(;;){if(!go){ex_screen(" MiOS LITE | ARGOS BROWSER                       NAVEGADOR DE TEXTO");ex_text(2,3,74,"DIRECCION ACTUAL",0x1f);ex_text(3,3,74,url,ui_attr);ex_text(5,3,74,ready?"[OK] RED configurada | Internet nativo":"[--] RED sin configurar | ejecuta connect",ready?0x0a:0x0e);ex_text(7,3,74,"NAVEGACION",0x1f);ex_text(9,3,74,"F2 URL (https:// automatico) | F3 Google Academico",ui_attr);ex_text(10,3,74,"F4 Servicio local opcional | F6 DuckDuckGo Lite",ui_attr);ex_text(11,3,74,"F8 Wikipedia | F9 Google (puede exigir JavaScript)",ui_attr);ex_text(12,3,74,"Izq/Der: atras/adelante | F5: recargar",ui_attr);ex_text(13,3,74,"En pagina: L lectura | F5 CPL3 | F6 forms | F7 enlaces | F8 DOM",ui_attr);ex_text(14,3,74,"F7: prueba HTTPS | D: demo local | R: reloj real",ui_attr);ex_text(15,3,74,msg,ui_attr);ex_text(16,3,74,session.host[0]?(session.cookie.name[0]?"S: cerrar sesion | cookie temporal presente":"S: cerrar sesion | sin cookie"):"S: activar sesion HTTPS del sitio (opcional)",ui_attr);ex_text(17,3,74,"HISTORIAL DE ESTA SESION (ultimas 8 direcciones)",0x1f);for(unsigned j=0;j<count&&j<5;j++){unsigned z=count>5?count-5+j:j;ex_text(18+j,3,74,history[z],(int)z==index?0x1e:ui_attr);}ex_text(24,0,80," F1 Ayuda F2 URL F3 Scholar F6 Buscar F8 Wiki F9 Google F10 Salir",0x1f);int k=ex_key();if(k==27||k==309)break;from_history=0;if(k=='r'||k=='R'){if(active_uid){msg="Demo real: solo administrador.";continue;}mw_clear(&session);mjs_webrealtime();msg="Demo real cerrada; sesion descartada.";continue;}if(k=='d'||k=='D'){mw_clear(&session);mjs_webdemo();msg="Demo local cerrada; sesion HTTPS descartada.";continue;}if(k=='s'||k=='S'){if(session.host[0]){mw_clear(&session);msg="Sesion cerrada; cookie descartada.";}else{char h[254];if(!mw_url_host(url,h)){msg="Sesion: se requiere HTTPS compatible.";continue;}ex_screen(" MiOS LITE | SESION HTTPS OPCIONAL");ex_text(3,0,80,"Solo una cookie temporal, sin cuentas ni datos privados.",ui_attr);ex_text(5,0,80,h,ui_attr);ex_text(7,0,80,"Enter: activar para este host | Esc: cancelar",ui_attr);if(ex_key()==10&&mw_start(&session,h))msg="Sesion activa. Enter abre la pagina.";}continue;}if(k==306){mw_clear(&session);mc_net();vga_print("Pulsa una tecla para volver.\n");ex_key();continue;}if(k==300){ex_screen(" Ayuda navegador Lite");ex_text(3,0,80,"F2: dominio completo, p. ej. example.org; no agrega .com.",ui_attr);ex_text(5,0,80,"F5/P: vista CPL3 | F6: formularios | F7: enlaces | F8: DOM.",ui_attr);ex_text(7,0,80,"F6 DuckDuckGo Lite y F8 Wikipedia: alternativas sin motor JS.",ui_attr);ex_text(9,0,80,"F9 Google y F3 Scholar pueden exigir verificacion no compatible.",ui_attr);ex_text(11,0,80,"Para bibliografia: comando academic (Crossref).",ui_attr);ex_key();continue;}if(k==258||k==259){int j=index+(k==258?-1:1);if(j<0||j>=(int)count)continue;cpy_k(candidate,history[j],4096);from_history=j+1;}else if(k==301){if(!ex_input("URL (dominio completo):",input,4096))continue;if(!wb_address(candidate,input)){msg="Direccion invalida.";continue;}}else if(k==302||k==305||k==307||k==308){if(!ex_input(k==305?"Buscar en DuckDuckGo Lite (UTF-8):":k==307?"Buscar en Wikipedia (UTF-8):":"Buscar (UTF-8):",input,128)||!input[0])continue;if(!wb_query(candidate,k==302?"https://scholar.google.com/scholar?hl=es&q=":k==305?"https://lite.duckduckgo.com/lite/?q=":k==307?"https://es.wikipedia.org/w/index.php?search=":"https://www.google.com/search?q=",input)){msg="Consulta vacia o invalida.";continue;}}else if(k==303)cpy_k(candidate,HTTP_HOST_PAGE,4096);else if(k==10||k==304)cpy_k(candidate,url,4096);else continue;cpy_k(url,candidate,4096);}go=0;int scholar_request=sc_page(url);ui_home();if(form_request)mw_clear(&session);int fetched=form_request?ms_fetch(url):session.host[0]?mw_browser_fetch(&session,url):http_fetch_policy(url,0,1);form_request=0;if(!fetched){vga_print("No se pudo abrir. Pulse una tecla.\n");ex_key();msg="No se pudo abrir la ultima direccion.";from_history=0;if(index>=0)cpy_k(url,history[index],4096);continue;}cpy_k(url,http_final,4096);if(from_history){index=from_history-1;cpy_k(history[index],url,4096);}else if(index<0||!str_eq_k(history[index],url)){count=index+1;if(count==8){for(unsigned j=1;j<8;j++)cpy_k(history[j-1],history[j],4096);count=7;}cpy_k(history[count],url,4096);index=count++;}from_history=0;int scholar_page=sc_page(url);if(scholar_request||scholar_page){unsigned h=0,n=0,kind=sc_current(scholar_page);sc_result r[32];if(!kind)n=sc_scan(r,32,&h);msg=sc_state(h,n,kind);int sk;do{sc_report(h,n,kind);sk=ex_key();if(sk==305)sc_evidence_view();}while(sk==305);if(sk==27||sk==309)continue;}else msg=wb_challenge(http_body)?"Verificacion no compatible. Prueba F6, F8 o academic.":http_code>=400?"El servidor devolvio un error HTTP.":"Pagina recibida. Enter para abrir otra vez.";for(;;){int restricted=(scholar_request||scholar_page)&&sc_current(sc_page(http_final))!=0;int key=http_view_mode(http_body,1,!restricted);if((key=='l'||key=='L')&&!restricted){int rk=mr_read(candidate);if(rk==306){cpy_k(url,candidate,4096);go=1;break;}if(rk==303&&index>0){cpy_k(url,history[index-1],4096);from_history=index;go=1;break;}continue;}if((key==304||key=='p'||key=='P')&&!restricted){mwp_browser(session.host[0]!=0);continue;}if(key==308&&!restricted){mscr_web();continue;}if(key==307&&!restricted){md_web();continue;}if(key==305&&!restricted){if(mf_web(candidate)){cpy_k(url,candidate,4096);go=1;form_request=1;break;}continue;}if(key!=306||restricted)break;if((scholar_page&&sc_current(sc_page(http_final))==0?sc_choose(candidate):wb_choose_link(candidate))){cpy_k(url,candidate,4096);go=1;break;}}}mw_clear(&session);ui_home();}
static void http_browser(void){http_browser_start(0);}
static int http_command(const char *line){
 if(str_eq_k(line,"scholarevidencetest")){sc_evidence_test();return 1;}
 if(str_eq_k(line,"help scholarevidencetest")){vga_print("scholarevidencetest: 8 pruebas locales; F6 en diagnostico Scholar.\n");return 1;}
 if(str_eq_k(line,"scholarquerytest")){sc_query_test();return 1;}
 if(str_eq_k(line,"help scholarquerytest")){vga_print("scholarquerytest: 18 pruebas locales UTF-8, MIME y clasificacion. Sin red.\n");return 1;}
 if(str_eq_k(line,"readcliptest")){rc_test();return 1;}
 if(str_eq_k(line,"help readcliptest")){vga_print("readcliptest: filtro de medios y fragmentos. F6 en lector guarda pantalla.\n");return 1;}
 if(str_eq_k(line,"readlinktest")){rl_test();return 1;}
 if(str_eq_k(line,"help readlinktest")){vga_print("readlinktest: 12 pruebas locales de enlaces HTTPS. L lectura, F7 enlaces, F4 atras.\n");return 1;}
 if(str_eq_k(line,"readnavtest")){mr_nav_test();return 1;}
 if(str_eq_k(line,"webdocnet")||str_eq_k(line,"webdocnettest")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"webdocnet"))mr_doc_net();else {vga_print("Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()==10)mjs_doc_verified_test();}return 1;}
 if(str_eq_k(line,"help webdocnet")){vga_print("webdocnet: HTML propio fijo HTTPS, exacto y CPL3. Esc cierra.\nwebdocnettest: pruebas locales. readnavtest: pruebas de lectura.\nL en pagina: B buscar, N siguiente, Inicio/Fin. JS web general OFF.\n");return 1;}
 if(str_eq_k(line,"readfixtest")){mr_fix_test();return 1;}
 if(str_eq_k(line,"readmodetest")){mr_test();return 1;}
 if(str_eq_k(line,"webverified")||str_eq_k(line,"webverifiedtest")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"webverified"))mr_net();else{vga_print("Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()==10)mjs_verifiedtest();}return 1;}
 if(str_eq_k(line,"help webverified")){vga_print("webverified: recurso propio fijo por HTTPS, coincidencia exacta y CPL3.\nwebverifiedtest: pruebas locales. L en pagina: lectura main/article.\nJS web general OFF.\n");return 1;}

 if(str_eq_k(line,"readtexttest")){http_readtexttest();return 1;}
 if(str_eq_k(line,"webrealtime")||str_eq_k(line,"webrealtimetest")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"webrealtime"))mjs_webrealtime();else{vga_print("Reloj PIT2 local. Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()==10)mjs_webrealtimetest();}return 1;}
 if(str_eq_k(line,"help webrealtime")){vga_print("webrealtime / R en browser: demo fija, timer automatico PIT2 ~200 ms.\nwebrealtimetest: prueba real y recuperacion. readtexttest: limpieza HTML.\nScripts web OFF.\n");return 1;}

 if(str_eq_k(line,"webdemo")||str_eq_k(line,"webdemotest")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"webdemo"))mjs_webdemo();else{vga_print("Demo local CPL3. Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()==10)mjs_webdemotest();}return 1;}
 if(str_eq_k(line,"webpreview")){if(active_uid)vga_print("Solo administrador.\n");else if(!ready)vga_print("Ejecuta connect primero.\n");else {if(http_fetch_policy("https://example.org/",0,1)){mwp_browser(0);ui_home();}else vga_print("[ERROR] No se pudo obtener HTML de prueba.\n");}return 1;}
 if(str_eq_k(line,"help webdemo")||str_eq_k(line,"help webpreview")){vga_print("webdemo / D en browser: documento fijo local con eventos. webdemotest: pruebas.\nwebpreview: nueva consulta HTTPS a example.org; F5/P en pagina: vista CPL3. JS web OFF.\n");return 1;}
 if(str_eq_k(line,"webpreviewtest")){if(active_uid)vga_print("Solo administrador.\n");else {vga_print("Vista CPL3 local. Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()==10)mjs_webpreviewtest();}return 1;}if(str_eq_k(line,"help webpreviewtest")){vga_print("webpreviewtest: diagnostico de proyeccion HTML inerte. F5 dentro de pagina HTTPS: vista CPL3. JS web OFF.\n");return 1;}if(str_eq_k(line,"scriptnettest")||str_eq_k(line,"scriptnet")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"scriptnettest"))msn_tests();else msn_net();return 1;}if(str_eq_k(line,"help scriptnet")){vga_print("scriptnettest: URL, MIME y limites. scriptnet: GET HTTPS publico fijo; no ejecuta.\nF9 en pagina: inspeccion de SRC del mismo origen.\n");return 1;}if(str_eq_k(line,"scripttest")||str_eq_k(line,"webscripts")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"scripttest"))mscr_tests();else {mscr_web();ui_home();}return 1;}if(str_eq_k(line,"domcliptest")){if(active_uid)vga_print("Solo administrador.\n");else md_clip_test();return 1;}if(str_eq_k(line,"websessiontest")||str_eq_k(line,"websessionnet")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"websessionnet"))mw_net();else mw_test();return 1;}if(str_eq_k(line,"webdom")){if(active_uid)vga_print("Solo administrador.\n");else {md_web();ui_home();}return 1;}if(str_eq_k(line,"sessionnet")||str_eq_k(line,"sessionnettest")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"sessionnet"))mc_net();else mc_test();return 1;}if(str_eq_k(line,"help sessionnet")){vga_print("sessionnet: prueba HTTPS con cookie publica temporal; sessionnettest: pruebas locales.\nSin cookies generales ni cuentas.\n");return 1;}if(str_eq_k(line,"formnet")||str_eq_k(line,"sessiontest")){if(active_uid)vga_print("Solo administrador.\n");else if(str_eq_k(line,"formnet"))mf_net();else ms_test();return 1;}if(str_eq_k(line,"formdemo")||str_eq_k(line,"formtest")||str_eq_k(line,"webforms")){if(active_uid){vga_print("Solo administrador.\n");return 1;}if(str_eq_k(line,"formdemo"))mf_demo();else if(str_eq_k(line,"formtest"))mf_test();else mf_web(0);return 1;}if(str_eq_k(line,"help formdemo")){vga_print("formdemo: formulario local, Enter edita, F2 limpia, F5 consulta sin enviar.\nformtest: pruebas | webforms: inspeccion de la ultima respuesta HTML.\n");return 1;}if(str_eq_k(line,"scholar")){if(active_uid)vga_print("Solo administrador.\n");else if(!ready)vga_print("Ejecuta connect primero.\n");else http_browser_start(2);return 1;}if(str_eq_k(line,"webinfo")){
 vga_print("ARGOS Browser: diagnostico de capacidades\nJavaScript: motor unico CPL3 local (jsinfo); navegador: OFF\nDOM local: jsdom/jsdocument; webdom: inspeccion de solo lectura\nScripts: F9 inspeccion SRC; scriptnet prueba HTTPS inerte.\nAPI textual local: jswebapi / jsmultirun; carga y timers simulados; JS web OFF.\nVista F5/P: HTML inerte CPL3. webdemo: scripts fijos locales, eventos. JS web OFF.\nFormularios: GET HTTPS limitado; formnet / formtest\nCookies: sesion opcional S, un host y una cookie; websessiontest\nJS local: aislamiento experimental\nScholar: requiere respuesta con publicaciones; no basta HTTP 200.\nBuffer HTTP (KiB): ");info_num(sizeof http_buf/1024);vga_print("\nCuerpo maximo (KiB): ");info_num(MIOS_HTTP_BODY_CAP/1024);vga_print("\n");return 1;
 }if(str_eq_k(line,"help scholar")){vga_print("scholar: consulta manual directa a Google Academico (UTF-8).\nscholarquerytest: pruebas locales de consulta y diagnostico.\nF7: titulos de publicaciones; F8: todos los enlaces.\nhttpstatus / httpsstatus: diagnostico de la ultima respuesta.\nwebinfo: capacidades y limites del navegador.\n");return 1;}if(str_eq_k(line,"browser")||str_eq_k(line,"hostpage")||str_eq_k(line,"pc8223")||str_eq_k(line,"host")){if(active_uid)vga_print("Solo administrador.\n");else if(!str_eq_k(line,"browser")&&!ready)vga_print("Ejecuta connect primero.\n");else http_browser_start(!str_eq_k(line,"browser"));return 1;}if(str_eq_k(line,"help browser")||str_eq_k(line,"help hostpage")){vga_print("browser: F2 URL | F3 Scholar (o comando scholar) | F4 PC:8223 | F6 DuckDuckGo Lite | F7 enlaces (visor).\nF8 Wikipedia | F9 Google (puede exigir JavaScript).\nhostpage / pc8223 / host: abrir directamente la pagina local.\n");return 1;}if(str_eq_k(line,"help httpget")||str_eq_k(line,"help web")){vga_print("httpget HOST/RUTA | httphead HOST/RUTA | web HOST/RUTA\nhttpsave HOST/RUTA ARCHIVO | httpstatus | httpstats\nHTTP o https://HOST/RUTA (TLS 1.2).\n");return 1;}if(str_eq_k(line,"httpsstatus")||str_eq_k(line,"httpsstats")){if(active_uid){vga_print("Solo administrador.\n");return 1;}vga_print("HTTPS consultas: ");info_num(https_requests);vga_print(" Exitos: ");info_num(https_success);vga_putc('\n');tls_report();return 1;}if(str_eq_k(line,"httpstatus")||str_eq_k(line,"httpstats")){if(active_uid){vga_print("Solo administrador.\n");return 1;}vga_print("Redirecciones: ");info_num(http_redirects);vga_print("\nHTTP codigo: ");info_num(http_code);vga_print(" Bytes: ");info_num(http_n);vga_print(" Completo: ");info_num(http_ok);vga_print(" Consultas: ");info_num(http_requests);vga_print(" Exitos: ");info_num(http_success);vga_print("\nTrama (1 longitud, 2 bloques, 3 cierre, 4 sin cuerpo): ");info_num(http_framing);vga_print("\nEsperado: ");info_num(http_expected);vga_print(" Recibido: ");info_num(http_received);vga_print(" Cierre: ");info_num(http_closed);vga_putc('\n');return 1;}int secure=starts_with_k(line,"httpsget ")||starts_with_k(line,"httpshead ")||starts_with_k(line,"httpssave ");int mode=starts_with_k(line,"httpsget ")?1:starts_with_k(line,"httpshead ")?2:starts_with_k(line,"httpssave ")?4:starts_with_k(line,"httpget ")?1:starts_with_k(line,"httphead ")?2:starts_with_k(line,"web ")?3:starts_with_k(line,"httpsave ")?4:0;if(!mode)return 0;if(active_uid){vga_print("Solo administrador.\n");return 1;}const char *p=line+(mode==3?4:(mode==2||mode==4?9:8)+secure);char url[4096],path[256];unsigned n=0;if(secure&&!starts_with_k(p,"https://")){if(starts_with_k(p,"http://")){vga_print("Se requiere HTTPS.\n");return 1;}const char *pre="https://";while(*pre)url[n++]=*pre++;}while(*p&&*p!=' '&&n<4095)url[n++]=*p++;url[n]=0;while(*p==' ')p++;if(!n||(n==4095&&*p&&*p!=' ')||(mode!=4&&*p)||(mode==4&&(!*p||user_resolve(cwd,p,path)||vfs_exists(path)))){vga_print("URL o destino invalido/existente.\n");return 1;}if(!http_fetch(url,mode==2)){vga_print("[ERROR] HTTP incompleto, no compatible o sin conexion.\n");return 1;}vga_print("HTTP ");info_num(http_code);vga_putc('\n');if(mode==4){unsigned len=http_n-http_body;if(http_code!=200||len>VFS_MAX_DATA||vfs_create_file(path,active_uid,0)){vga_print("No se pudo guardar (HTTP 200 y limite del perfil).\n");return 1;}if(vfs_write_file(path,http_buf+http_body,len,0)){vfs_remove_file(path,active_uid);vga_print("Error de escritura.\n");}else vga_print("[OK] Guardado. Usa sync.\n");}else http_view(mode==3?http_body:0,mode==3);return 1;}
