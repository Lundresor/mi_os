/* Inert, bounded academic-reader links. No scripts, DOM mutations or requests. */
#ifndef MIOS_READLINKS_H
#define MIOS_READLINKS_H
#define RL_MAX 32u
#define RL_SCAN (512u*1024u)
typedef struct {unsigned a,b;} rl_span;
/* Remove literal dot segments without touching the query or encoded bytes. */
static void rl_normalize(char *out,unsigned base){
 unsigned r=base,w=base;if(out[r]!='/')return;
 while(out[r]=='/'){
  unsigned a=++r;while(out[r]&&out[r]!='/'&&out[r]!='?')r++;
  unsigned n=r-a;int dot=n==1&&out[a]=='.',up=n==2&&out[a]=='.'&&out[a+1]=='.';
  if(dot||up){if(up&&w>base){while(w>base&&out[w-1]!='/')w--;if(w>base)w--;}
   if(out[r]!='/'&&(w==base||out[w-1]!='/'))out[w++]='/';
  }else{out[w++]='/';for(unsigned j=0;j<n;j++)out[w++]=out[a+j];}
 }
 while(out[r])out[w++]=out[r++];out[w]=0;
}
/* Filter known non-text links by normalized path, not by query. This is a
 * presentation filter, not a MIME or security guarantee. */
static int rl_hex(unsigned c){c=mr_fold(c);return c>='0'&&c<='9'?(int)(c-'0'):c>='a'&&c<='f'?(int)(c-'a'+10):-1;}
static int rl_media(const char *path){
 char part[4096];unsigned n=0;
 for(unsigned i=0;path[i]&&path[i]!='?'&&path[i]!='#'&&n<sizeof part-1;i++){
  unsigned c=(unsigned char)path[i];
  if(c=='%'&&path[i+1]&&path[i+2]){int a=rl_hex(path[i+1]),b=rl_hex(path[i+2]);if(a>=0&&b>=0){unsigned v=(unsigned)(a*16+b);if(v>=33&&v<127){c=v;i+=2;}}}
  part[n++]=(char)mr_fold(c);
 }part[n]=0;
 if(starts_with_k(part,"/wiki/archivo:")||starts_with_k(part,"/wiki/file:")||starts_with_k(part,"/wiki/imagen:")||starts_with_k(part,"/wiki/image:"))return 1;
 static const char *const ext[]={".svg",".svgz",".png",".jpg",".jpeg",".gif",".webp",".ico",".bmp",".avif",".tif",".tiff",".mp4",".webm",".mp3",".ogg",".ogv",".wav"};
 for(unsigned i=0;i<sizeof ext/sizeof ext[0];i++){unsigned z=mf_len(ext[i]);if(n>=z&&mf_str(part+n-z,ext[i]))return 1;}
 return 0;
}
/* Decode the HTML ampersand entity; other entities are conservatively rejected.
 * Keep fragments out of requests. Only HTTPS, no credentials or account URLs. */
static int rl_url(const unsigned char *p,unsigned n,const char *base,char *out){
 char loc[4096],host[254],authority[260],port[6];const char *rest;unsigned k=0;
 while(n&&mf_space(*p)){p++;n--;}while(n&&mf_space(p[n-1]))n--;
 for(unsigned i=0;i<n;i++){
  unsigned c=p[i];if(c=='#')break;
  if(c=='&'&&i+5<=n&&http_prefix(p+i,n-i,"&amp;"))i+=4;
  else if(c=='&'){unsigned j=i+1;while(j<n&&j-i<=16&&((p[j]>='a'&&p[j]<='z')||(p[j]>='A'&&p[j]<='Z')||(p[j]>='0'&&p[j]<='9')||p[j]=='#'))j++;if(j<n&&p[j]==';')return 0;if(i+1<n&&p[i+1]=='#')return 0;}
  if(c<=32||c>=127||c=='\\'||c=='<'||c=='>'||c=='"'||c=='\''||k>=sizeof loc-1)return 0;loc[k++]=(char)c;
 }
 loc[k]=0;if(!k||!starts_with_k(base,"https://"))return 0;
 for(unsigned i=0;i<k&&loc[i]!='/'&&loc[i]!='?';i++)if(loc[i]==':'&&!starts_with_k(loc,"https://"))return 0;
 if(!http_join_url(base,loc,out)||!starts_with_k(out,"https://")||!http_authority(out,host,authority,port,&rest)||wb_account_url(out))return 0;
 rl_normalize(out,(unsigned)(rest-out));return !rl_media(rest);
}
/* Attribute spans: duplicate href and malformed attribute syntax rejected. */
static int rl_href(const unsigned char *p,unsigned i,unsigned e,rl_span *s){
 unsigned found=0;while(i<e){while(i<e&&mf_space(p[i]))i++;if(i==e)break;
  if(p[i]=='/'){if(i+1==e)break;return 0;}
  unsigned a=i;while(i<e&&!mf_space(p[i])&&p[i]!='='&&p[i]!='/'&&p[i]!='\''&&p[i]!='"'&&p[i]!='<')i++;
  if(i==a)return 0;int match=mf_eq(p+a,i-a,"href");while(i<e&&mf_space(p[i]))i++;
  unsigned b=i,z=i;if(i<e&&p[i]=='='){i++;while(i<e&&mf_space(p[i]))i++;if(i==e)return 0;unsigned q=p[i];
   if(q=='\''||q=='"'){b=++i;while(i<e&&p[i]!=q)i++;if(i==e)return 0;z=i++;if(i<e&&!mf_space(p[i])&&p[i]!='/')return 0;}
   else {b=i;while(i<e&&!mf_space(p[i])){if(p[i]=='\''||p[i]=='"'||p[i]=='<'||p[i]=='`')return 0;i++;}z=i;}
  }
  if(match){if(found++||z==b)return 0;s->a=b;s->b=z;}
 }return found==1;
}
/* Scan the whole document for base and inactive content, but collect only anchors
 * in the selected reading region. Fail closed on ambiguous markup. */
static int rl_scan(const unsigned char *p,unsigned n,unsigned a,unsigned b,const char *base,rl_span *out,unsigned cap){
 if(n>RL_SCAN||a>b||b>n)return -1;
 unsigned count=0,depth=0;const char *raw=0,*blocked[16];char url[4096];
 for(unsigned i=0;i<n;){
  if(p[i]!='<'){i++;continue;}
  if(raw){if(mf_tag(p,n,i+1,raw)){unsigned e=mf_end(p,n,i+1);if(e==n)return -1;raw=0;i=e+1;}else i++;continue;}
  if(http_prefix(p+i,n-i,"<!--")){i+=4;while(i<n&&!http_prefix(p+i,n-i,"-->"))i++;if(i==n)return -1;i+=3;continue;}
  unsigned j=i+1;if(j==n)return -1;
  if(p[j]=='!'){if(!mf_tag(p,n,j,"!doctype"))return -1;unsigned e=mf_end(p,n,j);if(e==n)return -1;i=e+1;continue;}
  int close=p[j]=='/';if(close)j++;unsigned k=j;while(j<n&&md_namech(p[j]))j++;
  if(j==k){i++;continue;}if(j==n||(!mf_space(p[j])&&p[j]!='>'&&p[j]!='/'))return -1;
  unsigned e=mf_end(p,n,j);if(e==n)return -1;
  static const char *const groups[]={"template","svg","math","noscript"};
  const char *group=0;for(unsigned z=0;z<sizeof groups/sizeof groups[0];z++)if(mf_eq(p+k,j-k,groups[z])){group=groups[z];break;}
  if(group){
   if(close){if(!depth||blocked[depth-1]!=group)return -1;depth--;}
   else {unsigned last=e;while(last>j&&mf_space(p[last-1]))last--;if(!(last>j&&p[last-1]=='/'&&(mf_str(group,"svg")||mf_str(group,"math")))){if(depth==16)return -1;blocked[depth++]=group;}}
   i=e+1;continue;
  }
  if(!close){
   if(mf_eq(p+k,j-k,"base")||mf_eq(p+k,j-k,"plaintext"))return -1;
   static const char *const inert[]={"/script","/style","/textarea","/title","/iframe","/xmp","/noembed","/noframes"};
   for(unsigned z=0;z<sizeof inert/sizeof inert[0];z++)if(mf_eq(p+k,j-k,inert[z]+1)){raw=inert[z];break;}
   if(!depth&&i>=a&&e<b&&mf_eq(p+k,j-k,"a")){
    rl_span s;if(rl_href(p,j,e,&s)&&rl_url(p+s.a,s.b-s.a,base,url)&&count<cap)out[count++]=s;
   }
  }
  i=e+1;
 }
 return raw||depth?-1:(int)count;
}
static unsigned rl_test(void){unsigned pass=0;char out[4096];rl_span s[RL_MAX];const char *base="https://example.org/dir/page?q=old";
#define RL(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
#define U(x,y) (rl_url((const unsigned char*)x,sizeof(x)-1,base,out)&&str_eq_k(out,y))
#define NO(x) (!rl_url((const unsigned char*)x,sizeof(x)-1,base,out))
#define SC(x) rl_scan((const unsigned char*)x,sizeof(x)-1,0,sizeof(x)-1,base,s,RL_MAX)
 RL("URL absoluta HTTPS",U("https://other.org/a","https://other.org/a"));
 RL("Ruta raiz y relativa",U("/a","https://example.org/a")&&U("articulo","https://example.org/dir/articulo")&&U("../articulo","https://example.org/articulo")&&U("./a/../b?q=1","https://example.org/dir/b?q=1"));
 RL("Consulta y ampersand",U("?a=1&amp;b=2","https://example.org/dir/page?a=1&b=2"));
 RL("Protocolo relativo",U("//other.org/a","https://other.org/a"));
 RL("Fragmento no enviado",U("/a#b","https://example.org/a")&&NO("#b"));
 RL("HTTP y esquemas rechazados",NO("http://example.org/")&&NO("javascript:1")&&NO("mailto:x"));
 RL("Credenciales y cuenta rechazadas",NO("https://u@example.org/a")&&NO("https://accounts.google.com/a"));
 RL("Enlace HTML reconocido",SC("<a href='/a'>A</a>")==1);
 RL("Comentarios, scripts y SVG inertes",SC("<!-- <a href='/x'>x</a> --><script><a href='/x'>x</a></script><a href='/a'>A</a>")==1&&SC("<svg><a href='/x'>x</a></svg><template><template><a href='/x'>x</a></template></template><a href='/a'>A</a>")==1);
 RL("Href duplicado rechazado",SC("<a href='/a' href='/b'>x</a>")==0);
 RL("Base y HTML incompleto rechazados",SC("<base href='/x'><a href='/a'>x</a>")==-1&&SC("<a href='/a'")==-1);
 {static const unsigned char doc[]="<a href='/x'>x</a><main><a href='/a'>a</a></main>";unsigned a,b;RL("Solo enlaces de lectura",mr_find(doc,sizeof doc-1,&a,&b)&&rl_scan(doc,sizeof doc-1,a,b,base,s,RL_MAX)==1&&doc[s[0].a+1]=='a');}
#undef SC
#undef NO
#undef U
#undef RL
 info_field("Enlaces lectura: ",pass,"/12");return pass;
}
#endif
