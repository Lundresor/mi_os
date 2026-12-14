/* Bounded 8-bit Huffman progressive JPEG (SOF2). No OS or heap dependencies.
 * Reuses baseline bit reader, quantization and IDCT. Single active image. */
#define PJ_PBLOCKS (3u*128u*128u)
static int16_t pj_pcoeff[PJ_PBLOCKS*64u];
static uint8_t pj_pplane[3][PJ_MAX*PJ_MAX];
typedef struct {pj_comp c;unsigned offset,bw,bh,aw,ah;uint8_t stage[64],quant[64];} pj_pc;
static int pj_pstore(int16_t *v,int x){if(x < -32767 || x>32767)return 0;*v=(int16_t)x;return 1;}
static int pj_prefine(pj_bits *s,int16_t *v,int bit){if(pj_get(s,1)&&!((unsigned)(*v<0?-*v:*v)&(unsigned)bit)){if(!pj_pstore(v,*v+(*v<0?-bit:bit)))return 0;}return !s->err;}
static int pj_pblock(pj_bits *s,pj_pc *c,int16_t *z,const pj_huff *dc,const pj_huff *ac,unsigned ss,unsigned se,unsigned ah,unsigned al,unsigned *eob){
    int bit=1<<al;
    if(!ss){if(!ah){int k=pj_symbol(s,dc);if(k<0||k>11)return 0;c->c.pred+=pj_signed(s,(unsigned)k);if(c->c.pred < -2048||c->c.pred>2047||!pj_pstore(z,c->c.pred*bit))return 0;}
        else if(pj_get(s,1)){if(!pj_pstore(z,(int)*z|bit))return 0;}return !s->err;}
    unsigned k=ss;
    if(!ah){if(*eob){--*eob;return 1;}while(k<=se){int a=pj_symbol(s,ac);if(a<0)return 0;unsigned r=(unsigned)a>>4,b=(unsigned)a&15;
        if(!b){if(r==15){if(k+16>se+1)return 0;k+=16;continue;}*eob=(1u<<r)+pj_get(s,r)-1;return !s->err;}
        if(b>10||k+r>se)return 0;k+=r;if(!pj_pstore(&z[pj_zig[k++]],pj_signed(s,b)*bit)||s->err)return 0;}return 1;}
    if(!*eob){while(k<=se){int a=pj_symbol(s,ac);if(a<0)return 0;unsigned r=(unsigned)a>>4,b=(unsigned)a&15;int newv=0;
        if(b){if(b!=1)return 0;newv=pj_get(s,1)?bit:-bit;}
        else if(r!=15){*eob=(1u<<r)+pj_get(s,r);break;}
        else r=16;
        int placed=0;while(k<=se){int16_t *v=&z[pj_zig[k++]];if(*v){if(!pj_prefine(s,v,bit))return 0;continue;}
            if(r){r--;if(!r&&!newv){placed=1;break;}continue;}
            if(!newv)return 0;*v=(int16_t)newv;placed=1;break;}
        if(!placed||s->err)return 0;}}
    if(*eob){for(;k<=se;k++){int16_t *v=&z[pj_zig[k]];if(*v&&!pj_prefine(s,v,bit))return 0;}--*eob;}
    return !s->err;
}
static int pj_progressive(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned channels,uint8_t *out,unsigned cap){
    if(n<4||p[0]!=255||p[1]!=216||!w||!h||w>PJ_MAX||h>PJ_MAX||(channels!=1&&channels!=3)||w*h*channels>cap)return 0;
    pj_huff tables[2][4]={0};uint8_t quant[4][64];unsigned qmask=0,frame=0,nc=0,mh=0,mv=0,restart=0,jfif=0,adobe=0,transform=0,scans=0,blocks=0;pj_pc c[3]={0};pj_bits s={p,n,2,0,0,0};
    for(unsigned segments=0;segments<512;segments++){
        unsigned m;if(!pj_marker(&s,&m))return 0;
        if(m==0xd9){if(!scans||s.i!=n)return 0;int rgb=0;if(nc==3){if(adobe){if(transform>1)return 0;rgb=transform==0;if(jfif&&rgb)return 0;}else if(!jfif&&(c[0].c.id!=1||c[1].c.id!=2||c[2].c.id!=3))return 0;}
            for(unsigned j=0;j<nc;j++){pj_pc *v=&c[j];if(v->stage[0]==255)return 0;unsigned stride=v->bw*8;
                for(unsigned y=0;y<v->bh;y++)for(unsigned x=0;x<v->bw;x++){int zz[64];int16_t *z=pj_pcoeff+(v->offset+y*v->bw+x)*64;for(unsigned k=0;k<64;k++)zz[pj_zig[k]]=z[pj_zig[k]]*v->quant[k];pj_idct(zz,pj_pplane[j]+y*8*stride+x*8,stride);}}
            for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){int v[3]={0};for(unsigned j=0;j<nc;j++)v[j]=pj_pplane[j][(y*c[j].c.v/mv)*c[j].bw*8+x*c[j].c.h/mh];uint8_t *d=out+(y*w+x)*nc;
                if(nc==1)d[0]=v[0];else if(rgb){for(unsigned j=0;j<3;j++)d[j]=v[j];}else{int cb=v[1]-128,cr=v[2]-128;d[0]=pj_clamp(v[0]+((91881*cr+32768)>>16));d[1]=pj_clamp(v[0]-((22554*cb+46802*cr+32768)>>16));d[2]=pj_clamp(v[0]+((116130*cb+32768)>>16));}}
            return 1;}
        if(s.n-s.i<2)return 0;unsigned len=pj_u16(p+s.i);if(len<2||len>s.n-s.i)return 0;const uint8_t *a=p+s.i+2;unsigned l=len-2;s.i+=len;
        if(m==0xdb){unsigned j=0;while(j<l){unsigned t=a[j++];if(t>3||l-j<64)return 0;for(unsigned k=0;k<64;k++){if(!a[j+k])return 0;quant[t][k]=a[j+k];}qmask|=1u<<t;j+=64;}}
        else if(m==0xc4){unsigned j=0;while(j<l){unsigned t=a[j++],cl=t>>4,id=t&15;if(cl>1||id>3||l-j<16)return 0;pj_huff *q=&tables[cl][id];unsigned total=0;int left=1;for(unsigned k=1;k<=16;k++){q->count[k]=a[j++];total+=q->count[k];left=left*2-(int)q->count[k];if(left<0||total>256)return 0;}if(!total||!left||l-j<total)return 0;for(unsigned k=0;k<total;k++)q->val[k]=a[j++];q->valid=1;}}
        else if(m==0xc2){if(frame||l<6||a[0]!=8||pj_u16(a+1)!=h||pj_u16(a+3)!=w)return 0;nc=a[5];if(nc!=channels||l!=6+3*nc)return 0;for(unsigned j=0;j<nc;j++){pj_comp *v=&c[j].c;v->id=a[6+3*j];v->h=a[7+3*j]>>4;v->v=a[7+3*j]&15;v->q=a[8+3*j];if(!v->h||v->h>2||!v->v||v->v>2||v->q>3)return 0;for(unsigned k=0;k<j;k++)if(c[k].c.id==v->id)return 0;if(v->h>mh)mh=v->h;if(v->v>mv)mv=v->v;}
            unsigned mx=(w+8*mh-1)/(8*mh),my=(h+8*mv-1)/(8*mv);for(unsigned j=0;j<nc;j++){pj_pc *v=&c[j];if(mh%v->c.h||mv%v->c.v)return 0;v->bw=mx*v->c.h;v->bh=my*v->c.v;v->aw=(w*v->c.h+8*mh-1)/(8*mh);v->ah=(h*v->c.v+8*mv-1)/(8*mv);v->offset=blocks;unsigned nb=v->bw*v->bh;if(nb>PJ_PBLOCKS-blocks||v->bw>128||v->bh>128)return 0;blocks+=nb;for(unsigned k=0;k<64;k++)v->stage[k]=255;}for(unsigned k=0;k<blocks*64;k++)pj_pcoeff[k]=0;frame=1;}
        else if(m==0xdd){if(l!=2)return 0;restart=pj_u16(a);}
        else if(m==0xe0){if(l>=5&&a[0]=='J'&&a[1]=='F'&&a[2]=='I'&&a[3]=='F'&&!a[4])jfif=1;}
        else if(m==0xee){if(l>=12&&a[0]=='A'&&a[1]=='d'&&a[2]=='o'&&a[3]=='b'&&a[4]=='e'){adobe=1;transform=a[11];}}
        else if(m==0xda){if(!frame||l<6||++scans>128)return 0;unsigned ns=a[0];if(!ns||ns>nc||l!=1+2*ns+3)return 0;unsigned ss=a[1+2*ns],se=a[2+2*ns],ah=a[3+2*ns]>>4,al=a[3+2*ns]&15;
            if(ss>se||se>63||(!ss&&se)||(ss&&ns!=1)||ah>13||al>13||(ah&&ah!=al+1))return 0;unsigned order[3],seen=0;
            for(unsigned j=0;j<ns;j++){unsigned k=0;while(k<nc&&c[k].c.id!=a[1+2*j])k++;if(k==nc||(seen&(1u<<k)))return 0;seen|=1u<<k;order[j]=k;pj_pc *v=&c[k];v->c.dc=a[2+2*j]>>4;v->c.ac=a[2+2*j]&15;v->c.pred=0;
                if(v->c.dc>3||v->c.ac>3||!(qmask&(1u<<v->c.q))||(!ss&&!ah&&!tables[0][v->c.dc].valid)||(ss&&!tables[1][v->c.ac].valid)||(ss&&v->stage[0]==255))return 0;
                for(unsigned z=0;z<64;z++){if(v->stage[0]==255)v->quant[z]=quant[v->c.q][z];else if(v->quant[z]!=quant[v->c.q][z])return 0;}
                for(unsigned z=ss;z<=se;z++){if(v->stage[z]!=(ah?ah:255))return 0;v->stage[z]=(uint8_t)al;}}
            unsigned nx=ns==1?c[order[0]].aw:(w+8*mh-1)/(8*mh),ny=ns==1?c[order[0]].ah:(h+8*mv-1)/(8*mv),mc=0,rst=0,eob=0;
            for(unsigned y=0;y<ny;y++)for(unsigned x=0;x<nx;x++){if(restart&&mc==restart){unsigned mark;if(eob||!pj_marker(&s,&mark)||mark!=0xd0+rst)return 0;rst=(rst+1)&7;mc=0;for(unsigned j=0;j<ns;j++)c[order[j]].c.pred=0;}
                for(unsigned j=0;j<ns;j++){pj_pc *v=&c[order[j]];unsigned bx=ns==1?1:v->c.h,by=ns==1?1:v->c.v;
                    for(unsigned yy=0;yy<by;yy++)for(unsigned xx=0;xx<bx;xx++){int16_t *z=pj_pcoeff+(v->offset+(y*by+yy)*v->bw+x*bx+xx)*64;if(!pj_pblock(&s,v,z,&tables[0][v->c.dc],&tables[1][v->c.ac],ss,se,ah,al,&eob))return 0;}}
                mc++;}if(eob||s.err)return 0;
        }else if(m!=0xfe&&(m<0xe0||m>0xef))return 0;
    }return 0;
}
/* Dispatch by frame marker before entropy data. Preserve the baseline path. */
static int pj_decode(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned channels,uint8_t *out,unsigned cap){
    if(n<4||p[0]!=255||p[1]!=216)return 0;pj_bits s={p,n,2,0,0,0};for(unsigned i=0;i<256;i++){unsigned m;if(!pj_marker(&s,&m))return 0;if(m==0xc0)return pj_baseline(p,n,w,h,channels,out,cap);if(m==0xc2)return pj_progressive(p,n,w,h,channels,out,cap);if(s.n-s.i<2)return 0;unsigned len=pj_u16(p+s.i);if(len<2||len>s.n-s.i)return 0;s.i+=len;}return 0;
}
