/* MiOS Lite: bounded, inert HTML form reader. No script execution or submission. */
#ifndef MIOS_FORMS_H
#define MIOS_FORMS_H
#define MF_MAX 4u
#define MF_FIELDS 8u
#define MF_SCAN (256u*1024u)
#define MF_UNSUPPORTED 1u
#define MF_SENSITIVE 2u
#define MF_LIMIT 4u
#define MF_MALFORMED 8u
typedef struct {char name[40],value[80];} mf_field;
typedef struct {char action[160],method[12]; unsigned flags,count; mf_field field[MF_FIELDS];} mf_form;
typedef struct {unsigned count,flags; mf_form form[MF_MAX];} mf_doc;
static unsigned mf_len(const char *s){unsigned n=0;while(s[n])n++;return n;}
static unsigned mf_lower(unsigned c){return c>='A'&&c<='Z'?c+32:c;}
static int mf_space(unsigned c){return c==32||c==9||c==10||c==13||c==12;}
static int mf_eq(const unsigned char *p,unsigned n,const char *s){unsigned i=0;while(s[i]){if(i>=n||mf_lower(p[i])!=(unsigned char)s[i])return 0;i++;}return i==n;}
static int mf_str(const char *a,const char *b){return mf_eq((const unsigned char*)a,mf_len(a),b);}
static void mf_zero(void *p,unsigned n){unsigned char *q=p;while(n--)*q++=0;}
static int mf_copy(char *d,unsigned cap,const unsigned char *s,unsigned n){if(n>=cap)return 0;for(unsigned i=0;i<n;i++)if(s[i]<32||s[i]>126||s[i]=='&')return 0;for(unsigned i=0;i<n;i++)d[i]=s[i];d[n]=0;return 1;}
static unsigned mf_end(const unsigned char *p,unsigned n,unsigned i){unsigned q=0;for(;i<n;i++){unsigned c=p[i];if(q){if(c==q)q=0;}else if(c=='\''||c=='"')q=c;else if(c=='>')return i;}return n;}
/* Returns 0 absent, 1 found, -1 malformed/duplicate/truncated. */
static int mf_attr(const unsigned char *p,unsigned i,unsigned e,const char *key,char *dst,unsigned cap){int found=0;dst[0]=0;while(i<e){while(i<e&&mf_space(p[i]))i++;if(i==e||p[i]=='/')break;unsigned a=i;while(i<e&&!mf_space(p[i])&&p[i]!='='&&p[i]!='/')i++;if(i==a)return -1;int match=mf_eq(p+a,i-a,key);while(i<e&&mf_space(p[i]))i++;unsigned b=i,z=i;if(i<e&&p[i]=='='){i++;while(i<e&&mf_space(p[i]))i++;if(i==e)return -1;unsigned q=p[i];if(q=='\''||q=='"'){b=++i;while(i<e&&p[i]!=q)i++;if(i==e)return -1;z=i++;}else{b=i;while(i<e&&!mf_space(p[i]))i++;z=i;}}if(match){if(found++||!mf_copy(dst,cap,p+b,z-b))return -1;}}return found;}
static int mf_has(const unsigned char *p,unsigned a,unsigned e,const char *key){char scratch[80];return mf_attr(p,a,e,key,scratch,sizeof scratch)!=0;}
static int mf_name(const char *s){if(!*s)return 0;for(;*s;s++){unsigned c=*s;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return 0;}return 1;}
static int mf_tag(const unsigned char *p,unsigned n,unsigned i,const char *name){unsigned z=mf_len(name);return i+z<n&&mf_eq(p+i,z,name)&&(mf_space(p[i+z])||p[i+z]=='>'||p[i+z]=='/');}
static void mf_parse(const unsigned char *p,unsigned n,mf_doc *d){mf_zero(d,sizeof *d);if(n>MF_SCAN){n=MF_SCAN;d->flags|=MF_LIMIT;}mf_form *f=0;const char *raw=0;
 for(unsigned i=0;i<n;i++){
  if(p[i]!='<')continue;
  if(raw){if(mf_tag(p,n,i+1,raw)){unsigned e=mf_end(p,n,i+1);if(e==n){d->flags|=MF_MALFORMED;break;}raw=0;i=e;}continue;}
  if(i+4<=n&&p[i+1]=='!'&&p[i+2]=='-'&&p[i+3]=='-'){i+=4;while(i+2<n&&!(p[i]=='-'&&p[i+1]=='-'&&p[i+2]=='>'))i++;if(i+2>=n){d->flags|=MF_MALFORMED;break;}i+=2;continue;}
  unsigned a=i+1,e=mf_end(p,n,a);if(e==n){d->flags|=MF_MALFORMED;break;}unsigned b=a;while(b<e&&!mf_space(p[b])&&p[b]!='/')b++;if(p[a]=='/'){b=a+1;while(b<e&&!mf_space(p[b])&&p[b]!='/')b++;}
  if(mf_eq(p+a,b-a,"script"))raw="/script";else if(mf_eq(p+a,b-a,"style"))raw="/style";else if(mf_eq(p+a,b-a,"title"))raw="/title";else if(mf_eq(p+a,b-a,"textarea")){raw="/textarea";if(f)f->flags|=MF_UNSUPPORTED;}else if(mf_eq(p+a,b-a,"template")){raw="/template";d->flags|=MF_UNSUPPORTED;}else if(mf_eq(p+a,b-a,"iframe")){raw="/iframe";d->flags|=MF_UNSUPPORTED;}
  else if(mf_eq(p+a,b-a,"form")){
   if(f){d->flags|=MF_MALFORMED;break;}if(d->count==MF_MAX){d->flags|=MF_LIMIT;break;}f=&d->form[d->count++];
   int m=mf_attr(p,b,e,"method",f->method,sizeof f->method),u=mf_attr(p,b,e,"action",f->action,sizeof f->action);
   if(m==0){f->method[0]='g';f->method[1]='e';f->method[2]='t';f->method[3]=0;}
   if(m<0||u<0)f->flags|=MF_MALFORMED;
   if(!mf_str(f->method,"get")||mf_has(p,b,e,"onsubmit")||mf_has(p,b,e,"target")||mf_has(p,b,e,"enctype"))f->flags|=MF_UNSUPPORTED;
  }else if(mf_eq(p+a,b-a,"/form")){if(!f){d->flags|=MF_MALFORMED;break;}f=0;}
  else if(mf_eq(p+a,b-a,"input")){
   if(mf_has(p,b,e,"form"))d->flags|=MF_UNSUPPORTED;
   if(f){char type[24],name[40],value[80];int t=mf_attr(p,b,e,"type",type,sizeof type),nm=mf_attr(p,b,e,"name",name,sizeof name);
    if(t<0||nm<0){f->flags|=MF_MALFORMED;}
    else if(mf_str(type,"password")||mf_str(type,"hidden")||mf_str(type,"file")){f->flags|=MF_SENSITIVE;}
    else if(mf_has(p,b,e,"disabled")){/* Disabled controls are not editable. */}
    else if(mf_str(type,"submit")||mf_str(type,"button")||mf_str(type,"reset")){if(nm||mf_has(p,b,e,"formaction")||mf_has(p,b,e,"formmethod"))f->flags|=MF_UNSUPPORTED;}
    else if(t==0||mf_str(type,"text")||mf_str(type,"search")){
     if(nm>0&&mf_name(name)&&!mf_has(p,b,e,"readonly")&&!mf_has(p,b,e,"oninput")&&!mf_has(p,b,e,"onchange")&&!mf_has(p,b,e,"required")&&!mf_has(p,b,e,"pattern")&&!mf_has(p,b,e,"maxlength")&&!mf_has(p,b,e,"minlength")){
      if(f->count==MF_FIELDS)f->flags|=MF_LIMIT;
      else if(mf_attr(p,b,e,"value",value,sizeof value)<0)f->flags|=MF_UNSUPPORTED;
      else{mf_field *x=&f->field[f->count++];mf_copy(x->name,sizeof x->name,(const unsigned char*)name,mf_len(name));mf_copy(x->value,sizeof x->value,(const unsigned char*)value,mf_len(value));}
     }else if(nm!=0)f->flags|=MF_UNSUPPORTED;
    }else f->flags|=MF_UNSUPPORTED;
   }
  }else if(f&&(mf_eq(p+a,b-a,"select")||mf_eq(p+a,b-a,"fieldset")||mf_eq(p+a,b-a,"button")))f->flags|=MF_UNSUPPORTED;
  else if(mf_eq(p+a,b-a,"base"))d->flags|=MF_UNSUPPORTED;
  i=e;
 }
 if(f||raw)d->flags|=MF_MALFORMED;
}
static int mf_put(char *out,unsigned cap,unsigned *n,unsigned c){if(*n+1>=cap)return 0;out[(*n)++]=c;out[*n]=0;return 1;}
static int mf_encode(char *out,unsigned cap,unsigned *n,const char *s){const char *hex="0123456789ABCDEF";for(;*s;s++){unsigned c=(unsigned char)*s;if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='*'){if(!mf_put(out,cap,n,c))return 0;}else if(c==' '){if(!mf_put(out,cap,n,'+'))return 0;}else if(!mf_put(out,cap,n,'%')||!mf_put(out,cap,n,hex[c>>4])||!mf_put(out,cap,n,hex[c&15]))return 0;}return 1;}
static int mf_query(const mf_form *f,char *out,unsigned cap){if(!cap)return 0;out[0]=0;if(f->flags||!f->count||!mf_str(f->method,"get"))return 0;unsigned n=0;for(unsigned i=0;i<f->count;i++){if((i&&!mf_put(out,cap,&n,'&'))||!mf_encode(out,cap,&n,f->field[i].name)||!mf_put(out,cap,&n,'=')||!mf_encode(out,cap,&n,f->field[i].value)){out[0]=0;return 0;}}return 1;}
#endif
