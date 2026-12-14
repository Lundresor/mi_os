#ifndef MIOS_JPX_BANDS_H
#define MIOS_JPX_BANDS_H
/* First layer, one precinct, one block per nonempty subband. No SOP/EPH. */
static int jpx_packet_bands(const uint8_t *p,unsigned n,unsigned count,jpx_packet *q,unsigned *header,unsigned *used){
 if(!p||!q||!header||!used||!count||count>3)return 0;
 jpx_bits b={p,n,0,0,0};unsigned present,v;
 if(!jpx_bits_get(&b,1,&present))return 0;
 for(unsigned i=0;i<count;i++){
  q[i]=(jpx_packet){0};q[i].present=present;
  if(!present)continue;
  if(!jpx_bits_get(&b,1,&q[i].included))return 0;
  if(!q[i].included)continue;
  do{if(!jpx_bits_get(&b,1,&v))return 0;if(!v&&++q[i].zero_planes>38)return 0;}while(!v);
  if(!jpx_pass_count(&b,&q[i].passes))return 0;
  unsigned lb=3;
  do{if(!jpx_bits_get(&b,1,&v))return 0;if(v&&++lb>24)return 0;}while(v);
  for(unsigned k=q[i].passes;k>1;k>>=1)lb++;
  if(!jpx_bits_get(&b,lb,&q[i].length)||!q[i].length)return 0;
 }
 if(!jpx_bits_align(&b))return 0;
 unsigned pos=b.pos;*header=pos;
 for(unsigned i=0;i<count;i++){if(q[i].length>n-pos)return 0;q[i].header=pos;pos+=q[i].length;}
 *used=pos;return 1;
}
/* One resolution decomposition, origin zero, one block per band, unsigned
 * 8-bit reversible with 2 guard bits and standard no-quantization exponents.
 * Input is the validated tile payload (LL packet followed by detail packet). */
static int jpx_gray_onelevel(const uint8_t *p,unsigned n,unsigned w,unsigned h,uint8_t *out){
 if(!p||!out||w<2||h<2||w>32||h>32)return 0;
 unsigned lw=(w+1)/2,lh=(h+1)/2,hw=w/2,hh=h/2,head,used,offset=0;
 int a[1024];int16_t c[256];jpx_packet q[3];
 if(!jpx_packet_bands(p,n,1,q,&head,&used))return 0;
 if(q[0].zero_planes>9||!jpx_t1_band(p+q[0].header,q[0].length,lw,lh,q[0].included?9-q[0].zero_planes:0,q[0].passes,0,c))return 0;
 for(unsigned y=0;y<lh;y++)for(unsigned x=0;x<lw;x++)a[y*w+x]=c[y*lw+x];
 offset=used;
 if(offset>=n||!jpx_packet_bands(p+offset,n-offset,3,q,&head,&used)||used!=n-offset)return 0;
 for(unsigned k=0;k<3;k++){
  unsigned bw=k==1?lw:hw,bh=k==0?lh:hh,ox=k==1?0:lw,oy=k==0?0:lh,mp=k==2?11:10;
  if(q[k].zero_planes>mp||!jpx_t1_band(p+offset+q[k].header,q[k].length,bw,bh,q[k].included?mp-q[k].zero_planes:0,q[k].passes,k+1,c))return 0;
  for(unsigned y=0;y<bh;y++)for(unsigned x=0;x<bw;x++)a[(oy+y)*w+ox+x]=c[y*bw+x];
 }
 if(!jpx_inverse53_2d(a,w,h,1))return 0;
 for(unsigned i=0;i<w*h;i++)out[i]=jpx_sample8(a[i]);return 1;
}
#endif
