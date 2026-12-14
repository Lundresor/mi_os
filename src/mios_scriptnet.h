/* Strict subset for inspecting external script references, not authorizing execution. */
#ifndef MIOS_SCRIPTNET_H
#define MIOS_SCRIPTNET_H
#define MSN_URL 512u
#define MSN_BODY 4096u
#define MSN_WIRE 16384u
static int msn_prefix(const char *s,const char *p){while(*p)if(*s++!=*p++)return 0;return 1;}
static int msn_alnum(unsigned c){c=mf_lower(c);return (c>='a'&&c<='z')||(c>='0'&&c<='9');}
static int msn_pathchar(unsigned c){return msn_alnum(c)||c=='/'||c=='_'||c=='-'||c=='.'||c=='~'||c=='@';}
/* Only simple DNS authorities, no userinfo, literal IP v6 or explicit ports. */
static int msn_origin(const char *s,char host[254],const char **path){
 if(!msn_prefix(s,"https://"))return 0;s+=8;unsigned n=0,label=0;
 while(*s&&*s!='/'&&*s!='?'){
  unsigned c=(unsigned char)*s++;
  if(n>=253)return 0;
  if(c=='.'){if(!label||host[n-1]=='-')return 0;label=0;}
  else {if(!msn_alnum(c)&&c!='-')return 0;if(!label&&c=='-')return 0;if(++label>63)return 0;}
  host[n++]=(char)mf_lower(c);
 }
 if(!label||!n||host[n-1]=='-')return 0;host[n]=0;*path=s;return 1;
}
static int msn_append(char *d,unsigned cap,unsigned *n,const char *s,unsigned len){if(*n>=cap||len>=cap-*n)return 0;for(unsigned i=0;i<len;i++)d[(*n)++]=s[i];d[*n]=0;return 1;}
/* Resolve same-origin references with simple literal paths. Reject ambiguous syntax. */
static int msn_resolve(const char *base,const char *ref,char *out,unsigned cap){
 char host[254],other[254],raw[MSN_URL],absolute[MSN_URL];const char *bp,*rp=ref;unsigned r=0,w=0;
 if(!cap)return 0;out[0]=0;if(!msn_origin(base,host,&bp)||!ref[0]||mf_len(ref)>=MSN_URL)return 0;
 if(msn_prefix(ref,"https://")){if(!msn_origin(ref,other,&rp)||!mf_str(host,other))return 0;}
 else if(msn_prefix(ref,"//")){unsigned a=0;if(!msn_append(absolute,sizeof absolute,&a,"https:",6)||!msn_append(absolute,sizeof absolute,&a,ref,mf_len(ref))||!msn_origin(absolute,other,&rp)||!mf_str(host,other))return 0;}
 if(!*rp||*rp=='?')return 0;
 if(*rp!='/'){
  unsigned b=0,last=0;while(bp[b]&&bp[b]!='?'){if(!msn_pathchar((unsigned char)bp[b])||b>=MSN_URL-1)return 0;if(bp[b]=='/')last=b+1;b++;}
  if(last){if(!msn_append(raw,sizeof raw,&r,bp,last))return 0;}else if(!msn_append(raw,sizeof raw,&r,"/",1))return 0;
 }
 if(!msn_append(raw,sizeof raw,&r,rp,mf_len(rp))||raw[0]!='/')return 0;
 for(unsigned i=0;i<r;i++)if(!msn_pathchar((unsigned char)raw[i])||(raw[i]=='/'&&i&&raw[i-1]=='/'))return 0;
 /* Reject directory-only references. Normalize . and .. segments. */
 if(raw[r-1]=='/')return 0;
 char norm[MSN_URL];unsigned nn=1;norm[0]='/';norm[1]=0;
 for(unsigned i=1;i<r;){unsigned a=i;while(i<r&&raw[i]!='/')i++;unsigned len=i-a;
  if(len==1&&raw[a]=='.'){if(i==r)return 0;}
  else if(len==2&&raw[a]=='.'&&raw[a+1]=='.'){if(i==r||nn==1)return 0;while(nn>1&&norm[nn-1]!='/')nn--;if(nn>1)nn--;norm[nn]=0;}
  else {if(nn>1&&!msn_append(norm,sizeof norm,&nn,"/",1))return 0;if(!msn_append(norm,sizeof norm,&nn,raw+a,len))return 0;}
  if(i<r)i++;
 }
 if(nn==1)return 0;
 if(!msn_append(out,cap,&w,"https://",8)||!msn_append(out,cap,&w,host,mf_len(host))||!msn_append(out,cap,&w,norm,nn)){out[0]=0;return 0;}return 1;
}
/* Strict Content-Type header, one only. MIME is not a proof of safe JS. */
static int msn_mime(const unsigned char *p,unsigned n){
 unsigned seen=0;int valid=0;
 for(unsigned i=0;i<n;){unsigned e=i;while(e+1<n&&!(p[e]==13&&p[e+1]==10))e++;if(e+1>=n)return 0;if(e==i)return e+2==n&&seen==1&&valid;
  if(i&& (p[i]==' '||p[i]==9))return 0;
  unsigned j=i;while(j<e&&p[j]!=':')j++;
  if(i&&j==e)return 0;
  if(j<e&&mf_eq(p+i,j-i,"content-type")){
   if(seen++)return 0;unsigned a=j+1,b=e;while(a<b&&(p[a]==' '||p[a]==9))a++;while(b>a&&(p[b-1]==' '||p[b-1]==9))b--;
   unsigned z=a;while(z<b&&p[z]!=';')z++;unsigned t=z;while(t>a&&(p[t-1]==' '||p[t-1]==9))t--;
   valid=mf_eq(p+a,t-a,"application/javascript")||mf_eq(p+a,t-a,"text/javascript")||mf_eq(p+a,t-a,"application/x-javascript");
   if(z<b){z++;while(z<b&&(p[z]==' '||p[z]==9))z++;if(!mf_eq(p+z,b-z,"charset=utf-8")&&!mf_eq(p+z,b-z,"charset=us-ascii"))return 0;}
  }
  i=e+2;
 }
 return 0;
}
static int msn_body(const unsigned char *p,unsigned n){if(!n||n>MSN_BODY)return 0;for(unsigned i=0;i<n;i++)if((p[i]<32||p[i]>126)&&p[i]!=9&&p[i]!=10&&p[i]!=13)return 0;return 1;}
#endif
