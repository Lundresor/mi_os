#ifndef MIOS_JPX_TIER1_H
#define MIOS_JPX_TIER1_H
/* Restricted Part 1 LL codeblock decoder: one ordinary MQ segment, no style flags.
 * Context selection and three passes follow ITU-T T.800 Annex D.
 * Magnitudes reconstructed as integer coefficients for reversible coding. */
typedef struct {unsigned w,h,orient; uint16_t mag[1024]; uint8_t neg[1024],seen[1024],ref[1024],precision[1024]; jpx_mq mq; jpx_mq_ctx cx[19];} jpx_t1;
static int jpx_t1_neighbor(jpx_t1 *t,int x,int y){if(x<0||y<0||x>=(int)t->w||y>=(int)t->h)return 0;unsigned i=y*t->w+x;return t->mag[i]?(t->neg[i]?-1:1):0;}
static unsigned jpx_t1_zc(jpx_t1 *t,int x,int y){unsigned h=(jpx_t1_neighbor(t,x-1,y)!=0)+(jpx_t1_neighbor(t,x+1,y)!=0),v=(jpx_t1_neighbor(t,x,y-1)!=0)+(jpx_t1_neighbor(t,x,y+1)!=0),d=(jpx_t1_neighbor(t,x-1,y-1)!=0)+(jpx_t1_neighbor(t,x+1,y-1)!=0)+(jpx_t1_neighbor(t,x-1,y+1)!=0)+(jpx_t1_neighbor(t,x+1,y+1)!=0);if(t->orient==1){unsigned tmp=h;h=v;v=tmp;} if(t->orient==3){unsigned hv=h+v;if(d>=3)return 8;if(d==2)return hv?7:6;if(d==1)return hv>=2?5:3+hv;return hv>=2?2:hv;} if(h==2)return 8;if(h==1)return v?7:(d?6:5);if(v)return v==2?4:3;return d>1?2:d;}
static unsigned jpx_t1_bit(jpx_t1 *t,unsigned c){unsigned v=0;jpx_mq_decide(&t->mq,&t->cx[c],&v);return v;}
static int jpx_t1_sgn(int v){return (v>0)-(v<0);}
static void jpx_t1_new(jpx_t1 *t,unsigned x,unsigned y,unsigned bp){int h=jpx_t1_sgn(jpx_t1_neighbor(t,x-1,y)+jpx_t1_neighbor(t,x+1,y)),v=jpx_t1_sgn(jpx_t1_neighbor(t,x,y-1)+jpx_t1_neighbor(t,x,y+1));unsigned flip=h<0||(h==0&&v<0);if(h<0){h=-h;v=-v;}unsigned ctx=h?(v<0?11:v==0?12:13):(v?10:9);unsigned i=y*t->w+x;t->neg[i]=jpx_t1_bit(t,ctx)^flip;t->mag[i]=1u<<bp;t->precision[i]=bp;}
static int jpx_t1_partial(const uint8_t *data,unsigned len,unsigned w,unsigned h,unsigned planes,unsigned passes,unsigned orient,int16_t *out,uint8_t *precision){
 if(orient>3||!out||!w||!h||w>32||h>32||planes>15||(!planes&&passes)|| (planes&&(!passes||passes>3*planes-2)))return 0;
 jpx_t1 t={0};t.w=w;t.h=h;t.orient=orient;if(!planes){if(len)return 0;for(unsigned i=0;i<w*h;i++){out[i]=0;if(precision)precision[i]=0;}return 1;}
 if(!jpx_mq_init(&t.mq,data,len))return 0;t.cx[0].idx=4;t.cx[17].idx=3;t.cx[18].idx=46;
 unsigned left=passes;for(int bp=(int)planes-1;bp>=0;bp--){
  if(bp!=(int)planes-1){
   for(unsigned s=0;s<h;s+=4)for(unsigned x=0;x<w;x++)for(unsigned y=s;y<h&&y<s+4;y++){unsigned i=y*w+x,c=jpx_t1_zc(&t,x,y);if(!t.mag[i]&&c){t.seen[i]=1;if(jpx_t1_bit(&t,c))jpx_t1_new(&t,x,y,bp);}}
   if(!--left)break;
   for(unsigned s=0;s<h;s+=4)for(unsigned x=0;x<w;x++)for(unsigned y=s;y<h&&y<s+4;y++){unsigned i=y*w+x;if(t.mag[i]&&!t.seen[i]){unsigned c=t.ref[i]?16:(jpx_t1_zc(&t,x,y)?15:14);if(jpx_t1_bit(&t,c))t.mag[i]|=1u<<bp;t.ref[i]=1;t.precision[i]=bp;}}
   if(!--left)break;
  }
  for(unsigned s=0;s<h;s+=4)for(unsigned x=0;x<w;x++){
   unsigned y=s;int run=s+4<=h;for(unsigned k=s;run&&k<s+4;k++){unsigned i=k*w+x;if(t.mag[i]||t.seen[i]||jpx_t1_zc(&t,x,k))run=0;}
   if(run){if(!jpx_t1_bit(&t,17))continue;unsigned r=jpx_t1_bit(&t,18)<<1;r|=jpx_t1_bit(&t,18);y+=r;jpx_t1_new(&t,x,y,bp);y++;}
   for(;y<h&&y<s+4;y++){unsigned i=y*w+x;if(!t.mag[i]&&!t.seen[i]&&jpx_t1_bit(&t,jpx_t1_zc(&t,x,y)))jpx_t1_new(&t,x,y,bp);}
  }
  for(unsigned i=0;i<w*h;i++)t.seen[i]=0;
  if(!--left)break;
 }
 for(unsigned i=0;i<w*h;i++){out[i]=t.neg[i]?-(int)t.mag[i]:t.mag[i];if(precision)precision[i]=t.precision[i];}return 1;
}
static int jpx_t1_band(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned planes,unsigned passes,unsigned orient,int16_t *out){if(planes&&passes!=3*planes-2)return 0;return jpx_t1_partial(p,n,w,h,planes,passes,orient,out,0);}
static int jpx_t1_ll(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned planes,unsigned passes,int16_t *out){return w<=16&&h<=16&&jpx_t1_band(p,n,w,h,planes,passes,0,out);}
#endif
