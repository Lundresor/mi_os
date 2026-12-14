#ifndef MIOS_JPX_LAYERS_H
#define MIOS_JPX_LAYERS_H
/* One tile/precinct, ordinary MQ segment, up to eight layers. Packet state
 * persists across layers; decode concatenated segment only after final layer.
 * Final complete passes only (partial bitplanes rejected by Tier-1). */
#define JPL_LAYERS 8
#define JPL_BLOCKS 3072
#define JPL_GROUPS 15
typedef struct {unsigned off[JPL_LAYERS],len[JPL_LAYERS];unsigned planes,passes,lblock;} jpx_layer_block;
typedef struct {jpx_band_desc d;unsigned nx,ny,first;jpx_tree inc,zp;} jpx_layer_band;
typedef struct {unsigned nb; jpx_layer_band b[3];} jpx_layer_group;
static jpx_layer_block jpx_layer_blocks[JPL_BLOCKS];
static jpx_layer_group jpx_layer_groups[JPL_GROUPS];
static unsigned jpx_layer_count;
static int jpx_layer_setup(jpx_layer_group *g,const jpx_band_desc *d,unsigned nb,unsigned cw,unsigned ch){
 g->nb=nb;
 for(unsigned k=0;k<nb;k++){jpx_layer_band *b=&g->b[k];b->d=d[k];b->nx=(d[k].w+cw-1)/cw;b->ny=(d[k].h+ch-1)/ch;b->first=jpx_layer_count;
 if(!jpx_tree_init(&b->inc,b->nx,b->ny)||!jpx_tree_init(&b->zp,b->nx,b->ny)||b->nx*b->ny>JPL_BLOCKS-jpx_layer_count)return 0;
 for(unsigned i=0;i<b->nx*b->ny;i++){jpx_layer_block *q=&jpx_layer_blocks[jpx_layer_count++];*q=(jpx_layer_block){0};q->lblock=3;}}
 return 1;
}
static int jpx_layer_packet(const uint8_t *p,unsigned n,unsigned *offset,jpx_layer_group *g,unsigned layer){
 if(*offset>=n||layer>=JPL_LAYERS)return 0;jpx_bits bits={p+*offset,n-*offset,0,0,0};unsigned present,v;
 if(!jpx_bits_get(&bits,1,&present))return 0;
 if(present)for(unsigned k=0;k<g->nb;k++){jpx_layer_band *b=&g->b[k];for(unsigned y=0;y<b->ny;y++)for(unsigned x=0;x<b->nx;x++){
 jpx_layer_block *q=&jpx_layer_blocks[b->first+y*b->nx+x];unsigned included;
 if(q->passes){if(!jpx_bits_get(&bits,1,&included))return 0;}else if(!jpx_tree_get(&b->inc,&bits,x,y,layer+1,&included))return 0;
 if(!included)continue;
 if(!q->passes){unsigned z=0;do{if(z>=b->d.planes||!jpx_tree_get(&b->zp,&bits,x,y,z+1,&v))return 0;if(!v)z++;}while(!v);q->planes=b->d.planes-z;if(!q->planes||q->planes>15)return 0;}
 unsigned np;if(!jpx_pass_count(&bits,&np)||np>3*q->planes-2-q->passes)return 0;q->passes+=np;
 do{if(!jpx_bits_get(&bits,1,&v))return 0;if(v&&++q->lblock>24)return 0;}while(v);
 unsigned lb=q->lblock;for(unsigned j=np;j>1;j>>=1)lb++;
 if(!jpx_bits_get(&bits,lb,&q->len[layer]))return 0;
 }}
 if(!jpx_bits_align(&bits))return 0;unsigned pos=*offset+bits.pos;
 for(unsigned k=0;k<g->nb;k++){jpx_layer_band *b=&g->b[k];for(unsigned i=0;i<b->nx*b->ny;i++){jpx_layer_block *q=&jpx_layer_blocks[b->first+i];unsigned z=q->len[layer];if(z>n-pos)return 0;q->off[layer]=pos;pos+=z;}}
 *offset=pos;return 1;
}
static int jpx_layer_finish(const uint8_t *p,unsigned n,jpx_layer_group *g,unsigned layers,unsigned cw,unsigned ch,int *a,unsigned stride,const int32_t *steps){
 static uint8_t buf[65536];int16_t out[1024];uint8_t precision[1024];
 for(unsigned k=0;k<g->nb;k++){jpx_layer_band *b=&g->b[k];jpx_band_desc *d=&b->d;for(unsigned y=0;y<b->ny;y++)for(unsigned x=0;x<b->nx;x++){
 jpx_layer_block *q=&jpx_layer_blocks[b->first+y*b->nx+x];unsigned bw=d->w-x*cw,bh=d->h-y*ch;if(bw>cw)bw=cw;if(bh>ch)bh=ch;
 unsigned total=0;for(unsigned l=0;l<layers;l++){unsigned len=q->len[l],off=q->off[l];if(off>n||len>n-off||len>sizeof buf-total)return 0;for(unsigned j=0;j<len;j++)buf[total+j]=p[off+j];total+=len;}
 if(!jpx_t1_partial(buf,total,bw,bh,q->planes,q->passes,d->orient,out,precision))return 0;
 for(unsigned yy=0;yy<bh;yy++)for(unsigned xx=0;xx<bw;xx++){int *v=&a[(d->y+y*ch+yy)*stride+d->x+x*cw+xx];unsigned i=yy*bw+xx;int m=out[i];unsigned a=m<0?-m:m;unsigned half=1u<<precision[i];if(steps){int64_t z=a?((int64_t)(2*a+half)*steps[k]+1)>>1:0;if(!jpi_store(m<0?-z:z,v))return 0;}else{int z=a?(int)(a+(half>>1)):0;*v=m<0?-z:z;}}
 }}return 1;
}
static int jpx_layer_decode(const uint8_t *p,unsigned len,unsigned cw,unsigned ch,unsigned nc,const jpx_coding *c,const unsigned *ws,const unsigned *hs,const jpi_quant *quant,const int32_t *steps,int a[3][65536],unsigned stride){
 unsigned levels=c->levels; jpx_layer_count=0;unsigned offset=0;
 for(unsigned res=0;res<=levels;res++){unsigned r=levels-res+(res!=0),lw=ws[r],lh=hs[r];jpx_band_desc d[3];unsigned nb=res?3:1,qi=res?1+3*(res-1):0;
 if(!res)d[0]=(jpx_band_desc){lw,lh,0,0,0,9};else{unsigned hw=ws[r-1]-lw,hh=hs[r-1]-lh;d[0]=(jpx_band_desc){hw,lh,lw,0,1,10};d[1]=(jpx_band_desc){lw,hh,0,lh,2,10};d[2]=(jpx_band_desc){hw,hh,lw,lh,3,11};}
 if(!c->transform)for(unsigned j=0;j<nb;j++)d[j].planes=quant->exp[qi+j]+quant->guard-1;
 for(unsigned k=0;k<nc;k++)if(!jpx_layer_setup(&jpx_layer_groups[res*nc+k],d,nb,cw,ch))return 0;
 }
 /* LRCP or RLCP: one precinct and zero origin. */
 unsigned dims[5][3]={{c->layers,levels+1,nc},{levels+1,c->layers,nc},{levels+1,nc,c->layers},{nc,levels+1,c->layers},{nc,levels+1,c->layers}};
 if(c->progression>4)return 0;unsigned *d=dims[c->progression];
 for(unsigned i=0;i<d[0];i++)for(unsigned j=0;j<d[1];j++)for(unsigned k=0;k<d[2];k++){unsigned l,res,comp;switch(c->progression){case 0:l=i;res=j;comp=k;break;case 1:res=i;l=j;comp=k;break;case 2:res=i;comp=j;l=k;break;default:comp=i;res=j;l=k;break;}if(!jpx_layer_packet(p,len,&offset,&jpx_layer_groups[res*nc+comp],l))return 0;}
 if(offset!=len)return 0;
 for(unsigned res=0;res<=levels;res++)for(unsigned k=0;k<nc;k++)if(!jpx_layer_finish(p,len,&jpx_layer_groups[res*nc+k],c->layers,cw,ch,a[k],stride,c->transform?0:steps+(res?1+3*(res-1):0)))return 0;
 return 1;
}
#endif
