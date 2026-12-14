/* MiOS 14.1.8.3-4: estructura de codestream y primitivas reversibles.
 * No decodifica paquetes, MQ ni imagenes completas. */
#ifndef MIOS_JPX_STAGE_H
#define MIOS_JPX_STAGE_H
#include "mios_jpx_probe.h"
typedef struct { unsigned levels, layers, progression, transform, quant, mct, packet_bytes; } jpx_coding;
/* Inspeccion acotada: un tile-part, longitud explicita, sin overrides COC/QCC. */
static int jpx_coding_probe(const uint8_t *p,unsigned n,jpx_coding *out){
    mios_jpx_info info;
    if(!jpx_probe(p,n,&info))return 0;
    if(info.boxed){unsigned pos=12;int found=0;while(n-pos>=8){unsigned len=jpx_u32(p+pos),h=8,type=jpx_u32(p+pos+4);if(len==1){if(n-pos<16||jpx_u32(p+pos+8))return 0;len=jpx_u32(p+pos+12);h=16;}else if(!len)len=n-pos;if(len<h||len>n-pos)return 0;if(type==0x6a703263u){p+=pos+h;n=len-h;found=1;break;}pos+=len;}if(!found)return 0;}
    unsigned pos=4+jpx_u16(p+4),cod=0,qcd=0; jpx_coding a={0};
    while(n-pos>=4){unsigned m=jpx_u16(p+pos),l=jpx_u16(p+pos+2);if(l<2||l>n-pos-2)return 0;const uint8_t *s=p+pos+4;
        if(m==0xff52){if(cod++||l<12)return 0;unsigned flags=s[0];a.progression=s[1];a.layers=jpx_u16(s+2);a.mct=s[4];a.levels=s[5];a.transform=s[9];if(flags&~7u||a.progression>4||!a.layers||a.mct>1||a.levels>32||s[6]>8||s[7]>8||s[6]+s[7]>8||a.transform>1||l!=12+((flags&1)?a.levels+1:0))return 0;}
        else if(m==0xff5c){if(qcd++||l<4)return 0;a.quant=s[0]&31u;if(a.quant>2)return 0;}
        else if(m==0xff90){if(!cod||!qcd||l!=10||jpx_u16(s)!=0||s[6]!=0||s[7]>1)return 0;unsigned tile=jpx_u32(s+2);if(tile<14||tile>n-pos||n-pos-tile!=2||jpx_u16(p+pos+tile)!=0xffd9)return 0;unsigned end=pos+tile,t=pos+12;while(end-t>=2){unsigned tm=jpx_u16(p+t);if(tm==0xff93){a.packet_bytes=end-t-2;if(!a.packet_bytes)return 0;*out=a;return 1;}if(tm!=0xff64||end-t<4)return 0;unsigned tl=jpx_u16(p+t+2);if(tl<2||tl>end-t-2)return 0;t+=tl+2;}return 0;}
        else if(m!=0xff64)return 0;
        pos+=l+2;
    }return 0;
}
static int jpx_floor2(int x){return x/2-((x<0)&&(x%2!=0));}
static int jpx_floor4(int x){return x/4-((x<0)&&(x%4!=0));}
/* Inversa 5/3 de una linea de origen par, extension simetrica.
 * Entrada: coeficientes low y high separados. Salida: muestras intercaladas.
 * Limites conservadores para las pruebas de 8 bits, sin overflow. */
static int jpx_inverse53(const int *low,const int *high,unsigned n,int *dst){
    if(!n||n>4096)return 0;unsigned nl=(n+1)/2,nh=n/2;
    for(unsigned i=0;i<nl;i++)if(low[i]<-1000000||low[i]>1000000)return 0;
    for(unsigned i=0;i<nh;i++)if(high[i]<-1000000||high[i]>1000000)return 0;
    if(n==1){dst[0]=low[0];return 1;}
    for(unsigned i=0;i<nl;i++){int l=high[i?i-1:0],r=high[i<nh?i:nh-1];dst[2*i]=low[i]-jpx_floor4(l+r+2);}
    for(unsigned i=0;i<nh;i++)dst[2*i+1]=high[i]+jpx_floor2(dst[2*i]+dst[2*(i+1<nl?i+1:i)]);
    return 1;
}
/* RCT inversa, sobre componentes centrados; no aplica nivel DC ni clipping. */
static int jpx_inverse_rct(int y,int cb,int cr,int *r,int *g,int *b){
    if(y<-1000000||y>1000000||cb<-1000000||cb>1000000||cr<-1000000||cr>1000000)return 0;
    *g=y-jpx_floor4(cb+cr);*r=cr+*g;*b=cb+*g;return 1;
}
#endif
