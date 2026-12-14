/* Bounded arithmetic symbol dictionaries and text regions (T.88 6.4, 6.5, Annex A).
 * No Huffman, refinement, context retention or external allocations. */
#define JB2_SYMBOLS 256u
#define JB2_DICTS 16u
#define JB2_GLYPH_SIDE 128u
static struct {unsigned w,h;uint8_t bits[JB2_GLYPH_SIDE*JB2_GLYPH_SIDE/8];} jb2_glyph[JB2_SYMBOLS];
static struct {unsigned id,page,n;uint16_t sym[JB2_SYMBOLS];} jb2_dicts[JB2_DICTS];
static unsigned jb2_nglyph,jb2_ndict;
static jpx_mq_ctx jb2_intctx[4][512],jb2_idctx[256];
static void jb2_intreset(void){for(unsigned i=0;i<4;i++)jb2_clear(jb2_intctx[i],512);jb2_clear(jb2_idctx,256);}
static int jb2_intbit(jpx_mq *mq,unsigned k,unsigned *prev,unsigned *bit){
    if(!jpx_mq_decide(mq,&jb2_intctx[k][*prev],bit))return 0;
    *prev=*prev<256?(*prev*2+*bit):(((*prev*2+*bit)&511)|256);return 1;
}
/* 1 = integer, 2 = OOB, 0 = invalid/unsupported. */
static int jb2_int(jpx_mq *mq,unsigned k,int *value){
    unsigned prev=1,sign,b,t=0,v=0;
    static const unsigned bits[]={2,4,6,8,12,32},base[]={0,4,20,84,340,4436};
    if(!jb2_intbit(mq,k,&prev,&sign))return 0;
    while(t<5){if(!jb2_intbit(mq,k,&prev,&b))return 0;if(!b)break;t++;}
    for(unsigned i=0;i<bits[t];i++){if(!jb2_intbit(mq,k,&prev,&b)||v>32768)return 0;v=v*2+b;}
    if(v+base[t]>32768)return 0;v+=base[t];if(sign&&!v)return 2;
    *value=sign?-(int)v:(int)v;return 1;
}
static int jb2_collect(const unsigned *refs,unsigned nr,unsigned page,uint16_t *syms,unsigned *n){
    *n=0;for(unsigned i=0;i<nr;i++){
        unsigned j=0;while(j<jb2_ndict&&jb2_dicts[j].id!=refs[i])j++;
        if(j==jb2_ndict||(jb2_dicts[j].page&&jb2_dicts[j].page!=page)||jb2_dicts[j].n>JB2_SYMBOLS-*n)return 0;
        for(unsigned k=0;k<jb2_dicts[j].n;k++)syms[(*n)++]=jb2_dicts[j].sym[k];
    }return 1;
}
static int jb2_dictionary(const uint8_t *d,unsigned n,unsigned id,unsigned page,const unsigned *refs,unsigned nr){
    if(n<15||jb2_ndict==JB2_DICTS)return 0;
    unsigned flags=(d[0]<<8)|d[1],t=(flags>>10)&3,atn=t?2:8,off=2+atn;
    if(flags&~0xc00u||n<off+11)return 0;
    unsigned exported=jb2_u32(d+off),fresh=jb2_u32(d+off+4),ni=0;
    uint16_t syms[JB2_SYMBOLS];
    if(!jb2_collect(refs,nr,page,syms,&ni)||fresh>JB2_SYMBOLS-ni||fresh>JB2_SYMBOLS-jb2_nglyph||exported>ni+fresh)return 0;
    jpx_mq mq;if(!jb2_start(&mq,d+off+8,n-off-8))return 0;
    jb2_clear(jb2_stats,jb2_nc(t));jb2_intreset();
    unsigned done=0;int h=0;
    while(done<fresh){int dh,w=0;if(jb2_int(&mq,0,&dh)!=1||(h+=dh)<=0||h>(int)JB2_GLYPH_SIDE)return 0;
        unsigned before=done;
        for(;;){int dw,rc=jb2_int(&mq,1,&dw);if(rc==2)break;
            if(rc!=1||done==fresh||(w+=dw)<=0||w>(int)JB2_GLYPH_SIDE)return 0;
            if(!jb2_bitmap(&mq,d+2,(unsigned)w,(unsigned)h,t*2))return 0;
            unsigned g=jb2_nglyph++,bytes=((w+7)/8)*h;jb2_glyph[g].w=w;jb2_glyph[g].h=h;
            for(unsigned i=0;i<bytes;i++)jb2_glyph[g].bits[i]=jb2_region[i];syms[ni+done++]=(uint16_t)g;
        }if(before==done)return 0;
    }
    unsigned total=ni+fresh,at=0,count=0,flag=0;
    for(unsigned runs=0;at<total;runs++){
        int v;if(runs>2*JB2_SYMBOLS+2||jb2_int(&mq,2,&v)!=1||v<0||(unsigned)v>total-at)return 0;
        if(flag){if((unsigned)v>exported-count)return 0;for(int i=0;i<v;i++)jb2_dicts[jb2_ndict].sym[count++]=syms[at+i];}
        at+=v;flag^=1;
    }if(count!=exported)return 0;
    jb2_dicts[jb2_ndict].id=id;jb2_dicts[jb2_ndict].page=page;jb2_dicts[jb2_ndict++].n=count;return 1;
}
static int jb2_text(const uint8_t *d,unsigned n,unsigned w,unsigned h,unsigned page,const unsigned *refs,unsigned nr,unsigned *work){
    if(n<25||!nr)return 0;
    unsigned flags=(d[17]<<8)|d[18],ns=jb2_u32(d+19),ni,ls=(flags>>2)&3,strip=1u<<ls;
    /* Arithmetic, no refinement, TOPLEFT, not transposed; OR composition. */
    if((flags&0x81f3u)!=0x10u||ns>4096||!ns)return 0;
    int ds=(flags>>10)&31;if(ds>=16)ds-=32;
    uint16_t syms[JB2_SYMBOLS];if(!jb2_collect(refs,nr,page,syms,&ni)||!ni)return 0;
    unsigned idbits=0;while((1u<<idbits)<ni)idbits++;
    jpx_mq mq;if(!jb2_start(&mq,d+23,n-23))return 0;
    jb2_intreset();unsigned stride=(w+7)/8;for(unsigned i=0;i<stride*h;i++)jb2_region[i]=(flags&512)?255:0;
    int v;if(jb2_int(&mq,0,&v)!=1)return 0;
    int ty=-v*(int)strip,first=0;unsigned done=0;
    while(done<ns){if(jb2_int(&mq,0,&v)!=1)return 0;ty+=v*(int)strip;if(ty<-(int)JB2_SIDE||ty>2*(int)JB2_SIDE)return 0;
        if(jb2_int(&mq,1,&v)!=1)return 0;first+=v;if(first<-(int)JB2_SIDE||first>2*(int)JB2_SIDE)return 0;
        int sx=first;
        for(;;){
            if(done>=ns)return 0;
            int ct=0;if(ls&&(jb2_int(&mq,3,&ct)!=1||ct<0||(unsigned)ct>=strip))return 0;
            unsigned prev=1;for(unsigned i=0;i<idbits;i++){unsigned bit;if(!jpx_mq_decide(&mq,&jb2_idctx[prev],&bit))return 0;prev=2*prev+bit;}
            unsigned id=prev-(1u<<idbits);if(id>=ni)return 0;unsigned g=syms[id],gw=jb2_glyph[g].w,gh=jb2_glyph[g].h;
            if(gw*gh>8u*JB2_SIDE*JB2_SIDE-*work)return 0;*work+=gw*gh;
            for(unsigned y=0;y<gh;y++)for(unsigned x=0;x<gw;x++){
                int px=sx+(int)x,py=ty+ct+(int)y;
                if(px>=0&&py>=0&&(unsigned)px<w&&(unsigned)py<h&&jb2_at(jb2_glyph[g].bits,gw,gh,x,y))jb2_region[(unsigned)py*stride+(unsigned)px/8]|=(uint8_t)(128u>>((unsigned)px%8));
            }
            done++;sx+=(int)gw-1;
            int rc=jb2_int(&mq,2,&v);if(rc==2)break;if(rc!=1)return 0;sx+=v+ds;if(sx<-(int)JB2_SIDE||sx>2*(int)JB2_SIDE)return 0;
        }
    }return 1;
}
