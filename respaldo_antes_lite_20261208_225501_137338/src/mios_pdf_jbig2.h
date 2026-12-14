/* JBIG2 embedded sequential bounded profile: MMR/arithmetic generic, arithmetic symbols/text.
 * Internally 1=black (T.88); output PDF DeviceGray 0=black. */
#ifndef MIOS_PDF_JBIG2_H
#define MIOS_PDF_JBIG2_H
#define JB2_SIDE 1024u
#define JB2_CAP (JB2_SIDE*JB2_SIDE/8u)
static uint8_t jb2_region[JB2_CAP];
#include "mios_jbig2_arith.h"
static unsigned jb2_u32(const uint8_t *p){return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];}
#include "mios_jbig2_symbols.h"
static int jb2_mmr(const uint8_t *p,unsigned n,unsigned w,unsigned h){
    if(!n||n>PDF_STREAM||!w||!h||w>JB2_SIDE||h>JB2_SIDE)return 0;
    fax_init();pdf_fax_bits b={p,n,0};uint8_t rows[2][JB2_SIDE];
    unsigned stride=(w+7)/8;
    for(unsigned x=0;x<w;x++)rows[0][x]=0;
    for(unsigned y=0;y<h;y++){
        uint8_t *line=rows[(y+1)%2];
        if(!fax_line(&b,line,rows[y%2],w,1))return 0;
        for(unsigned j=0;j<stride;j++)jb2_region[y*stride+j]=0;
        for(unsigned x=0;x<w;x++)if(line[x])jb2_region[y*stride+x/8]|=(uint8_t)(128u>>(x%8));
    }
    /* Known-length region: accept EOFB or zero fill up to the next byte. */
    if(b.n*8u-b.pos>7u){if(!fax_eol(&b)||!fax_eol(&b))return 0;}
    if(b.n*8u-b.pos>7u)return 0;
    while(b.pos<b.n*8u)if(fax_bit(&b)!=0)return 0;
    return 1;
}
static int jb2_decode_global(const uint8_t *p,unsigned n,const uint8_t *glob,unsigned gn,unsigned w,unsigned h,uint8_t *out,unsigned cap){
    if(!p||!out||!w||!h||w>JB2_SIDE||h>JB2_SIDE||n>PDF_STREAM||gn>PDF_STREAM||(!glob&&gn))return 0;
    unsigned stride=(w+7)/8,bytes=stride*h;if(bytes>cap)return 0;
    unsigned prev=0,segments=0,page=0,flags=0,ended=0,regions=0,work=0;
    jb2_nglyph=jb2_ndict=0;
    const uint8_t *local=p;unsigned ln=n;
    for(unsigned phase=0;phase<2;phase++){
      p=phase?local:glob;n=phase?ln:gn;unsigned pos=0;
      while(pos<n){
        if(++segments>128||n-pos<11)return 0;
        unsigned num=jb2_u32(p+pos),fl=p[pos+4],type=fl&63,ref=p[pos+5],nr=ref>>5,refs[4];
        if((segments>1&&num<=prev)||nr>4||(ref&31u&~((1u<<(nr+1))-1))||fl&128)return 0;
        prev=num;pos+=6;unsigned rsz=num<=256?1:num<=65536?2:4;
        if(n-pos<nr*rsz+5)return 0;
        for(unsigned i=0;i<nr;i++){unsigned k=0;for(unsigned j=0;j<rsz;j++)k=(k<<8)|p[pos++];if(k>=num)return 0;for(unsigned j=0;j<i;j++)if(refs[j]==k)return 0;refs[i]=k;}
        unsigned assoc;if(fl&64){if(n-pos<8)return 0;assoc=jb2_u32(p+pos);pos+=4;}else assoc=p[pos++];
        if(n-pos<4)return 0;unsigned len=jb2_u32(p+pos);pos+=4;if(len>n-pos)return 0;const uint8_t *d=p+pos;pos+=len;
        if(type==0){if(ended||(!phase&&assoc)||(assoc&&page!=assoc)||!jb2_dictionary(d,len,num,assoc,refs,nr))return 0;continue;}
        if(!phase)return 0;
        if(type==48){
            if(nr||page||ended||!assoc||len!=19||jb2_u32(d)!=w||jb2_u32(d+4)!=h||d[17]||d[18]||(d[16]&128))return 0;
            page=assoc;flags=d[16];for(unsigned i=0;i<bytes;i++)out[i]=(flags&4)?255:0;
        }else if(type==38||type==39||type==6||type==7){
            if(!page||ended||assoc!=page||len<19||d[16]>4)return 0;
            unsigned rw=jb2_u32(d),rh=jb2_u32(d+4),x=jb2_u32(d+8),y=jb2_u32(d+12);
            if(!rw||!rh||x>=w||y>=h||rw>w-x||rh>h-y||rw*rh>8u*JB2_SIDE*JB2_SIDE-work)return 0;
            work+=rw*rh;unsigned op=(flags&64)?d[16]:(flags>>3)&3;
            if(type==6||type==7){if(!jb2_text(d,len,rw,rh,page,refs,nr,&work))return 0;}
            else if(nr)return 0;
            else if(d[17]&1){if(d[17]!=1||!jb2_mmr(d+18,len-18,rw,rh))return 0;}
            else if(!jb2_arith(d+18,len-18,rw,rh,d[17]))return 0;
            unsigned rs=(rw+7)/8;
            for(unsigned j=0;j<rh;j++)for(unsigned i=0;i<rw;i++){
                unsigned src=(jb2_region[j*rs+i/8]>>(7-i%8))&1;
                uint8_t *dst=out+(y+j)*stride+(x+i)/8;unsigned mask=128u>>((x+i)%8),old=!!(*dst&mask);
                unsigned v=op==0?(old|src):op==1?(old&src):op==2?(old^src):op==3?!(old^src):src;
                if(v)*dst|=(uint8_t)mask;else *dst&=(uint8_t)~mask;
            }regions++;
        }else if(type==49){if(nr||!page||assoc!=page||ended||len)return 0;ended=1;}
        else if(type==51){if(nr||!page||assoc||len||pos!=n)return 0;ended=1;}
        else return 0;
      }
    }
    if(!page||!regions)return 0;
    for(unsigned i=0;i<bytes;i++)out[i]^=255;
    if(w%8)for(unsigned y=0;y<h;y++)out[y*stride+stride-1]&=(uint8_t)(255u<<(8-w%8));
    return 1;
}
static int jb2_decode(const uint8_t *p,unsigned n,unsigned w,unsigned h,uint8_t *out,unsigned cap){return jb2_decode_global(p,n,0,0,w,h,out,cap);}
#endif
