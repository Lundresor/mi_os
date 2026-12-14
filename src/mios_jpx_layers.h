#ifndef MIOS_JPX_LAYERS_H
#define MIOS_JPX_LAYERS_H
/* One tile/precinct, ordinary MQ segment, up to eight layers. Packet state
 * persists across layers; decode concatenated segment only after final layer.
 * Final complete passes only (partial bitplanes rejected by Tier-1). */
#define JPL_LAYERS 8
#define JPL_BLOCKS 3072
#define JPL_GROUPS 3072
#define JPL_TREE_NODES (JPL_BLOCKS*3)
/* Compact tag trees: only actual nodes, shared bounded storage. */
typedef struct {unsigned w[6],off[6],depth;} jpl_tree;
static uint8_t jpl_low[2][JPL_TREE_NODES],jpl_val[2][JPL_TREE_NODES];
static unsigned jpl_nodes;
static int jpl_tree_init(jpl_tree *t,unsigned w,unsigned h){
 if(!w||!h||w>32||h>32)return 0;unsigned k=0;for(;;){unsigned n=w*h;if(n>JPL_TREE_NODES-jpl_nodes)return 0;t->w[k]=w;t->off[k]=jpl_nodes;for(unsigned i=0;i<n;i++){jpl_low[0][jpl_nodes+i]=jpl_low[1][jpl_nodes+i]=0;jpl_val[0][jpl_nodes+i]=jpl_val[1][jpl_nodes+i]=255;}jpl_nodes+=n;if(w==1&&h==1)break;k++;w=(w+1)/2;h=(h+1)/2;}t->depth=k;return 1;
}
static int jpl_tree_get(jpl_tree *t,unsigned which,jpx_bits *b,unsigned x,unsigned y,unsigned threshold,unsigned *included){
 unsigned low=0,v;uint8_t *lo=jpl_low[which],*va=jpl_val[which];for(int k=(int)t->depth;k>=0;k--){unsigned i=t->off[k]+(y>>k)*t->w[k]+(x>>k);if(low<lo[i])low=lo[i];while(low<threshold&&low<va[i]){if(!jpx_bits_get(b,1,&v))return 0;if(v)va[i]=low;else low++;}lo[i]=low;}*included=va[t->off[0]+y*t->w[0]+x]<threshold;return 1;
}
typedef struct {unsigned off[JPL_LAYERS],len[JPL_LAYERS];unsigned planes,passes,lblock;} jpx_layer_block;
typedef struct {jpx_band_desc d;unsigned nx,ny,first;jpl_tree tree;} jpx_layer_band;
typedef struct {unsigned nb,res,comp,x,y,cw,ch; jpx_layer_band b[3];} jpx_layer_group;
static jpx_layer_block jpx_layer_blocks[JPL_BLOCKS];
static jpx_layer_group jpx_layer_groups[JPL_GROUPS];
static unsigned jpx_layer_count;
static int jpx_layer_setup(jpx_layer_group *g,const jpx_band_desc *d,unsigned nb,unsigned cw,unsigned ch){
 g->nb=nb;
 for(unsigned k=0;k<nb;k++){jpx_layer_band *b=&g->b[k];b->d=d[k];b->nx=(d[k].w+cw-1)/cw;b->ny=(d[k].h+ch-1)/ch;b->first=jpx_layer_count;
 if(!b->nx||!b->ny){b->nx=b->ny=0;continue;}if(!jpl_tree_init(&b->tree,b->nx,b->ny)||b->nx*b->ny>JPL_BLOCKS-jpx_layer_count)return 0;
 for(unsigned i=0;i<b->nx*b->ny;i++){jpx_layer_block *q=&jpx_layer_blocks[jpx_layer_count++];*q=(jpx_layer_block){0};q->lblock=3;}}
 return 1;
}
/* Tile-part boundaries, relative to concatenated packet bytes. Each packet
 * must fit within its original part. SOP sequence field is informational. */
#define JPX_PARTS_PER_TILE 64u
static unsigned jpx_part_ends[JPX_PARTS_PER_TILE],jpx_part_count,jpx_part_cursor;
static int jpx_layer_packet(const uint8_t *p,unsigned n,unsigned *offset,jpx_layer_group *g,unsigned layer,unsigned flags){
 if(jpx_part_count){while(jpx_part_cursor<jpx_part_count&&*offset==jpx_part_ends[jpx_part_cursor])jpx_part_cursor++;if(jpx_part_cursor>=jpx_part_count||*offset>jpx_part_ends[jpx_part_cursor]||jpx_part_ends[jpx_part_cursor]>n)return 0;n=jpx_part_ends[jpx_part_cursor];}
 if(*offset>=n||layer>=JPL_LAYERS)return 0;
 if((flags&2)&&n-*offset>=2&&jpx_u16(p+*offset)==0xff91){if(n-*offset<6||jpx_u16(p+*offset+2)!=4)return 0;*offset+=6;}
 if(*offset>=n)return 0;jpx_bits bits={p+*offset,n-*offset,0,0,0};unsigned present,v;
 if(!jpx_bits_get(&bits,1,&present))return 0;
 if(present)for(unsigned k=0;k<g->nb;k++){jpx_layer_band *b=&g->b[k];for(unsigned y=0;y<b->ny;y++)for(unsigned x=0;x<b->nx;x++){
 jpx_layer_block *q=&jpx_layer_blocks[b->first+y*b->nx+x];unsigned included;
 if(q->passes){if(!jpx_bits_get(&bits,1,&included))return 0;}else if(!jpl_tree_get(&b->tree,0,&bits,x,y,layer+1,&included))return 0;
 if(!included)continue;
 if(!q->passes){unsigned z=0;do{if(z>=b->d.planes||!jpl_tree_get(&b->tree,1,&bits,x,y,z+1,&v))return 0;if(!v)z++;}while(!v);q->planes=b->d.planes-z;if(!q->planes||q->planes>15)return 0;}
 unsigned np;if(!jpx_pass_count(&bits,&np)||np>3*q->planes-2-q->passes)return 0;q->passes+=np;
 do{if(!jpx_bits_get(&bits,1,&v))return 0;if(v&&++q->lblock>24)return 0;}while(v);
 unsigned lb=q->lblock;for(unsigned j=np;j>1;j>>=1)lb++;
 if(!jpx_bits_get(&bits,lb,&q->len[layer]))return 0;
 }}
 if(!jpx_bits_align(&bits))return 0;unsigned pos=*offset+bits.pos;
 if(flags&4){if(n-pos<2||jpx_u16(p+pos)!=0xff92)return 0;pos+=2;}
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
/* A group describes one resolution/component/precinct. Coordinates for
 * spatial progressions are in the reference grid (zero aligned origin). */
static unsigned jpl_min(unsigned a,unsigned b){return a<b?a:b;}
static unsigned jpl_key(const jpx_layer_group *g,unsigned prog){
 unsigned xy=g->y*256+g->x;
 if(prog==2)return ((g->res*65536u+xy)*3u+g->comp);
 if(prog==3)return ((xy*3u+g->comp)*5u+g->res);
 return ((g->comp*65536u+xy)*5u+g->res);
}
static int jpx_layer_decode(const uint8_t *p,unsigned len,unsigned cw,unsigned ch,unsigned nc,const jpx_coding *c,const unsigned *ws,const unsigned *hs,const jpi_quant *quant,const int32_t *steps,int a[3][65536],unsigned stride,const unsigned *px,const unsigned *py,unsigned flags){
 unsigned levels=c->levels; jpx_layer_count=0;jpl_nodes=0;jpx_part_cursor=0;unsigned offset=0,ng=0;
 for(unsigned res=0;res<=levels;res++){
 unsigned r=levels-res+(res!=0),lw=ws[r],lh=hs[r];jpx_band_desc d[3];unsigned nb=res?3:1,qi=res?1+3*(res-1):0;
 if(!res)d[0]=(jpx_band_desc){lw,lh,0,0,0,9};else{unsigned hw=ws[r-1]-lw,hh=hs[r-1]-lh;d[0]=(jpx_band_desc){hw,lh,lw,0,1,10};d[1]=(jpx_band_desc){lw,hh,0,lh,2,10};d[2]=(jpx_band_desc){hw,hh,lw,lh,3,11};}
 if(!c->transform)for(unsigned j=0;j<nb;j++)d[j].planes=quant->exp[qi+j]+quant->guard-1;
 unsigned pw=1u<<px[res],ph=1u<<py[res],bw=pw>>(res!=0),bh=ph>>(res!=0);if(!bw||!bh)return 0;
 unsigned gcw=jpl_min(cw,bw),gch=jpl_min(ch,bh),rw=ws[levels-res],rh=hs[levels-res];
 for(unsigned k=0;k<nc;k++)for(unsigned y=0;y<rh;y+=ph)for(unsigned x=0;x<rw;x+=pw){
 if(ng>=JPL_GROUPS)return 0;jpx_layer_group *g=&jpx_layer_groups[ng++];g->res=res;g->comp=k;g->x=x<<(levels-res);g->y=y<<(levels-res);g->cw=gcw;g->ch=gch;
 jpx_band_desc b[3];unsigned bx=x>>(res!=0),by=y>>(res!=0);
 for(unsigned j=0;j<nb;j++){b[j]=d[j];b[j].x+=jpl_min(bx,d[j].w);b[j].y+=jpl_min(by,d[j].h);b[j].w=bx<d[j].w?jpl_min(bw,d[j].w-bx):0;b[j].h=by<d[j].h?jpl_min(bh,d[j].h-by):0;}
 if(!jpx_layer_setup(g,b,nb,gcw,gch))return 0;
 }}
 if(c->progression==0){for(unsigned l=0;l<c->layers;l++)for(unsigned i=0;i<ng;i++)if(!jpx_layer_packet(p,len,&offset,&jpx_layer_groups[i],l,flags))return 0;}
 else if(c->progression==1){for(unsigned r=0;r<=levels;r++)for(unsigned l=0;l<c->layers;l++)for(unsigned i=0;i<ng;i++)if(jpx_layer_groups[i].res==r&&!jpx_layer_packet(p,len,&offset,&jpx_layer_groups[i],l,flags))return 0;}
 else if(c->progression<=4){static unsigned order[JPL_GROUPS];for(unsigned i=0;i<ng;i++){unsigned k=i,key=jpl_key(&jpx_layer_groups[i],c->progression);while(k&&jpl_key(&jpx_layer_groups[order[k-1]],c->progression)>key){order[k]=order[k-1];k--;}order[k]=i;}
 for(unsigned i=0;i<ng;i++)for(unsigned l=0;l<c->layers;l++)if(!jpx_layer_packet(p,len,&offset,&jpx_layer_groups[order[i]],l,flags))return 0;}
 else return 0;
 if(offset!=len)return 0;
 for(unsigned i=0;i<ng;i++){jpx_layer_group *g=&jpx_layer_groups[i];if(!jpx_layer_finish(p,len,g,c->layers,g->cw,g->ch,a[g->comp],stride,c->transform?0:steps+(g->res?1+3*(g->res-1):0)))return 0;}
 return 1;
}
#endif
