/* MiOS: bounded baseline JPEG decoder, 8-bit, single interleaved scan.
 * No allocations, floating point, or external runtime. */
#define PJ_MAX 1024u
typedef struct {unsigned count[17];uint8_t val[256];unsigned valid;} pj_huff;
typedef struct {unsigned id,h,v,q,dc,ac;int pred;uint8_t pix[256];} pj_comp;
typedef struct {const uint8_t *p;unsigned n,i,bits,nb,err;} pj_bits;
static const uint8_t pj_zig[64]={0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
static unsigned pj_u16(const uint8_t *p){return p[0]*256u+p[1];}
static unsigned pj_get(pj_bits *s,unsigned n){unsigned v=0;while(n--){if(!s->nb){if(s->i>=s->n){s->err=1;return 0;}s->bits=s->p[s->i++];if(s->bits==255){if(s->i>=s->n||s->p[s->i]!=0){s->err=1;return 0;}s->i++;}s->nb=8;}v=(v<<1)|((s->bits>>--s->nb)&1);}return v;}
static int pj_symbol(pj_bits *s,const pj_huff *h){unsigned code=0,first=0,off=0;for(unsigned l=1;l<=16;l++){code=(code<<1)|pj_get(s,1);if(s->err)return -1;unsigned n=h->count[l];if(code>=first&&code-first<n)return h->val[off+code-first];off+=n;first=(first+n)<<1;}return -1;}
static int pj_signed(pj_bits *s,unsigned n){if(!n)return 0;unsigned a=pj_get(s,n);return a<(1u<<(n-1))?(int)a-(int)((1u<<n)-1):(int)a;}
static int pj_clamp(int v){return v<0?0:v>255?255:v;}
static const int16_t pj_basis[8][8]={
{724,1004,946,851,724,569,392,200},
{724,851,392,-200,-724,-1004,-946,-569},
{724,569,-392,-1004,-724,200,946,851},
{724,200,-946,-569,724,851,-392,-1004},
{724,-200,-946,569,724,-851,-392,1004},
{724,-569,-392,1004,-724,-200,946,-851},
{724,-851,392,200,-724,1004,-946,569},
{724,-1004,946,-851,724,-569,392,-200}
};
static void pj_idct(const int *c,uint8_t *out,unsigned stride){int tmp[64];for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++){int64_t z=0;for(unsigned u=0;u<8;u++)z+=(int64_t)c[y*8+u]*pj_basis[x][u];tmp[y*8+x]=(int)(z>>10);}for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++){int64_t z=0;for(unsigned v=0;v<8;v++)z+=(int64_t)tmp[v*8+x]*pj_basis[y][v];out[y*stride+x]=(uint8_t)pj_clamp(128+(int)((z+2048)>>12));}}
static int pj_block(pj_bits *s,pj_comp *c,const pj_huff *dc,const pj_huff *ac,const uint8_t *q,uint8_t *out){int z[64]={0};int k=pj_symbol(s,dc);if(k<0||k>11)return 0;c->pred+=pj_signed(s,(unsigned)k);if(s->err||c->pred < -2048||c->pred>2047)return 0;z[0]=c->pred*q[0];unsigned i=1;while(i<64){int a=pj_symbol(s,ac);if(a<0)return 0;if(!a)break;if(a==240){i+=16;if(i>64)return 0;continue;}unsigned run=(unsigned)a>>4,b=(unsigned)a&15;if(!b||b>10||i+run>=64)return 0;i+=run;z[pj_zig[i]]=pj_signed(s,b)*q[i];if(s->err)return 0;i++;}pj_idct(z,out,c->h*8);return 1;}
static int pj_marker(pj_bits *s,unsigned *m){s->nb=0;if(s->i>=s->n||s->p[s->i++]!=255)return 0;while(s->i<s->n&&s->p[s->i]==255)s->i++;if(s->i>=s->n)return 0;*m=s->p[s->i++];return *m!=0;}
static int pj_baseline(const uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned channels,uint8_t *out,unsigned cap){
    if(n<4||p[0]!=255||p[1]!=216||!w||!h||w>PJ_MAX||h>PJ_MAX||(channels!=1&&channels!=3)||w*h*channels>cap)return 0;
    pj_huff tables[2][4]={0};uint8_t quant[4][64];unsigned qmask=0,frame=0,nc=0,mh=0,mv=0,restart=0,jfif=0,adobe=0,transform=0;pj_comp c[3]={0};pj_bits s={p,n,2,0,0,0};
    for(unsigned segments=0;segments<256;segments++){
        unsigned m;if(!pj_marker(&s,&m)||s.n-s.i<2)return 0;unsigned len=pj_u16(p+s.i);if(len<2||len>s.n-s.i)return 0;const uint8_t *a=p+s.i+2;unsigned l=len-2;s.i+=len;
        if(m==0xdb){unsigned j=0;while(j<l){unsigned t=a[j++];if(t>3||l-j<64)return 0;for(unsigned k=0;k<64;k++){if(!a[j+k])return 0;quant[t][k]=a[j+k];}qmask|=1u<<t;j+=64;}}
        else if(m==0xc4){unsigned j=0;while(j<l){unsigned t=a[j++],cl=t>>4,id=t&15;if(cl>1||id>3||l-j<16)return 0;pj_huff *q=&tables[cl][id];unsigned total=0;int left=1;for(unsigned k=1;k<=16;k++){q->count[k]=a[j++];total+=q->count[k];left=left*2-(int)q->count[k];if(left<0||total>256)return 0;}if(!total||!left||l-j<total)return 0;for(unsigned k=0;k<total;k++)q->val[k]=a[j++];q->valid=1;}}
        else if(m==0xc0){if(frame||l<6||a[0]!=8||pj_u16(a+1)!=h||pj_u16(a+3)!=w)return 0;nc=a[5];if(nc!=channels||l!=6+3*nc)return 0;for(unsigned j=0;j<nc;j++){c[j].id=a[6+3*j];c[j].h=a[7+3*j]>>4;c[j].v=a[7+3*j]&15;c[j].q=a[8+3*j];if(!c[j].h||c[j].h>2||!c[j].v||c[j].v>2||c[j].q>3)return 0;for(unsigned k=0;k<j;k++)if(c[k].id==c[j].id)return 0;if(c[j].h>mh)mh=c[j].h;if(c[j].v>mv)mv=c[j].v;}if(nc==1&&(mh!=1||mv!=1))return 0;frame=1;}
        else if(m==0xdd){if(l!=2)return 0;restart=pj_u16(a);}
        else if(m==0xe0){if(l>=5&&a[0]=='J'&&a[1]=='F'&&a[2]=='I'&&a[3]=='F'&&!a[4])jfif=1;}
        else if(m==0xee){if(l>=12&&a[0]=='A'&&a[1]=='d'&&a[2]=='o'&&a[3]=='b'&&a[4]=='e'){adobe=1;transform=a[11];}}
        else if(m==0xda){if(!frame||l!=1+2*nc+3||a[0]!=nc||a[1+2*nc]!=0||a[2+2*nc]!=63||a[3+2*nc]!=0)return 0;unsigned order[3],seen=0;for(unsigned j=0;j<nc;j++){unsigned k=0;while(k<nc&&c[k].id!=a[1+2*j])k++;if(k==nc||(seen&(1u<<k)))return 0;seen|=1u<<k;order[j]=k;c[k].dc=a[2+2*j]>>4;c[k].ac=a[2+2*j]&15;if(c[k].dc>3||c[k].ac>3||!(qmask&(1u<<c[k].q))||!tables[0][c[k].dc].valid||!tables[1][c[k].ac].valid||mh%c[k].h||mv%c[k].v)return 0;}
            /* Only ordinary YCbCr (JFIF or conventional component IDs) and explicit Adobe RGB. */
            int rgb=0;if(nc==3){if(adobe){if(transform>1)return 0;rgb=transform==0;if(jfif&&rgb)return 0;}else if(!jfif&&(c[0].id!=1||c[1].id!=2||c[2].id!=3))return 0;}
            unsigned mw=mh*8,mheight=mv*8,mc=0,rst=0;for(unsigned y=0;y<h;y+=mheight)for(unsigned x=0;x<w;x+=mw){if(restart&&mc==restart){unsigned mark;if(!pj_marker(&s,&mark)||mark!=0xd0+rst)return 0;rst=(rst+1)&7;mc=0;for(unsigned k=0;k<nc;k++)c[k].pred=0;}for(unsigned j=0;j<nc;j++){pj_comp *v=&c[order[j]];for(unsigned by=0;by<v->v;by++)for(unsigned bx=0;bx<v->h;bx++)if(!pj_block(&s,v,&tables[0][v->dc],&tables[1][v->ac],quant[v->q],v->pix+by*8*v->h*8+bx*8))return 0;}mc++;
                for(unsigned dy=0;dy<mheight&&y+dy<h;dy++)for(unsigned dx=0;dx<mw&&x+dx<w;dx++){int v[3]={0};for(unsigned k=0;k<nc;k++)v[k]=c[k].pix[(dy*c[k].v/mv)*c[k].h*8+dx*c[k].h/mh];uint8_t *d=out+((y+dy)*w+x+dx)*nc;if(nc==1)d[0]=v[0];else if(rgb){for(unsigned k=0;k<3;k++)d[k]=v[k];}else{int cb=v[1]-128,cr=v[2]-128;d[0]=pj_clamp(v[0]+((91881*cr+32768)>>16));d[1]=pj_clamp(v[0]-((22554*cb+46802*cr+32768)>>16));d[2]=pj_clamp(v[0]+((116130*cb+32768)>>16));}}}
            unsigned mark;return !s.err&&pj_marker(&s,&mark)&&mark==0xd9&&s.i==n;
        }else if(m!=0xfe&&(m<0xe0||m>0xef))return 0;
    }return 0;
}

#include "mios_pdf_jpeg_progressive.h"
