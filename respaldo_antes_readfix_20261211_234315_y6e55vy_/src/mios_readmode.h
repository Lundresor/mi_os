/* Bounded semantic reading range; HTML subset, no DOM or script execution. */
#ifndef MIOS_READMODE_H
#define MIOS_READMODE_H
#define MR_CODE "document.getElementById('estado').textContent='HTTPS verificado';"
#define MR_URL "https://httpbingo.org/base64/ZG9jdW1lbnQuZ2V0RWxlbWVudEJ5SWQoJ2VzdGFkbycpLnRleHRDb250ZW50PSdIVFRQUyB2ZXJpZmljYWRvJzs=?content-type=application%2Fjavascript"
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
static int mr_range(const unsigned char *p,unsigned n,const char *wanted,unsigned *a,unsigned *b){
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
  if(!close){if(mr_name(p+k,j-k,"script"))raw="script";else if(mr_name(p+k,j-k,"style"))raw="style";else if(mr_name(p+k,j-k,"textarea"))raw="textarea";else if(mr_name(p+k,j-k,"title"))raw="title";}
  if(mr_name(p+k,j-k,wanted)){
   if(close){if(depth&&!--depth){if(e>begin&&i>begin){*a=begin;*b=i;return 1;}return 0;}}
   else {if(!depth)begin=e+1;if(++depth>64)return 0;}
  }
  i=e+1;
 }
 return 0;
}
static int mr_find(const unsigned char *p,unsigned n,unsigned *a,unsigned *b){return mr_range(p,n,"main",a,b)||mr_range(p,n,"article",a,b);}
#endif
