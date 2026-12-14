#ifndef MIOS_JPX_RECON_H
#define MIOS_JPX_RECON_H
/* Bounded inverse reversible 5/3 in 2-D, even origin, LL in top-left.
 * Horizontal then vertical, from coarsest resolution to finest.
 * Reference for ordering: OpenJPEG dwt.c (no source copied). */
static int jpx_inverse53_2d_extended(int *a,unsigned w,unsigned h,unsigned levels){
    unsigned ws[7],hs[7];int line[256],dst[256];
    if(!a||!w||!h||w>256||h>256||levels>6)return 0;
    for(unsigned i=0;i<w*h;i++)if(a[i]<-10000||a[i]>10000)return 0;
    ws[0]=w;hs[0]=h;
    for(unsigned i=1;i<=levels;i++){
        if(ws[i-1]==1&&hs[i-1]==1)return 0;
        ws[i]=(ws[i-1]+1)/2;hs[i]=(hs[i-1]+1)/2;
    }
    while(levels){unsigned xw=ws[levels-1],yh=hs[levels-1];
        for(unsigned y=0;y<yh;y++){
            for(unsigned x=0;x<xw;x++)line[x]=a[y*w+x];
            if(!jpx_inverse53(line,line+(xw+1)/2,xw,dst))return 0;
            for(unsigned x=0;x<xw;x++)a[y*w+x]=dst[x];
        }
        for(unsigned x=0;x<xw;x++){
            for(unsigned y=0;y<yh;y++)line[y]=a[y*w+x];
            if(!jpx_inverse53(line,line+(yh+1)/2,yh,dst))return 0;
            for(unsigned y=0;y<yh;y++)a[y*w+x]=dst[y];
        }
        levels--;
    }return 1;
}
static int jpx_inverse53_2d(int *a,unsigned w,unsigned h,unsigned levels){return w<=32&&h<=32&&jpx_inverse53_2d_extended(a,w,h,levels);}
static uint8_t jpx_sample8(int x){return x< -128?0:x>127?255:(uint8_t)(x+128);}
/* Three consecutive first-layer LL packets, one block per component,
 * no DWT, unsigned 8-bit, 2 guard bits, no style flags. Caller supplies
 * validated metadata; this is not a general codestream parser. */
static int jpx_rgb_ll(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned mct,uint8_t *out){
    int16_t c[3][256];unsigned pos=0;
    if(!p||!out||!w||!h||w>16||h>16||mct>1)return 0;
    for(unsigned k=0;k<3;k++){
        jpx_packet q;
        if(pos>=n||!jpx_packet_one(p+pos,n-pos,&q)||q.zero_planes>9)return 0;
        unsigned planes=q.included?9-q.zero_planes:0;
        if(!jpx_t1_ll(p+pos+q.header,q.length,w,h,planes,q.passes,c[k]))return 0;
        pos+=q.header+q.length;
    }
    if(pos!=n)return 0;
    for(unsigned i=0;i<w*h;i++){
        int r=c[0][i],g=c[1][i],b=c[2][i];
        if(mct&&!jpx_inverse_rct(r,g,b,&r,&g,&b))return 0;
        out[3*i]=jpx_sample8(r);out[3*i+1]=jpx_sample8(g);out[3*i+2]=jpx_sample8(b);
    }
    return 1;
}
#endif
