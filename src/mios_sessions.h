#ifndef MIOS_SESSIONS_H
#define MIOS_SESSIONS_H
/* Deliberately narrow session-cookie laboratory: no network hooks. */
typedef struct {char host[254],name[40],value[128];} ms_cookie;
static int ms_octet(unsigned c){return c==33||(c>=35&&c<=43)||(c>=45&&c<=58)||(c>=60&&c<=91)||(c>=93&&c<=126);}
static int ms_parse(ms_cookie *out,const char *host,const char *s){
 ms_cookie c;mf_zero(out,sizeof *out);mf_zero(&c,sizeof c);
 unsigned h=mf_len(host),n=0,v=0,secure=0,path=0,httponly=0;
 if(!h||h>=sizeof c.host)return 0;
 for(unsigned i=0;i<h;i++){unsigned x=mf_lower((unsigned char)host[i]);if(!((x>='a'&&x<='z')||(x>='0'&&x<='9')||x=='.'||x=='-'))return 0;c.host[i]=x;}
 while(*s&&*s!='='){if(n+1>=sizeof c.name)return 0;c.name[n++]=*s++;}
 if(*s++!='='||!mf_name(c.name))return 0;
 while(*s&&*s!=';'){if(v+1>=sizeof c.value||!ms_octet((unsigned char)*s))return 0;c.value[v++]=*s++;}
 while(*s){if(*s++!=';')return 0;while(*s==' '||*s==9)s++;const char *a=s;while(*s&&*s!=';')s++;unsigned z=s-a;while(z&&(a[z-1]==' '||a[z-1]==9))z--;
 if(mf_eq((const unsigned char*)a,z,"secure")){if(secure++)return 0;}
 else if(mf_eq((const unsigned char*)a,z,"httponly")){if(httponly++)return 0;}
 else if(z==6&&mf_eq((const unsigned char*)a,5,"path=")&&a[5]=='/'){if(path++)return 0;}
 else return 0; /* Domain, Expires, Max-Age, SameSite and other attributes not supported. */
 }
 if(!secure||!path||!httponly)return 0;
 /* Prefix semantics not implemented; reject rather than misinterpret. */
 if(c.name[0]=='_'&&c.name[1]=='_')return 0;
 *out=c;return 1;
}
static int ms_header(const ms_cookie *c,const char *host,int tls,char *out,unsigned cap){
 unsigned n=0;if(!cap)return 0;out[0]=0;
 if(!tls||!c->name[0]||!mf_str(host,c->host))return 0;
 const char *parts[]={"Cookie: ",c->name,"=",c->value,"\r\n"};
 for(unsigned j=0;j<5;j++)for(unsigned i=0;parts[j][i];i++)if(!mf_put(out,cap,&n,parts[j][i])){out[0]=0;return 0;}
 return 1;
}
/* Only public search fields, root-relative actions, HTTPS and no query in action. */
static int ms_search_fields(const mf_form *f){unsigned q=0;if(!f->count||f->count>MF_FIELDS)return 0;for(unsigned i=0;i<f->count;i++){
 const char *n=f->field[i].name;
 if(mf_str(n,"q")||mf_str(n,"query")||mf_str(n,"search"))q++;
 else if(!(mf_str(n,"author")||mf_str(n,"autor")||mf_str(n,"title")||mf_str(n,"titulo")||mf_str(n,"year")||mf_str(n,"anio")))return 0;
 for(unsigned j=0;j<i;j++)if(mf_str(n,f->field[j].name))return 0;
 }return q==1;}
static int ms_action(const char *s){if(!(mf_str(s,"/search")||mf_str(s,"/buscar")||mf_str(s,"/get")||mf_str(s,"/scholar")))return 0;unsigned seg=0;for(unsigned i=1;s[i];i++){unsigned c=s[i];if(c=='/'){if(!seg)return 0;seg=0;continue;}if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;seg++;}return seg!=0;}
static int ms_url(const char *base,const mf_form *f,char *out,unsigned cap){
 unsigned n=0;char query[1024];if(!cap)return 0;out[0]=0;
 if(f->flags||!ms_search_fields(f)||!ms_action(f->action)||!mf_query(f,query,sizeof query))return 0;
 const char *scheme="https://";for(unsigned i=0;scheme[i];i++)if(base[i]!=scheme[i])return 0;
 unsigned end=8;while(base[end]&&base[end]!='/'&&base[end]!='?'){unsigned c=base[end];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'))return 0;end++;}
 if(end==8||end>261)return 0;
 for(unsigned i=0;i<end;i++)if(!mf_put(out,cap,&n,base[i]))goto fail;
 for(unsigned i=0;f->action[i];i++)if(!mf_put(out,cap,&n,f->action[i]))goto fail;
 if(!mf_put(out,cap,&n,'?'))goto fail;
 for(unsigned i=0;query[i];i++)if(!mf_put(out,cap,&n,query[i]))goto fail;
 return 1;
 fail:out[0]=0;return 0;
}
#endif
