#ifndef MIOS_WEBSESSION_H
#define MIOS_WEBSESSION_H
/* Explicit, single-origin, one-cookie session. No persistence, redirects, or JS. */
typedef struct { char host[254]; ms_cookie cookie; } mw_session;
static void mw_clear(mw_session *s){volatile unsigned char *p=(volatile unsigned char*)s;for(unsigned i=0;i<sizeof *s;i++)p[i]=0;}
static int mw_start(mw_session *s,const char *host){mw_clear(s);unsigned n=mf_len(host);if(!n||n>=sizeof s->host||host[n-1]=='.')return 0;for(unsigned i=0;i<n;i++){unsigned c=mf_lower((unsigned char)host[i]);if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='-')){mw_clear(s);return 0;}s->host[i]=c;}return 1;}
static int mw_match(const mw_session *s,const char *host,int tls){return tls&&s->host[0]&&mf_str(host,s->host);}
/* 0 absent, 1 accepted, -1 invalid. No mixed/duplicate cookies. */
static int mw_read(ms_cookie *out,const unsigned char *p,unsigned n,const char *host){
 ms_cookie c;mf_zero(out,sizeof *out);mf_zero(&c,sizeof c);unsigned i=0,seen=0;char val[384];
 if(n<4||n>16384)return -1;
 while(i<n){unsigned e=i;while(e+1<n&&!(p[e]==13&&p[e+1]==10)){if((p[e]<32&&p[e]!=9)||p[e]>=127)return -1;e++;}if(e+1>=n)return -1;
 if(e==i){if(e+2!=n||!i)return -1;if(seen)*out=c;return seen?1:0;}
 if(i){unsigned j=i;while(j<e&&p[j]!=':')j++;if(j==i||j==e||p[i]==' '||p[i]==9)return -1;for(unsigned k=i;k<j;k++){unsigned x=p[k];if(x<=32||x>=127)return -1;}
 if(mf_eq(p+i,j-i,"set-cookie")){if(seen++)return -1;unsigned a=j+1,b=e;while(a<b&&(p[a]==' '||p[a]==9))a++;while(b>a&&(p[b-1]==' '||p[b-1]==9))b--;if(b-a>=sizeof val)return -1;for(unsigned k=a;k<b;k++)val[k-a]=p[k];val[b-a]=0;if(!ms_parse(&c,host,val))return -1;}}
 i=e+2;
 }return -1;
}
static int mw_receive(mw_session *s,const unsigned char *p,unsigned n,const char *host,int tls,unsigned status){
 if(!mw_match(s,host,tls)||status!=200){mw_clear(s);return -1;}ms_cookie c;int r=mw_read(&c,p,n,s->host);
 if(r<0){mw_clear(s);return -1;}if(r==1)s->cookie=c;return r;
}
#endif
