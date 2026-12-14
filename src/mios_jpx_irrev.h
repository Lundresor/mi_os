#ifndef MIOS_JPX_IRREV_H
#define MIOS_JPX_IRREV_H
#include <stdint.h>
/* Experimental inverse irreversible primitives, Q16.16, even origin.
 * Part 1 normalization: low * K, high / K; nominal subband gain in QCD.
 * No FPU or host runtime dependencies. Bounds checked at each lifting step. */
#define JPI_LIMIT 536870911
static int jpi_store(int64_t v,int32_t *out){if(v < -JPI_LIMIT || v > JPI_LIMIT)return 0;*out=(int32_t)v;return 1;}
static int64_t jpi_round16(int64_t x){return x<0?-(((-x)+32768)>>16):(x+32768)>>16;}
static int jpi_inverse97(const int32_t *packed,unsigned n,int32_t *dst){
 if(!packed||!dst||!n||n>256)return 0;
 int32_t a[256];unsigned nl=(n+1)/2;
 for(unsigned i=0;i<n;i++)if(packed[i]<-JPI_LIMIT||packed[i]>JPI_LIMIT)return 0;
 if(n==1){dst[0]=packed[0];return 1;}
 for(unsigned i=0;i<n;i++){int32_t x=packed[(i&1)?nl+i/2:i/2];if(!jpi_store(jpi_round16((int64_t)x*((i&1)?53274:80621)),a+i))return 0;}
 /* Undo delta, gamma, beta, alpha, symmetric whole-sample extension. */
 static const int32_t c[4]={-29066,-57862,3472,103949};
 for(unsigned pass=0;pass<4;pass++)for(unsigned i=pass&1;i<n;i+=2){unsigned l=i?i-1:1,r=i+1<n?i+1:i-1;int64_t z=(int64_t)a[i]+jpi_round16(((int64_t)a[l]+a[r])*c[pass]);if(!jpi_store(z,a+i))return 0;}
 for(unsigned i=0;i<n;i++)dst[i]=a[i];return 1;
}
static int jpi_inverse97_2d(int32_t *a,unsigned w,unsigned h,unsigned levels){
 unsigned ws[5],hs[5];int32_t p[256],q[256];if(!a||!w||!h||w>256||h>256||levels>4)return 0;
 for(unsigned i=0;i<w*h;i++)if(a[i]<-JPI_LIMIT||a[i]>JPI_LIMIT)return 0;
 ws[0]=w;hs[0]=h;for(unsigned k=1;k<=levels;k++){if(ws[k-1]==1&&hs[k-1]==1)return 0;ws[k]=(ws[k-1]+1)/2;hs[k]=(hs[k-1]+1)/2;}
 while(levels){unsigned ww=ws[levels-1],hh=hs[levels-1];
 for(unsigned y=0;y<hh;y++){for(unsigned x=0;x<ww;x++)p[x]=a[y*w+x];if(!jpi_inverse97(p,ww,q))return 0;for(unsigned x=0;x<ww;x++)a[y*w+x]=q[x];}
 for(unsigned x=0;x<ww;x++){for(unsigned y=0;y<hh;y++)p[y]=a[y*w+x];if(!jpi_inverse97(p,hh,q))return 0;for(unsigned y=0;y<hh;y++)a[y*w+x]=q[y];}levels--;}
 return 1;
}
typedef struct {unsigned guard,style,n;uint8_t exp[13];uint16_t mant[13];} jpi_quant;
/* QCD payload (Sqcd followed by SPqcd), scalar derived or expounded. */
static int jpi_quant_read(const uint8_t *p,unsigned n,unsigned levels,jpi_quant *q){
 if(!p||!q||!n||levels>4)return 0;unsigned style=p[0]&31,bands=1+3*levels;if((style!=1&&style!=2)||n!=(style==1?3:1+2*bands))return 0;
 jpi_quant z={0};z.guard=p[0]>>5;z.style=style;z.n=bands;
 for(unsigned i=0;i<bands;i++){unsigned j=style==1?0:i;unsigned v=((unsigned)p[1+2*j]<<8)|p[2+2*j],e=v>>11;unsigned dec=(style==1&&i)?(i-1)/3:0;z.exp[i]=e>dec?e-dec:0;z.mant[i]=v&2047;}*q=z;return 1;
}
static int jpi_step(unsigned precision,unsigned gain,unsigned exp,unsigned mant,int32_t *out){
 if(!out||precision!=8||gain>2||exp>31||mant>2047)return 0;
 int shift=(int)precision+(int)gain-(int)exp+5;int64_t v=2048+mant;
 if(shift>=0)v<<=shift;else{unsigned s=(unsigned)-shift;v=(v+((int64_t)1<<(s-1)))>>s;}
 return v>0&&jpi_store(v,out);
}
/* Midpoint reconstruction, r=1/2, preserves zero. */
static int jpi_dequant(int32_t index,int32_t step,int32_t *out){
 if(!out||step<=0||step>JPI_LIMIT||index<-32767||index>32767)return 0;
 int64_t a=index<0?-(int64_t)index:index;int64_t v=a?((2*a+1)*step+1)>>1:0;return jpi_store(index<0?-v:v,out);
}
static uint8_t jpi_sample(int64_t v){int64_t k=jpi_round16(v)+128;return k<0?0:k>255?255:(uint8_t)k;}
static int jpi_ict(int32_t y,int32_t cb,int32_t cr,uint8_t *out){
 if(!out||y<-JPI_LIMIT||y>JPI_LIMIT||cb<-JPI_LIMIT||cb>JPI_LIMIT||cr<-JPI_LIMIT||cr>JPI_LIMIT)return 0;
 out[0]=jpi_sample((int64_t)y+jpi_round16((int64_t)91881*cr));
 out[1]=jpi_sample((int64_t)y-jpi_round16((int64_t)22553*cb+(int64_t)46802*cr));
 out[2]=jpi_sample((int64_t)y+jpi_round16((int64_t)116130*cb));return 1;
}
#endif
