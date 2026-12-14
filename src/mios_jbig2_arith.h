/* Generic JBIG2 arithmetic regions, T.88 6.2 and Annex E.
 * Reuses MiOS MQ probability state machine; no dynamic allocation. */
#include "mios_jpx_packets.h"
static jpx_mq_ctx jb2_stats[65536];
static unsigned jb2_at(const uint8_t *buf,unsigned w,unsigned h,int x,int y){
    if(x<0||y<0||(unsigned)x>=w||(unsigned)y>=h)return 0;
    return (buf[(unsigned)y*((w+7)/8)+(unsigned)x/8]>>(7-((unsigned)x%8)))&1u;
}
static unsigned jb2_nc(unsigned t){return t==0?65536:t==1?8192:1024;}
static void jb2_clear(jpx_mq_ctx *c,unsigned n){for(unsigned i=0;i<n;i++)c[i]=(jpx_mq_ctx){0,0};}
static int jb2_start(jpx_mq *mq,const uint8_t *p,unsigned n){
    if(n<3||p[n-2]!=255||p[n-1]!=0xac)return 0;
    for(unsigned i=0;i+2<n;i++)if(p[i]==255&&p[i+1]>0x8f)return 0;
    return jpx_mq_init(mq,p,n);
}
static int jb2_bitmap(jpx_mq *mq,const uint8_t *p,unsigned w,unsigned h,unsigned flags){
    unsigned t=(flags>>1)&3,atn=t?1:4,sz=(w+7)/8,ltp=0,nc=jb2_nc(t);
    int dx[4],dy[4];
    if(flags&0xf1||!w||!h||w>JB2_SIDE||h>JB2_SIDE)return 0;
    for(unsigned i=0;i<atn;i++){
        dx[i]=(int)(int8_t)p[2*i];dy[i]=(int)(int8_t)p[2*i+1];
        if(dy[i]>0||(dy[i]==0&&dx[i]>=0))return 0;
    }
    for(unsigned i=0;i<sz*h;i++)jb2_region[i]=0;
    const unsigned ltpctx[]={0x9b25,0x795,0xe5,0x195};
    for(unsigned y=0;y<h;y++){
        unsigned bit;
        if(flags&8){if(!jpx_mq_decide(mq,&jb2_stats[ltpctx[t]],&bit))return 0;ltp^=bit;}
        if(ltp){if(y)for(unsigned j=0;j<sz;j++)jb2_region[y*sz+j]=jb2_region[(y-1)*sz+j];continue;}
        for(unsigned x=0;x<w;x++){
            unsigned c=0;int xx=(int)x,yy=(int)y;
            unsigned left=t==0||t==3?4:t==1?3:2;
            for(unsigned k=0;k<left;k++)c|=jb2_at(jb2_region,w,h,xx-1-(int)k,yy)<<k;
            c|=jb2_at(jb2_region,w,h,xx+dx[0],yy+dy[0])<<left;
            unsigned n1=t==2?4:5;int start=t==0||t==1?2:1;
            for(unsigned k=0;k<n1;k++)c|=jb2_at(jb2_region,w,h,xx+start-(int)k,yy-1)<<(left+1+k);
            if(t==0){
                c|=jb2_at(jb2_region,w,h,xx+dx[1],yy+dy[1])<<10;
                c|=jb2_at(jb2_region,w,h,xx+dx[2],yy+dy[2])<<11;
                for(unsigned k=0;k<3;k++)c|=jb2_at(jb2_region,w,h,xx+1-(int)k,yy-2)<<(12+k);
                c|=jb2_at(jb2_region,w,h,xx+dx[3],yy+dy[3])<<15;
            }else if(t==1||t==2){
                unsigned n2=t==1?4:3,base=t==1?9:7;int start2=t==1?2:1;
                for(unsigned k=0;k<n2;k++)c|=jb2_at(jb2_region,w,h,xx+start2-(int)k,yy-2)<<(base+k);
            }
            if(c>=nc||!jpx_mq_decide(mq,&jb2_stats[c],&bit))return 0;
            if(bit)jb2_region[y*sz+x/8]|=(uint8_t)(128u>>(x%8));
        }
    }
    return 1;
}
static int jb2_arith(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned flags){
    unsigned t=(flags>>1)&3,atn=t?2:8;jpx_mq mq;
    if(n<atn+3||!jb2_start(&mq,p+atn,n-atn))return 0;
    jb2_clear(jb2_stats,jb2_nc(t));return jb2_bitmap(&mq,p,w,h,flags);
}
