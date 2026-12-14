/* Reference attribution for MQ conventions and table (OpenJPEG, BSD-2-Clause):
 * Copyright (c) 2002-2014, Universite catholique de Louvain (UCL), Belgium
 * Copyright (c) 2002-2014, Professor Benoit Macq
 * Copyright (c) 2001-2003, David Janssens
 * Copyright (c) 2002-2003, Yannick Verschueren
 * Copyright (c) 2003-2007, Francois-Olivier Devaux
 * Copyright (c) 2003-2014, Antonin Descampe
 * Copyright (c) 2005, Herve Drolon, FreeImage Team
 * Copyright (c) 2008, Jerome Fimes, Communications & Systemes <jerome.fimes@c-s.fr>
 * All rights reserved.
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS `AS IS'
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
/* MiOS JPX 14.1.8.5-6. Bounded packet primitives and MQ decision decoder.
 * JPEG 2000 Part 1 MQ probability states and arithmetic conventions.
 * Reference: OpenJPEG mqc.c / mqc_inl.h (BSD-2-Clause),
 * https://github.com/uclouvain/openjpeg/tree/master/src/lib/openjp2
 * Implementation uses read-only bounded input and explicit context indices.
 */
#ifndef MIOS_JPX_PACKETS_H
#define MIOS_JPX_PACKETS_H
#include <stdint.h>
typedef struct {const uint8_t *p;unsigned n,pos,left,byte;} jpx_bits;
static int jpx_bits_get(jpx_bits *b,unsigned count,unsigned *out){
    if(count>32)return 0;unsigned v=0;
    while(count--){if(!b->left){if(b->pos>=b->n)return 0;unsigned old=b->byte;b->byte=b->p[b->pos++];b->left=old==255?7:8;if(old==255&&(b->byte&128))return 0;}v=(v<<1)|((b->byte>>--b->left)&1);}
    *out=v;return 1;
}
static int jpx_bits_align(jpx_bits *b){if(b->byte==255){if(b->pos>=b->n||(b->p[b->pos]&128))return 0;b->byte=b->p[b->pos++];}b->left=0;return 1;}
static int jpx_pass_count(jpx_bits *b,unsigned *out){unsigned v;if(!jpx_bits_get(b,1,&v))return 0;if(!v){*out=1;return 1;}if(!jpx_bits_get(b,1,&v))return 0;if(!v){*out=2;return 1;}if(!jpx_bits_get(b,2,&v))return 0;if(v<3){*out=3+v;return 1;}if(!jpx_bits_get(b,5,&v))return 0;if(v<31){*out=6+v;return 1;}if(!jpx_bits_get(b,7,&v))return 0;*out=37+v;return 1;}
typedef struct {unsigned present,included,zero_planes,passes,length,header;} jpx_packet;
/* First layer, one subband, one codeblock, ordinary MQ, no SOP/EPH.
 * The two tag trees have exactly one leaf; no multi-layer state here. */
static int jpx_packet_one(const uint8_t *p,unsigned n,jpx_packet *out){
    jpx_bits b={p,n,0,0,0};jpx_packet r={0};unsigned v,lblock=3,k;
    if(!jpx_bits_get(&b,1,&r.present))return 0;
    if(r.present){if(!jpx_bits_get(&b,1,&r.included))return 0;if(r.included){
        do{if(!jpx_bits_get(&b,1,&v))return 0;if(!v&&++r.zero_planes>38)return 0;}while(!v);
        if(!jpx_pass_count(&b,&r.passes))return 0;
        do{if(!jpx_bits_get(&b,1,&v))return 0;if(v&&++lblock>24)return 0;}while(v);
        for(k=r.passes;k>1;k>>=1)lblock++;
        if(!jpx_bits_get(&b,lblock,&r.length))return 0;
    }}
    if(!jpx_bits_align(&b)||r.length>n-b.pos)return 0;r.header=b.pos;*out=r;return 1;
}
/* State: Qe, next MPS index, next LPS index, switch MPS flag. */
static const struct {uint16_t q;uint8_t m,l,s;} jpx_mq_tab[47]={
{0x5601,1,1,1},{0x3401,2,6,0},{0x1801,3,9,0},{0x0ac1,4,12,0},{0x0521,5,29,0},{0x0221,38,33,0},{0x5601,7,6,1},{0x5401,8,14,0},{0x4801,9,14,0},{0x3801,10,14,0},{0x3001,11,17,0},{0x2401,12,18,0},{0x1c01,13,20,0},{0x1601,29,21,0},{0x5601,15,14,1},{0x5401,16,14,0},{0x5101,17,15,0},{0x4801,18,16,0},{0x3801,19,17,0},{0x3401,20,18,0},{0x3001,21,19,0},{0x2801,22,19,0},{0x2401,23,20,0},{0x2201,24,21,0},{0x1c01,25,22,0},{0x1801,26,23,0},{0x1601,27,24,0},{0x1401,28,25,0},{0x1201,29,26,0},{0x1101,30,27,0},{0x0ac1,31,28,0},{0x09c1,32,29,0},{0x08a1,33,30,0},{0x0521,34,31,0},{0x0441,35,32,0},{0x02a1,36,33,0},{0x0221,37,34,0},{0x0141,38,35,0},{0x0111,39,36,0},{0x0085,40,37,0},{0x0049,41,38,0},{0x0025,42,39,0},{0x0015,43,40,0},{0x0009,44,41,0},{0x0005,45,42,0},{0x0001,45,43,0},{0x5601,46,46,0}};
typedef struct {unsigned idx,mps;} jpx_mq_ctx;
typedef struct {const uint8_t *p;unsigned n,pos,ct,pad;uint32_t a,c;} jpx_mq;
static void jpx_mq_byte(jpx_mq *d){unsigned curr=d->pos<d->n?d->p[d->pos]:255;unsigned next=d->pos+1<d->n?d->p[d->pos+1]:255;
    if(curr==255&&next>0x8f){d->c+=0xff00;d->ct=8;d->pad++;}
    else {d->pos++;d->ct=curr==255?7:8;d->c+=(uint32_t)next<<(curr==255?9:8);}}
static int jpx_mq_init(jpx_mq *d,const uint8_t *p,unsigned n){if(!p||!n||n>0x7fffffffu)return 0;*d=(jpx_mq){p,n,0,0,0,0x8000,(uint32_t)p[0]<<16};jpx_mq_byte(d);d->c<<=7;d->ct-=7;return 1;}
static int jpx_mq_decide(jpx_mq *d,jpx_mq_ctx *ctx,unsigned *out){if(ctx->idx>=47||ctx->mps>1)return 0;unsigned i=ctx->idx,q=jpx_mq_tab[i].q,mps=ctx->mps,lps;
    d->a-=q;
    if((d->c>>16)<q){lps=d->a>=q;d->a=q;}
    else{d->c-=q<<16;if(d->a>=0x8000){*out=mps;return 1;}lps=d->a<q;}
    *out=mps^lps;ctx->idx=lps?jpx_mq_tab[i].l:jpx_mq_tab[i].m;if(lps)ctx->mps^=jpx_mq_tab[i].s;
    do{if(!d->ct)jpx_mq_byte(d);d->a<<=1;d->c<<=1;d->ct--;}while(d->a<0x8000);return 1;}
#endif
