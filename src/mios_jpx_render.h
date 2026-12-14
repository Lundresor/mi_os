#ifndef MIOS_JPX_RENDER_H
#define MIOS_JPX_RENDER_H
#include "mios_jpx_stage.h"
#include "mios_jpx_packets.h"
#include "mios_jpx_tier1.h"
#include "mios_jpx_recon.h"
#include "mios_jpx_bands.h"
#include "mios_jpx_irrev.h"
/* First layer tag tree, up to 32x32 codeblocks per subband. */
typedef struct {unsigned w[6],h[6],off[6],depth;uint8_t low[1365],val[1365];} jpx_tree;
static int jpx_tree_init(jpx_tree *t,unsigned w,unsigned h){
 if(!w||!h||w>32||h>32)return 0;*t=(jpx_tree){0};t->w[0]=w;t->h[0]=h;
 unsigned k=0;while(w>1||h>1){t->off[k+1]=t->off[k]+w*h;k++;w=(w+1)/2;h=(h+1)/2;t->w[k]=w;t->h[k]=h;}t->depth=k;for(k=0;k<1365;k++)t->val[k]=255;return 1;
}
static int jpx_tree_get(jpx_tree *t,jpx_bits *b,unsigned x,unsigned y,unsigned threshold,unsigned *included){
 unsigned low=0,v;for(int k=(int)t->depth;k>=0;k--){unsigned i=t->off[k]+(y>>k)*t->w[k]+(x>>k);if(low<t->low[i])low=t->low[i];while(low<threshold&&low<t->val[i]){if(!jpx_bits_get(b,1,&v))return 0;if(v)t->val[i]=low;else low++;}t->low[i]=low;}
 *included=t->val[y*t->w[0]+x]<threshold;return 1;
}
typedef struct {unsigned w,h,x,y,orient,planes;} jpx_band_desc;
typedef struct {unsigned w,h,x,y,orient,planes,passes,len;} jpx_block_desc;
static int jpx_decode_packet_grid(const uint8_t *p,unsigned n,unsigned cw,unsigned ch,const jpx_band_desc *bands,unsigned nb,int *a,unsigned stride,unsigned *used){
 jpx_bits bits={p,n,0,0,0};unsigned present,v,count=0;static jpx_block_desc blocks[3072];int16_t out[1024];
 if(!p||!n||!jpx_bits_get(&bits,1,&present))return 0;
 for(unsigned b=0;b<nb;b++){const jpx_band_desc *d=&bands[b];unsigned nx=(d->w+cw-1)/cw,ny=(d->h+ch-1)/ch;jpx_tree inc,zp;if(!jpx_tree_init(&inc,nx,ny)||!jpx_tree_init(&zp,nx,ny))return 0;
  for(unsigned y=0;y<ny;y++)for(unsigned x=0;x<nx;x++){
   if(count>=3072)return 0;jpx_block_desc *q=&blocks[count++];unsigned bw=d->w-x*cw,bh=d->h-y*ch;*q=(jpx_block_desc){bw<cw?bw:cw,bh<ch?bh:ch,d->x+x*cw,d->y+y*ch,d->orient,0,0,0};
   if(!present)continue;if(!jpx_tree_get(&inc,&bits,x,y,1,&v))return 0;if(!v)continue;
   unsigned z=0;do{if(z>d->planes||!jpx_tree_get(&zp,&bits,x,y,z+1,&v))return 0;if(!v)z++;}while(!v);
   q->planes=d->planes-z;if(!q->planes||!jpx_pass_count(&bits,&q->passes))return 0;unsigned lb=3;do{if(!jpx_bits_get(&bits,1,&v))return 0;if(v&&++lb>24)return 0;}while(v);for(unsigned k=q->passes;k>1;k>>=1)lb++;
   if(!jpx_bits_get(&bits,lb,&q->len)||!q->len)return 0;
  }
 }
 if(!jpx_bits_align(&bits))return 0;unsigned pos=bits.pos;
 for(unsigned k=0;k<count;k++){jpx_block_desc *q=&blocks[k];if(q->len>n-pos||!jpx_t1_band(p+pos,q->len,q->w,q->h,q->planes,q->passes,q->orient,out))return 0;pos+=q->len;
  for(unsigned y=0;y<q->h;y++)for(unsigned x=0;x<q->w;x++)a[(q->y+y)*stride+q->x+x]=out[y*q->w+x];}
 *used=pos;return 1;
}
#include "mios_jpx_layers.h"
/* Experimental Part 1 subset: raw J2K, zero origin, one tile, one layer,
 * LRCP/RLCP, zero to four decompositions, multiple codeblocks per subband, reversible 8-bit gray/RGB. */
static int jpx_render_single(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned nc,uint8_t *out,unsigned cap){
 /* Simple JP2 with enumerated color, no palette/channel remapping or alpha. */
 if(p&&n>=12&&jpx_u32(p)==12&&jpx_u32(p+4)==0x6a502020u&&jpx_u32(p+8)==0x0d0a870au){
  unsigned pos=12,ft=0,hd=0;int found=0;
  while(n-pos>=8){unsigned l=jpx_u32(p+pos),typ=jpx_u32(p+pos+4);if(l<8||l>n-pos)return 0;const uint8_t *d=p+pos+8;
   if(typ==0x66747970u){if(ft++||l<16||jpx_u32(d)!=0x6a703220u)return 0;}
   else if(typ==0x6a703268u){if(hd++||l!=45||jpx_u32(d)!=22||jpx_u32(d+4)!=0x69686472u||jpx_u32(d+8)!=h||jpx_u32(d+12)!=w||jpx_u16(d+16)!=nc||d[18]!=7||d[19]!=7||d[20]||d[21]||jpx_u32(d+22)!=15||jpx_u32(d+26)!=0x636f6c72u||d[30]!=1||d[31]||d[32]||jpx_u32(d+33)!=(nc==1?17u:16u))return 0;}
   else if(typ==0x6a703263u){if(ft!=1||hd!=1||l!=n-pos)return 0;p=d;n=l-8;found=1;break;}
   else return 0;pos+=l;
  }if(!found)return 0;
 }
 mios_jpx_info i; jpx_coding c;
 if(!p||!out||!w||!h||w>256||h>256||(nc!=1&&nc!=3)||cap<w*h*nc)return 0;
 if(!jpx_probe(p,n,&i)||i.boxed||i.w!=w||i.h!=h||i.components!=nc||i.bits!=8||!jpx_coding_probe(p,n,&c)||c.levels>4||c.layers>JPL_LAYERS||c.progression>4||(c.transform?c.quant!=0:(c.quant!=1&&c.quant!=2))||(nc==1&&c.mct))return 0;
 if(jpx_u16(p+6)!=0||jpx_u32(p+16)||jpx_u32(p+20)||jpx_u32(p+32)||jpx_u32(p+36)||jpx_u32(p+24)<w||jpx_u32(p+28)<h)return 0;
 for(unsigned k=0;k<nc;k++)if(p[42+3*k]!=7||p[43+3*k]!=1||p[44+3*k]!=1)return 0;
 unsigned ws[5],hs[5],levels=c.levels;ws[0]=w;hs[0]=h;
 for(unsigned r=1;r<=levels;r++){if(ws[r-1]<2||hs[r-1]<2)return 0;ws[r]=(ws[r-1]+1)/2;hs[r]=(hs[r-1]+1)/2;}
 unsigned flags=0,cw=0,ch=0,px[5]={15,15,15,15,15},py[5]={15,15,15,15,15}; jpi_quant quant={0}; int32_t steps[13]={0};
 unsigned pos=4+jpx_u16(p+4);
 while(pos+4<=n){unsigned m=jpx_u16(p+pos),l=jpx_u16(p+pos+2);const uint8_t *s=p+pos+4;
  if(m==0xff90)break;
  if(m==0xff52){if((s[0]&~7u)||l!=12+((s[0]&1)?levels+1:0)||s[8]||s[6]>3||s[7]>3||s[6]<1||s[7]<1)return 0;flags=s[0];cw=1u<<(s[6]+2);ch=1u<<(s[7]+2);if(s[0]&1)for(unsigned j=0;j<=levels;j++){px[j]=s[10+j]&15;py[j]=s[10+j]>>4;if(px[j]<3||py[j]<3)return 0;}}
  if(m==0xff5c){if(!c.transform){if(!jpi_quant_read(s,l-2,levels,&quant))return 0; for(unsigned j=0;j<quant.n;j++){unsigned gain=j?((j-1)%3==2?2:1):0; if(quant.exp[j]+quant.guard<1||quant.exp[j]+quant.guard>16||!jpi_step(8,gain,quant.exp[j],quant.mant[j],&steps[j]))return 0;}}else{if(l!=4+3*levels||s[0]!=0x40||s[1]!=0x40)return 0;for(unsigned r=0;r<levels;r++)if(s[2+3*r]!=0x48||s[3+3*r]!=0x48||s[4+3*r]!=0x50)return 0;}}
  pos+=l+2;
 }
 unsigned len=c.packet_bytes;if(len>n-2)return 0;p+=n-2-len;
 /* LRCP/RLCP (one layer): LL for every component, then detail packets from coarse to fine. */
 if(!cw||!ch)return 0;
 static int a[3][65536];unsigned used,offset=0;
 if(1){if(!jpx_layer_decode(p,len,cw,ch,nc,&c,ws,hs,&quant,steps,a,w,px,py,flags))return 0;offset=len;}else{
 unsigned lw=ws[levels],lh=hs[levels];jpx_band_desc ll={lw,lh,0,0,0,c.transform?9:quant.exp[0]+quant.guard-1};
 for(unsigned k=0;k<nc;k++){
  if(offset>=len||!jpx_decode_packet_grid(p+offset,len-offset,cw,ch,&ll,1,a[k],w,&used))return 0;offset+=used;
  if(!c.transform)for(unsigned y=0;y<lh;y++)for(unsigned x=0;x<lw;x++)if(!jpi_dequant(a[k][y*w+x],steps[0],&a[k][y*w+x]))return 0;
 }
 for(unsigned r=levels;r>0;r--){
  lw=ws[r];lh=hs[r];unsigned hw=ws[r-1]-lw,hh=hs[r-1]-lh;
  jpx_band_desc bands[3]={{hw,lh,lw,0,1,10},{lw,hh,0,lh,2,10},{hw,hh,lw,lh,3,11}};
  unsigned qi=1+3*(levels-r);if(!c.transform)for(unsigned j=0;j<3;j++)bands[j].planes=quant.exp[qi+j]+quant.guard-1;
  for(unsigned k=0;k<nc;k++){if(offset>=len||!jpx_decode_packet_grid(p+offset,len-offset,cw,ch,bands,3,a[k],w,&used))return 0;offset+=used;
  if(!c.transform)for(unsigned j=0;j<3;j++){jpx_band_desc *d=&bands[j];for(unsigned y=0;y<d->h;y++)for(unsigned x=0;x<d->w;x++){int *v=&a[k][(d->y+y)*w+d->x+x];if(!jpi_dequant(*v,steps[qi+j],v))return 0;}}}
 }
 }
 for(unsigned k=0;k<nc;k++)if(c.transform?!jpx_inverse53_2d_extended(a[k],w,h,levels):!jpi_inverse97_2d(a[k],w,h,levels))return 0;
 if(offset!=len)return 0;
 for(unsigned k=0;k<w*h;k++){int r=a[0][k];if(!c.transform){if(nc==1)out[k]=jpi_sample(r);else if(c.mct){if(!jpi_ict(r,a[1][k],a[2][k],out+3*k))return 0;}else for(unsigned j=0;j<3;j++)out[3*k+j]=jpi_sample(a[j][k]);continue;}if(nc==1)out[k]=jpx_sample8(r);else{int g=a[1][k],b=a[2][k];if(c.mct&&!jpx_inverse_rct(r,g,b,&r,&g,&b))return 0;out[3*k]=jpx_sample8(r);out[3*k+1]=jpx_sample8(g);out[3*k+2]=jpx_sample8(b);}}
 return 1;
}
/* Aligned tiles, explicit lengths, up to 64 parts per tile. Normalize
 * packet data for the existing bounded 256x256 tile decoder. */
static void jpx_put16(uint8_t *p,unsigned v){p[0]=v>>8;p[1]=v;}
static void jpx_put32(uint8_t *p,unsigned v){p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static int jpx_render_payload(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned nc,uint8_t *out,unsigned cap){
 if(!p||!out||!w||!h||w>1024||h>1024||(nc!=1&&nc!=3)||cap<w*h*nc)return 0;
 if(p&&n>=12&&jpx_u32(p)==12&&jpx_u32(p+4)==0x6a502020u&&jpx_u32(p+8)==0x0d0a870au){
  unsigned pos=12,ft=0,hd=0;int found=0;
  while(n-pos>=8){unsigned l=jpx_u32(p+pos),typ=jpx_u32(p+pos+4);if(l<8||l>n-pos)return 0;const uint8_t *d=p+pos+8;
   if(typ==0x66747970u){if(ft++||l<16||jpx_u32(d)!=0x6a703220u)return 0;}
   else if(typ==0x6a703268u){if(hd++||l!=45||jpx_u32(d)!=22||jpx_u32(d+4)!=0x69686472u||jpx_u32(d+8)!=h||jpx_u32(d+12)!=w||jpx_u16(d+16)!=nc||d[18]!=7||d[19]!=7||d[20]||d[21]||jpx_u32(d+22)!=15||jpx_u32(d+26)!=0x636f6c72u||d[30]!=1||d[31]||d[32]||jpx_u32(d+33)!=(nc==1?17u:16u))return 0;}
   else if(typ==0x6a703263u){if(ft!=1||hd!=1||l!=n-pos)return 0;p=d;n=l-8;found=1;break;}
   else return 0;pos+=l;
  }if(!found)return 0;
 }
 mios_jpx_info info;
 if(!jpx_probe(p,n,&info)||info.boxed||info.w!=w||info.h!=h||info.components!=nc||info.bits!=8)return 0;
 unsigned tw=jpx_u32(p+24),th=jpx_u32(p+28);
 if(tw>=w&&th>=h){if(w>256||h>256)return 0;tw=w;th=h;}
 if(jpx_u16(p+6)||jpx_u32(p+16)||jpx_u32(p+20)||jpx_u32(p+32)||jpx_u32(p+36)||tw>256||th>256)return 0;
 for(unsigned k=0;k<nc;k++)if(p[42+3*k]!=7||p[43+3*k]!=1||p[44+3*k]!=1)return 0;
 unsigned nx=(w+tw-1)/tw,ny=(h+th-1)/th,nt=nx*ny;
 if(nt>64)return 0;
 unsigned pos=4+jpx_u16(p+4),cod=0,qcd=0,ax=0,ay=0;
 while(n-pos>=4){unsigned m=jpx_u16(p+pos),l=jpx_u16(p+pos+2);const uint8_t *d=p+pos+4;
  if(m==0xff90)break;
  if(l<2||l>n-pos-2)return 0;
  if(m==0xff52){if(cod++||l<12||(d[0]&~7u)||d[5]>4||l!=12+((d[0]&1)?d[5]+1:0)||d[6]<1||d[6]>3||d[7]<1||d[7]>3||d[8])return 0;ax=1u<<(d[6]+2+d[5]);ay=1u<<(d[7]+2+d[5]);if(d[0]&1)for(unsigned j=0;j<=d[5];j++){unsigned x=d[10+j]&15,y=d[10+j]>>4;if(x<3||y<3)return 0;x=1u<<(x+d[5]-j);y=1u<<(y+d[5]-j);if(x>ax)ax=x;if(y>ay)ay=y;}}
  else if(m==0xff5c){if(qcd++)return 0;}
  else if(m!=0xff64)return 0;
  pos+=l+2;
 }
 if(!cod||!qcd||!ax||!ay||(nx>1&&tw%ax)||(ny>1&&th%ay))return 0;
 unsigned head=pos;
 /* Each part must be encountered in increasing order for its tile; tiles may interleave.
  * TNsot=0 is permitted (unspecified), otherwise the final count must match. */
 static struct {unsigned data,len;} part[64][JPX_PARTS_PER_TILE];
 unsigned counts[64]={0},expected[64]={0};
 static uint8_t stream[524288],tile[256*256*3],image[1024*1024*3];
 if(head>sizeof stream-16)return 0;
 while(n-pos>2){
  if(n-pos<14||jpx_u16(p+pos)!=0xff90||jpx_u16(p+pos+2)!=10)return 0;
  unsigned idx=jpx_u16(p+pos+4),len=jpx_u32(p+pos+6),seq=p[pos+10],num=p[pos+11];
  if(idx>=nt||seq!=counts[idx]||seq>=JPX_PARTS_PER_TILE||num>JPX_PARTS_PER_TILE||len<14||len>n-pos||(num&&seq>=num))return 0;
  if(num){if(expected[idx]&&expected[idx]!=num)return 0;expected[idx]=num;}if(expected[idx]&&seq>=expected[idx])return 0;
  unsigned end=pos+len,t=pos+12;
  while(end-t>=2&&jpx_u16(p+t)!=0xff93){if(end-t<4||jpx_u16(p+t)!=0xff64)return 0;unsigned l=jpx_u16(p+t+2);if(l<2||l>end-t-2)return 0;t+=2+l;}
  if(end-t<2||jpx_u16(p+t)!=0xff93)return 0;t+=2;
  part[idx][seq].data=t;part[idx][seq].len=end-t;counts[idx]++;pos=end;
 }
 if(n-pos!=2||jpx_u16(p+pos)!=0xffd9)return 0;
 for(unsigned i=0;i<head;i++)stream[i]=p[i];
 for(unsigned idx=0;idx<nt;idx++){
  if(!counts[idx]||(expected[idx]&&counts[idx]!=expected[idx]))return 0;
  unsigned x=(idx%nx)*tw,y=(idx/nx)*th,ww=w-x,hh=h-y;if(ww>tw)ww=tw;if(hh>th)hh=th;
  jpx_put32(stream+8,ww);jpx_put32(stream+12,hh);jpx_put32(stream+24,ww);jpx_put32(stream+28,hh);
  jpx_put16(stream+head,0xff90);jpx_put16(stream+head+2,10);jpx_put16(stream+head+4,0);stream[head+10]=0;stream[head+11]=1;jpx_put16(stream+head+12,0xff93);
  unsigned total=0;for(unsigned k=0;k<counts[idx];k++){unsigned z=part[idx][k].len;if(z>sizeof stream-head-16-total)return 0;for(unsigned j=0;j<z;j++)stream[head+14+total+j]=p[part[idx][k].data+j];total+=z;jpx_part_ends[k]=total;}
  jpx_put32(stream+head+6,14+total);jpx_put16(stream+head+14+total,0xffd9);
  jpx_part_count=counts[idx];int ok=jpx_render_single(stream,head+16+total,ww,hh,nc,tile,sizeof tile);jpx_part_count=0;if(!ok)return 0;
  for(unsigned yy=0;yy<hh;yy++)for(unsigned xx=0;xx<ww*nc;xx++)image[((y+yy)*w+x)*nc+xx]=tile[yy*ww*nc+xx];
 }
 for(unsigned i=0;i<w*h*nc;i++)out[i]=image[i];return 1;
}
#endif
