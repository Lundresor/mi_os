/* Bounded script inventory. Not an HTML5 tokenizer. Never authorizes web code. */
#ifndef MIOS_SCRIPTS_H
#define MIOS_SCRIPTS_H
#define MSCR_SCAN 16384u
#define MSCR_MAX 8u
#define MSCR_BAD 1u
#define MSCR_LIMIT 2u
#define MSCR_UNSUPPORTED 4u
#define MSCR_INLINE 1u
#define MSCR_EXTERNAL 2u
#define MSCR_MODULE 3u
#define MSCR_DATA 4u
#define MSCR_UNKNOWN 5u
typedef struct {unsigned kind,offset,len,plain;char src[160];} mscr_item;
typedef struct {unsigned count,flags,has_base;mscr_item items[MSCR_MAX];} mscr_doc;
static int mscr_letter(unsigned c){c=mf_lower(c);return c>='a'&&c<='z';}
static unsigned mscr_raw_end(const unsigned char *p,unsigned n,unsigned a,const char *tag,unsigned *end){
 for(unsigned z=a;z<n;z++)if(p[z]=='<'&&z+2<n&&p[z+1]=='/'&&mf_tag(p,n,z+2,tag)){
  unsigned k=z+2+mf_len(tag);while(k<n&&mf_space(p[k]))k++;
  if(k<n&&p[k]=='>'){*end=k;return z;}return n;
 }return n;
}
static void mscr_parse(const unsigned char *p,unsigned n,mscr_doc *d){
 mf_zero(d,sizeof *d);if(n>MSCR_SCAN){n=MSCR_SCAN;d->flags|=MSCR_LIMIT;}
 for(unsigned i=0;i<n;i++){
  if(p[i]==0){d->flags|=MSCR_BAD;break;}
  if(p[i]!='<')continue;
  if(i+1==n){d->flags|=MSCR_BAD;break;}
  if(n-i>=4&&p[i+1]=='!'&&p[i+2]=='-'&&p[i+3]=='-'){
   unsigned z=i+4;while(z+2<n&&!(p[z]=='-'&&p[z+1]=='-'&&p[z+2]=='>'))z++;
   if(z+2>=n){d->flags|=MSCR_BAD;break;}i=z+2;continue;
  }
  unsigned a=i+1;
  if(p[a]=='!'){if(!mf_tag(p,n,a,"!doctype")){d->flags|=MSCR_UNSUPPORTED;break;}unsigned e=mf_end(p,n,a);if(e==n){d->flags|=MSCR_BAD;break;}i=e;continue;}
  int closing=p[a]=='/';if(closing)a++;
  if(a==n||!mscr_letter(p[a])){if(closing||p[i+1]=='?'){d->flags|=MSCR_UNSUPPORTED;break;}continue;}
  unsigned b=a;while(b<n&&!mf_space(p[b])&&p[b]!='>'&&p[b]!='/')b++;
  unsigned e=mf_end(p,n,b);if(e==n){d->flags|=MSCR_BAD;break;}i=e;
  if(closing){if(mf_eq(p+a,b-a,"script")){d->flags|=MSCR_BAD;break;}continue;}
  if(mf_eq(p+a,b-a,"template")||mf_eq(p+a,b-a,"svg")||mf_eq(p+a,b-a,"math")||mf_eq(p+a,b-a,"noscript")||mf_eq(p+a,b-a,"plaintext")){d->flags|=MSCR_UNSUPPORTED;break;}
  const char *raw=0;static const char *const raws[]={"script","style","title","textarea","iframe","xmp","noembed","noframes"};
  for(unsigned j=0;j<sizeof raws/sizeof raws[0];j++)if(mf_eq(p+a,b-a,raws[j])){raw=raws[j];break;}
  if(mf_eq(p+a,b-a,"base"))d->has_base=1;
  if(!raw)continue;
  unsigned end=0,z=mscr_raw_end(p,n,e+1,raw,&end);if(z==n){d->flags|=MSCR_BAD;break;}i=end;
  if(!mf_str(raw,"script"))continue;
  if(d->count==MSCR_MAX){d->flags|=MSCR_LIMIT;break;}
  mscr_item *x=&d->items[d->count++];x->offset=e+1;x->len=z-e-1;
  char type[64],src[160];int t=mf_attr(p,b,e,"type",type,sizeof type),s=mf_attr(p,b,e,"src",src,sizeof src);
  unsigned k=b;while(k<e&&mf_space(p[k]))k++;
  x->plain=k==e;
  if(t<0||s<0||(s&&!src[0])){x->kind=MSCR_UNKNOWN;d->flags|=MSCR_UNSUPPORTED;}
  else if(t&&mf_str(type,"module"))x->kind=MSCR_MODULE;
  else if(t&&*type&&!mf_str(type,"text/javascript")&&!mf_str(type,"application/javascript"))x->kind=MSCR_DATA;
  else x->kind=s?MSCR_EXTERNAL:MSCR_INLINE;
  if(s==1)for(unsigned j=0;j<=mf_len(src);j++)x->src[j]=src[j];
 }
}
/* Only explicitly trusted local documents: one plain inline ASCII script. */
static int mscr_local_source(const unsigned char *p,unsigned n,char *out,unsigned cap){
 mscr_doc d;if(!cap)return 0;out[0]=0;mscr_parse(p,n,&d);
 if(d.flags||d.count!=1)return 0;mscr_item *x=&d.items[0];
 if(x->kind!=MSCR_INLINE||!x->plain||!x->len||x->len>=cap||x->offset>n||x->len>n-x->offset)return 0;
 for(unsigned i=0;i<x->len;i++){unsigned c=p[x->offset+i];if((c<32||c>126)&&c!=9&&c!=10&&c!=13)return 0;
  /* Conservative: reject HTML comment/escaped script states and nested script-like text. */
  if(c=='<')return 0;
 }
 for(unsigned i=0;i<x->len;i++)out[i]=(char)p[x->offset+i];out[x->len]=0;return 1;
}
/* Validate every script before any execution. Local authored HTML only. */
#define MSCR_LOCAL_MAX 4u
#define MSCR_LOCAL_CAP 2048u
static int mscr_local_ascii(const unsigned char *p,unsigned n){
 if(!n||n>=MSCR_LOCAL_CAP)return 0;
 for(unsigned i=0;i<n;i++){unsigned c=p[i];if(((c<32||c>126)&&c!=9&&c!=10&&c!=13)||c=='<')return 0;}
 return 1;
}
static int mscr_local_plan(const unsigned char *p,unsigned n,mscr_doc *d){
 if(!n||n>MSCR_SCAN)return 0;
 mscr_parse(p,n,d);
 if(d->flags||d->has_base||!d->count||d->count>MSCR_LOCAL_MAX)return 0;
 for(unsigned i=0;i<d->count;i++){
  const mscr_item *x=&d->items[i];
  if(x->kind!=MSCR_INLINE||!x->plain||x->offset>n||x->len>n-x->offset||!mscr_local_ascii(p+x->offset,x->len))return 0;
 }
 return 1;
}
#endif
