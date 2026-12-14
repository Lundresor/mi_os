#ifndef MIOS_JPX_RENDER_H
#define MIOS_JPX_RENDER_H
#include "mios_jpx_stage.h"
#include "mios_jpx_packets.h"
#include "mios_jpx_tier1.h"
#include "mios_jpx_recon.h"
#include "mios_jpx_bands.h"
/* Experimental Part 1 subset: raw J2K, zero origin, one tile, one layer,
 * LRCP, zero to three decompositions, one block per subband, reversible 8-bit gray/RGB. */
static int jpx_render_payload(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned nc,uint8_t *out,unsigned cap){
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
 if(!p||!out||!w||!h||w>64||h>64||(nc!=1&&nc!=3)||cap<w*h*nc)return 0;
 if(!jpx_probe(p,n,&i)||i.boxed||i.w!=w||i.h!=h||i.components!=nc||i.bits!=8||!jpx_coding_probe(p,n,&c)||c.levels>3||c.layers!=1||c.progression!=0||c.transform!=1||c.quant!=0||(nc==1&&c.mct))return 0;
 if(jpx_u16(p+6)!=0||jpx_u32(p+16)||jpx_u32(p+20)||jpx_u32(p+32)||jpx_u32(p+36)||jpx_u32(p+24)<w||jpx_u32(p+28)<h)return 0;
 for(unsigned k=0;k<nc;k++)if(p[42+3*k]!=7||p[43+3*k]!=1||p[44+3*k]!=1)return 0;
 unsigned ws[4],hs[4],levels=c.levels;ws[0]=w;hs[0]=h;
 for(unsigned r=1;r<=levels;r++){if(ws[r-1]<2||hs[r-1]<2)return 0;ws[r]=(ws[r-1]+1)/2;hs[r]=(hs[r-1]+1)/2;}
 unsigned maxw=levels?ws[1]:w,maxh=levels?hs[1]:h;
 if(maxw>32||maxh>32)return 0;
 unsigned pos=4+jpx_u16(p+4);
 while(pos+4<=n){unsigned m=jpx_u16(p+pos),l=jpx_u16(p+pos+2);const uint8_t *s=p+pos+4;
  if(m==0xff90)break;
  if(m==0xff52){if(l!=12||s[0]||s[8]||(1u<<(s[6]+2))<maxw||(1u<<(s[7]+2))<maxh)return 0;}
  if(m==0xff5c){if(l!=4+3*levels||s[0]!=0x40||s[1]!=0x40)return 0;for(unsigned r=0;r<levels;r++)if(s[2+3*r]!=0x48||s[3+3*r]!=0x48||s[4+3*r]!=0x50)return 0;}
  pos+=l+2;
 }
 unsigned len=c.packet_bytes;if(len>n-2)return 0;p+=n-2-len;
 /* LRCP: LL for every component, then detail packets from coarse to fine. */
 static int a[3][4096];int16_t v[1024];jpx_packet q[3];unsigned head,used,offset=0;
 unsigned lw=ws[levels],lh=hs[levels];
 for(unsigned k=0;k<nc;k++){
  if(offset>=len||!jpx_packet_bands(p+offset,len-offset,1,q,&head,&used)||q[0].zero_planes>9||!jpx_t1_band(p+offset+q[0].header,q[0].length,lw,lh,q[0].included?9-q[0].zero_planes:0,q[0].passes,0,v))return 0;
  for(unsigned y=0;y<lh;y++)for(unsigned x=0;x<lw;x++)a[k][y*w+x]=v[y*lw+x];offset+=used;
 }
 for(unsigned r=levels;r>0;r--){
  lw=ws[r];lh=hs[r];unsigned hw=ws[r-1]-lw,hh=hs[r-1]-lh;
  for(unsigned k=0;k<nc;k++){
   if(offset>=len||!jpx_packet_bands(p+offset,len-offset,3,q,&head,&used))return 0;
   for(unsigned b=0;b<3;b++){
    unsigned bw=b==1?lw:hw,bh=b==0?lh:hh,ox=b==1?0:lw,oy=b==0?0:lh,mp=b==2?11:10;
    if(q[b].zero_planes>mp||!jpx_t1_band(p+offset+q[b].header,q[b].length,bw,bh,q[b].included?mp-q[b].zero_planes:0,q[b].passes,b+1,v))return 0;
    for(unsigned y=0;y<bh;y++)for(unsigned x=0;x<bw;x++)a[k][(oy+y)*w+ox+x]=v[y*bw+x];
   }offset+=used;
  }
 }
 for(unsigned k=0;k<nc;k++)if(!jpx_inverse53_2d_extended(a[k],w,h,levels))return 0;
 if(offset!=len)return 0;
 for(unsigned k=0;k<w*h;k++){int r=a[0][k];if(nc==1)out[k]=jpx_sample8(r);else{int g=a[1][k],b=a[2][k];if(c.mct&&!jpx_inverse_rct(r,g,b,&r,&g,&b))return 0;out[3*k]=jpx_sample8(r);out[3*k+1]=jpx_sample8(g);out[3*k+2]=jpx_sample8(b);}}
 return 1;
}
#endif
