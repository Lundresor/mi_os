#ifndef MIOS_COOKIE_NET_H
#define MIOS_COOKIE_NET_H
/* Explicit network test, one public non-secret cookie; no browser cookie jar. */
#define MC_HOST "httpbingo.org"
#define MC_URL "https://httpbingo.org/cookies"
#define MC_SET "https://httpbingo.org/response-headers?Set-Cookie=mios_lite%3Dargos18%3B%20Secure%3B%20HttpOnly%3B%20Path%3D%2F"
static int mc_test_cookie(const ms_cookie *c){return mf_str(c->host,MC_HOST)&&mf_str(c->name,"mios_lite")&&mf_str(c->value,"argos18");}
static int mc_read(ms_cookie *out,const unsigned char *p,unsigned n,const char *host,int tls,unsigned status){
 ms_cookie c;unsigned i=0,seen=0;char val[384];mf_zero(out,sizeof *out);mf_zero(&c,sizeof c);
 if(!tls||status!=200||!mf_str(host,MC_HOST)||n>16384||n<4)return 0;
 while(i<n){unsigned e=i;while(e+1<n&&(p[e]!=13||p[e+1]!=10)){if(p[e]<32&&p[e]!=9)return 0;if(p[e]>=127)return 0;e++;}if(e+1>=n)return 0;
 if(e==i){if(e+2!=n||seen!=1||!mc_test_cookie(&c))return 0;*out=c;return 1;}
 if(i){unsigned j=i;while(j<e&&p[j]!=':')j++;if(j==i||j==e||p[i]==' '||p[i]==9)return 0;
 if(mf_eq(p+i,j-i,"set-cookie")){if(seen++)return 0;unsigned a=j+1,b=e;while(a<b&&(p[a]==' '||p[a]==9))a++;while(b>a&&(p[b-1]==' '||p[b-1]==9))b--;if(b-a>=sizeof val)return 0;for(unsigned k=a;k<b;k++)val[k-a]=p[k];val[b-a]=0;if(!ms_parse(&c,host,val))return 0;}}
 i=e+2;
 }return 0;
}
/* Only a deliberately chosen demonstration URL can carry the cookie. */
static int mc_send(const ms_cookie *c,const char *host,const char *target,int tls,char *out,unsigned cap){if(cap)out[0]=0;if(!mf_str(target,"/cookies")||!mc_test_cookie(c))return 0;return ms_header(c,host,tls,out,cap);}
/* Small exact JSON check. Allow either flat map or wrapper; no substring matching. */
static int mc_echo(const unsigned char *p,unsigned n,int present){
 const char *want=present?"{\"mios_lite\":\"argos18\"}":"{}";
 const char *wrap=present?"{\"cookies\":{\"mios_lite\":\"argos18\"}}":"{\"cookies\":{}}";
 char b[96];unsigned j=0;int quoted=0;
 for(unsigned i=0;i<n;i++){unsigned c=p[i];if(c=='"')quoted=!quoted;if(!quoted&&(c==' '||c==9||c==13||c==10))continue;if(j+1>=sizeof b||c<32||c>=127||c=='\\')return 0;b[j++]=c;}b[j]=0;return !quoted&&(mf_str(b,want)||mf_str(b,wrap));
}
#endif
