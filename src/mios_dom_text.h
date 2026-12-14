/* Bounded, inert HTML element projection. Not an HTML5 parser or browser DOM. */
#ifndef MIOS_DOM_TEXT_H
#define MIOS_DOM_TEXT_H
#define MD_MAX 16u
#define MD_SCAN 16384u
#define MD_PARTIAL 1u
#define MD_BAD 2u
#define MD_DUP 4u
#define MD_TEXT_CLIPPED 8u
#define MD_DEPTH 16u
typedef struct {char tag[12],id[24],text[40],attr[44];} md_node;
typedef struct {unsigned count,flags;md_node node[MD_MAX];} md_doc;
static int md_same(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static int md_namech(unsigned c){c=mf_lower(c);return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c==':';}
static int md_selected(const char *s){static const char *const names[]={"h1","h2","h3","p","a","input","button","label","div","span","li"};for(unsigned i=0;i<sizeof names/sizeof names[0];i++)if(md_same(s,names[i]))return 1;return 0;}
static void md_text(md_doc *d,md_node *x,unsigned c){unsigned k=mf_len(x->text);if(mf_space(c))c=' ';if(c<32||c>126)c='?';if(c==' '&&(!k||x->text[k-1]==' '))return;if(k+1>=sizeof x->text){d->flags|=MD_TEXT_CLIPPED;return;}x->text[k]=(char)c;x->text[k+1]=0;}
static unsigned md_entity(const unsigned char *p,unsigned n,unsigned *i){static const char *const names[]={"amp;","lt;","gt;","quot;","apos;","nbsp;"};static const char chars[]={'&','<','>','"','\'',' '};for(unsigned j=0;j<6;j++){unsigned z=mf_len(names[j]);if(z<=n-*i-1&&mf_eq(p+*i+1,z,names[j])){*i+=z;return chars[j];}}return '&';}
static void md_parse(const unsigned char *p,unsigned n,md_doc *d,int local){
 mf_zero(d,sizeof *d);if(n>MD_SCAN){n=MD_SCAN;d->flags|=MD_PARTIAL;}unsigned depth=0,stack[MD_DEPTH];
 for(unsigned i=0;i<n;i++){
  if(p[i]!='<'){unsigned c=p[i];if(c=='&')c=md_entity(p,n,&i);for(unsigned j=0;j<depth;j++)md_text(d,&d->node[stack[j]],c);continue;}
  if(n-i>=4&&p[i+1]=='!'&&p[i+2]=='-'&&p[i+3]=='-'){i+=4;while(i+2<n&&!(p[i]=='-'&&p[i+1]=='-'&&p[i+2]=='>'))i++;if(i+2>=n){d->flags|=MD_BAD;break;}i+=2;continue;}
  unsigned a=i+1;if(a>=n){d->flags|=MD_BAD;break;}
  if(p[a]=='!'){unsigned e=mf_end(p,n,a);if(e==n){d->flags|=MD_BAD;break;}if(!mf_tag(p,n,a,"!doctype")){d->flags|=MD_BAD;break;}i=e;continue;}
  int close=p[a]=='/';if(close)a++;unsigned b=a;while(b<n&&md_namech(p[b]))b++;
  if(b==a){for(unsigned j=0;j<depth;j++)md_text(d,&d->node[stack[j]],'<');continue;}
  if(b<n&&!mf_space(p[b])&&p[b]!='>'&&p[b]!='/'){d->flags|=MD_BAD;break;}
  unsigned e=mf_end(p,n,b);if(e==n){d->flags|=MD_BAD;break;}i=e;
  if(b-a>=12)continue;
  char tag[12];for(unsigned j=0;j<b-a;j++)tag[j]=(char)mf_lower(p[a+j]);tag[b-a]=0;
  if(!close){
   if(md_same(tag,"template")||md_same(tag,"svg")||md_same(tag,"math")||md_same(tag,"plaintext")||md_same(tag,"noscript")){d->flags|=MD_PARTIAL;break;}
   if(md_same(tag,"script")||md_same(tag,"style")||md_same(tag,"textarea")||md_same(tag,"title")||md_same(tag,"iframe")||md_same(tag,"xmp")||md_same(tag,"noembed")||md_same(tag,"noframes")){
    unsigned z=e+1;for(;z<n;z++)if(p[z]=='<'&&z+2<n&&p[z+1]=='/'&&mf_tag(p,n,z+2,tag))break;
    if(z==n){d->flags|=MD_BAD;break;}i=mf_end(p,n,z+2);if(i==n){d->flags|=MD_BAD;break;}continue;
   }
  }
  if(!md_selected(tag))continue;
  if(close){if(md_same(tag,"input")||!depth||!md_same(d->node[stack[depth-1]].tag,tag)){d->flags|=MD_BAD;break;}depth--;continue;}
  if(d->count==MD_MAX||depth==MD_DEPTH){d->flags|=MD_PARTIAL;break;}
  int input=md_same(tag,"input");if(input){char type[24];int t=mf_attr(p,b,e,"type",type,sizeof type);if(t<0||mf_has(p,b,e,"disabled")){continue;}if(t&&!mf_str(type,"text")&&!mf_str(type,"search"))continue;}
  md_node *x=&d->node[d->count];for(unsigned j=0;j<=b-a;j++)x->tag[j]=tag[j];
  if(mf_attr(p,b,e,"id",x->id,sizeof x->id)<0){x->id[0]=0;d->flags|=MD_PARTIAL;}
  if(x->id[0])for(unsigned j=0;j<d->count;j++)if(md_same(x->id,d->node[j].id))d->flags|=MD_DUP;
  if(md_same(tag,"a")&&mf_attr(p,b,e,"href",x->attr,sizeof x->attr)<0){x->attr[0]=0;d->flags|=MD_PARTIAL;}
  if(input&&local&&mf_attr(p,b,e,"value",x->attr,sizeof x->attr)<0){x->attr[0]=0;d->flags|=MD_PARTIAL;}
  if(!input)stack[depth++]=d->count;
  d->count++;
 }
 if(depth)d->flags|=MD_BAD;
 for(unsigned j=0;j<d->count;j++){unsigned k=mf_len(d->node[j].text);if(k&&d->node[j].text[k-1]==' ')d->node[j].text[k-1]=0;}
}
static const char md_fixture[]="<h1 id='titulo'>ARGOS Academic</h1><p id='estado'>Listo</p><a id='enlace' href='/articulo'>Leer</a><input id='q' value='Sistemas'>";
#endif
