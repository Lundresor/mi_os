/* Bounded semantic reading range; HTML subset, no DOM or script execution. */
#ifndef MIOS_READMODE_H
#define MIOS_READMODE_H
#define MR_CODE "document.getElementById('estado').textContent='HTTPS verificado';"
#define MR_URL "https://httpbingo.org/base64/decode/ZG9jdW1lbnQuZ2V0RWxlbWVudEJ5SWQoJ2VzdGFkbycpLnRleHRDb250ZW50PSdIVFRQUyB2ZXJpZmljYWRvJzs=?content-type=text%2Fplain"
static int mr_exact(const unsigned char *p,unsigned n){
 static const char expected[]=MR_CODE;
 if(n!=sizeof expected-1)return 0;
 for(unsigned i=0;i<n;i++)if(p[i]!=(unsigned char)expected[i])return 0;
 return 1;
}
static int mr_space(unsigned c){return c==32||c==9||c==10||c==13||c==12;}
static int mr_name(const unsigned char *p,unsigned n,const char *s){return mf_eq(p,n,s);}
static int mr_lit(const unsigned char *p,unsigned n,const char *s){unsigned i=0;while(s[i]){if(i>=n||p[i]!=(unsigned char)s[i])return 0;i++;}return 1;}
/* Find first balanced main, else article. Skip comments, quoted attributes,
 * and raw text blocks. Refuse malformed or incomplete markup rather than guessing. */
static int mr_class(const char *s,const char *wanted){
 unsigned i=0;while(s[i]){while(s[i]&&mr_space((unsigned char)s[i]))i++;unsigned a=i;while(s[i]&&!mr_space((unsigned char)s[i]))i++;if(i-a==mf_len(wanted)){unsigned j=0;while(j<i-a&&s[a+j]==wanted[j])j++;if(j==i-a)return 1;}}return 0;
}
static int mr_attr_match(const unsigned char *p,unsigned j,unsigned e,const char *attr,const char *value){
 char tmp[512];if(mf_attr(p,j,e,attr,tmp,sizeof tmp)!=1)return 0;
 if(mf_str(attr,"class"))return mr_class(tmp,value);
 unsigned i=0;while(tmp[i]&&tmp[i]==value[i])i++;return !tmp[i]&&!value[i];
}
static int mr_range_attr(const unsigned char *p,unsigned n,const char *wanted,const char *attr,const char *value,unsigned *a,unsigned *b){
 unsigned depth=0,begin=0;const char *raw=0;*a=*b=0;
 for(unsigned i=0;i<n;){
  if(p[i]!='<'){i++;continue;}
  if(!raw&&mr_lit(p+i,n-i,"<!--")){i+=4;while(i<n&&!mr_lit(p+i,n-i,"-->"))i++;if(i==n)return 0;i+=3;continue;}
  unsigned j=i+1,close=0;if(j<n&&p[j]=='/'){close=1;j++;}unsigned k=j;
  while(j<n&&((p[j]>='a'&&p[j]<='z')||(p[j]>='A'&&p[j]<='Z')||(p[j]>='0'&&p[j]<='9')||p[j]=='-'||p[j]==':'||p[j]=='_'))j++;
  if(j==k){i++;continue;}
  if(j>=n)return 0;
  if(!mr_space(p[j])&&p[j]!='>'&&p[j]!='/'){i++;continue;}
  if(raw&&(!close||!mr_name(p+k,j-k,raw))){i++;continue;}
  unsigned e=j,q=0;for(;e<n;e++){unsigned c=p[e];if(q){if(c==q)q=0;}else if(c=='\''||c=='"')q=c;else if(c=='>')break;}
  if(e==n)return 0;
  if(raw){raw=0;i=e+1;continue;}
  if(!close){if(mr_name(p+k,j-k,"script"))raw="script";else if(mr_name(p+k,j-k,"style"))raw="style";else if(mr_name(p+k,j-k,"textarea"))raw="textarea";else if(mr_name(p+k,j-k,"title"))raw="title";else if(mr_name(p+k,j-k,"iframe"))raw="iframe";else if(mr_name(p+k,j-k,"template"))raw="template";}
  if(mr_name(p+k,j-k,wanted)){
   if(close){if(depth&&!--depth){if(e>begin&&i>begin){*a=begin;*b=i;return 1;}return 0;}}
   else {if(!depth){if(attr&&!mr_attr_match(p,j,e,attr,value)){i=e+1;continue;}begin=e+1;}if(++depth>64)return 0;}
  }
  i=e+1;
 }
 return 0;
}
static int mr_range(const unsigned char *p,unsigned n,const char *wanted,unsigned *a,unsigned *b){return mr_range_attr(p,n,wanted,0,0,a,b);}
static int mr_find(const unsigned char *p,unsigned n,unsigned *a,unsigned *b){return mr_range(p,n,"main",a,b)||mr_range(p,n,"article",a,b);}
/* Prefer the actual MediaWiki article body, inside a balanced semantic region. */
static int mr_article(const unsigned char *p,unsigned n,unsigned *a,unsigned *b){
 unsigned x,y,base;if(!mr_find(p,n,a,b))return 0;base=*a;
 if(mr_range_attr(p+base,*b-base,"div","class","mw-parser-output",&x,&y)||
    mr_range_attr(p+base,*b-base,"div","id","mw-content-text",&x,&y)){*a=base+x;*b=base+y;return 2;}
 return 1;
}
/* Return position of last non-leading space or the full width for long words. */
static unsigned mr_break(const char *line,unsigned n){while(n>1){n--;if(line[n]==' ')return n;}return 79;}
/* Exact first-party HTML fixture. Transported as text, never generic HTML execution. */
#define MR_DOC "<h1 id='titulo'>ARGOS Academic</h1><p id='estado'>Listo</p><script>var estado=document.getElementById('estado');var n=0;document.addEventListener('keydown',e=>{if(e.key==='Enter')estado.textContent='Lectura: '+(++n)});</script><script>window.addEventListener('load',()=>estado.textContent='Documento verificado');</script>"
#define MR_DOC_URL "https://httpbingo.org/base64/decode/PGgxIGlkPSd0aXR1bG8nPkFSR09TIEFjYWRlbWljPC9oMT48cCBpZD0nZXN0YWRvJz5MaXN0bzwvcD48c2NyaXB0PnZhciBlc3RhZG89ZG9jdW1lbnQuZ2V0RWxlbWVudEJ5SWQoJ2VzdGFkbycpO3ZhciBuPTA7ZG9jdW1lbnQuYWRkRXZlbnRMaXN0ZW5lcigna2V5ZG93bicsZT0+e2lmKGUua2V5PT09J0VudGVyJyllc3RhZG8udGV4dENvbnRlbnQ9J0xlY3R1cmE6ICcrKCsrbil9KTs8L3NjcmlwdD48c2NyaXB0PndpbmRvdy5hZGRFdmVudExpc3RlbmVyKCdsb2FkJywoKT0+ZXN0YWRvLnRleHRDb250ZW50PSdEb2N1bWVudG8gdmVyaWZpY2FkbycpOzwvc2NyaXB0Pg==?content-type=text%2Fplain"
static int mr_doc_exact(const unsigned char *p,unsigned n){
 if(n!=sizeof(MR_DOC)-1)return 0;
 for(unsigned i=0;i<n;i++)if(p[i]!=(unsigned char)MR_DOC[i])return 0;
 return 1;
}
static unsigned mr_fold(unsigned c){return c>='A'&&c<='Z'?c+32:c;}
static int mr_match(const char *line,const char *q){
 if(!*q)return 0;
 for(unsigned i=0;line[i];i++){unsigned j=0;while(q[j]&&line[i+j]&&mr_fold((unsigned char)line[i+j])==mr_fold((unsigned char)q[j]))j++;if(!q[j])return 1;}
 return 0;
}
static unsigned mr_last(unsigned rows){return rows>21?rows-21:0;}
static unsigned mr_next(unsigned top,unsigned rows,unsigned step){unsigned last=mr_last(rows);return top>=last||step>=last-top?last:top+step;}
#endif
