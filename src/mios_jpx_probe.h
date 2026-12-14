/* MiOS 14.1.8.1: JPEG 2000 header inspection only; no pixel decoder. */
#ifndef MIOS_JPX_PROBE_H
#define MIOS_JPX_PROBE_H
#include <stdint.h>
typedef struct {unsigned w,h,components,bits,boxed;} mios_jpx_info;
static unsigned jpx_u16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static unsigned jpx_u32(const uint8_t *p){return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];}
static int jpx_probe(const uint8_t *p,unsigned n,mios_jpx_info *out){
    unsigned boxed=0;
    if(n>=12&&jpx_u32(p)==12&&jpx_u32(p+4)==0x6a502020u&&jpx_u32(p+8)==0x0d0a870au){
        unsigned pos=12,found=0;boxed=1;
        while(n-pos>=8){unsigned len=jpx_u32(p+pos),type=jpx_u32(p+pos+4),head=8;
            if(len==1){if(n-pos<16||jpx_u32(p+pos+8))return 0;len=jpx_u32(p+pos+12);head=16;}
            else if(!len)len=n-pos;
            if(len<head||len>n-pos)return 0;
            if(type==0x6a703263u){p+=pos+head;n=len-head;found=1;break;}pos+=len;
        }if(!found)return 0;
    }
    /* SOC followed by SIZ: validate segment boundaries and component records. */
    if(n<42||jpx_u16(p)!=0xff4f||jpx_u16(p+2)!=0xff51)return 0;
    unsigned len=jpx_u16(p+4),c=jpx_u16(p+40);
    if(!c||c>16384||len!=38+3*c||len>n-4)return 0;
    unsigned xs=jpx_u32(p+8),ys=jpx_u32(p+12),xo=jpx_u32(p+16),yo=jpx_u32(p+20);
    unsigned tw=jpx_u32(p+24),th=jpx_u32(p+28),tx=jpx_u32(p+32),ty=jpx_u32(p+36);
    if(xs<=xo||ys<=yo||!tw||!th||tx>xo||ty>yo||xo-tx>=tw||yo-ty>=th)return 0;
    unsigned bits=(p[42]&127)+1;
    for(unsigned i=0;i<c;i++){const uint8_t *r=p+42+3*i;if((r[0]&127)>=38||!r[1]||!r[2])return 0;if((r[0]&127)+1!=bits)bits=0;}
    *out=(mios_jpx_info){xs-xo,ys-yo,c,bits,boxed};return 1;
}
#endif
