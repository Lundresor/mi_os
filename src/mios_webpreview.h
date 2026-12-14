/* Bounded projection of public HTML as inert text, never executable source. */
#ifndef MIOS_WEBPREVIEW_H
#define MIOS_WEBPREVIEW_H
#define MWP_MAX 8u
#define MWP_LINE 64u
/* Accept only an unambiguous HTML MIME header. No folded or duplicate types. */
static int mwp_mime_type(const unsigned char *p,unsigned n,const char *type){
 unsigned seen=0;int valid=0;
 if(!n||n>16384u)return 0;
 for(unsigned i=0;i<n;){unsigned e=i;while(e+1<n&&!(p[e]==13&&p[e+1]==10))e++;
  if(e+1>=n)return 0;if(e==i)return e+2==n&&seen==1&&valid;
  for(unsigned k=i;k<e;k++)if((p[k]<32&&p[k]!=9)||p[k]>126)return 0;
  if(i&&(p[i]==' '||p[i]==9))return 0;
  unsigned j=i;while(j<e&&p[j]!=':')j++;if(i&&j==e)return 0;
  if(i&&mf_eq(p+i,j-i,"content-type")){
   if(seen++)return 0;unsigned a=j+1,b=e;while(a<b&&(p[a]==' '||p[a]==9))a++;while(b>a&&(p[b-1]==' '||p[b-1]==9))b--;
   unsigned z=a;while(z<b&&p[z]!=';')z++;unsigned t=z;while(t>a&&(p[t-1]==' '||p[t-1]==9))t--;
   valid=mf_eq(p+a,t-a,type);
   if(z<b){z++;while(z<b&&(p[z]==' '||p[z]==9))z++;if(!mf_eq(p+z,b-z,"charset=utf-8")&&!mf_eq(p+z,b-z,"charset=us-ascii"))return 0;}
  }
  i=e+2;
 }return 0;
}
static int mwp_mime(const unsigned char *p,unsigned n){return mwp_mime_type(p,n,"text/html");}
static int mwp_tag(const char *s){return md_same(s,"h1")||md_same(s,"h2")||md_same(s,"h3")||md_same(s,"p")||md_same(s,"li")||md_same(s,"a");}
static int mwp_collect(const unsigned char *p,unsigned n,md_doc *d){
 mf_zero(d,sizeof *d);if(!n||n>MD_SCAN)return 0;
 md_doc tmp;md_parse(p,n,&tmp,0);if(tmp.flags&~MD_TEXT_CLIPPED)return 0;
 d->flags=tmp.flags;
 for(unsigned i=0;i<tmp.count;i++){const md_node *x=&tmp.node[i];if(!mwp_tag(x->tag)||!x->text[0])continue;
  if(d->count==MWP_MAX){mf_zero(d,sizeof *d);return 0;}
  md_node *y=&d->node[d->count++];for(unsigned j=0;j<sizeof y->tag;j++)y->tag[j]=x->tag[j];for(unsigned j=0;j<sizeof y->text;j++)y->text[j]=x->text[j];
 }
 return d->count!=0;
}
#endif
