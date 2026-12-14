/* MiOS experimental PDF text reader. Read-only; bounded classic and stream xref subset. */
#ifndef MIOS_PDF_CORE_H
#define MIOS_PDF_CORE_H
#include <stdint.h>
#define PDF_OBJS 16384u
#define PDF_PAGES 256u
#define PDF_STREAM (2u*1024u*1024u)
#define PDF_TEXT 65536u
typedef struct {const uint8_t *p; unsigned n,i;} pdf_scan;
typedef struct {unsigned a,b;} pdf_tok;
static const uint8_t *pdf_data;
static unsigned pdf_size,pdf_count,pdf_root;
static unsigned pdf_off[PDF_OBJS],pdf_gen[PDF_OBJS],pdf_pages[PDF_PAGES];
#define PDF_OBJPOOL (8u*1024u*1024u)
static uint8_t pdf_objpool[PDF_OBJPOOL];
static unsigned pdf_pool_used;
static unsigned pdf_objindex[PDF_OBJS],pdf_objstart[PDF_OBJS],pdf_objlen[PDF_OBJS];
static uint8_t pdf_xtype[PDF_OBJS]; /* 0 unknown, 1 direct, 2 compressed, 3 free */
static uint8_t pdf_seen[PDF_OBJS],pdf_buf[PDF_STREAM];
static char pdf_text[PDF_TEXT];
static unsigned pdf_len,pdf_warn;
static const char *pdf_error;
static unsigned pdf_recovered,pdf_recovery_missing;
static int pdf_ws(unsigned c){return c==0||c==9||c==10||c==12||c==13||c==32;}
static int pdf_del(unsigned c){return pdf_ws(c)||c=='('||c==')'||c=='<'||c=='>'||c=='['||c==']'||c=='{'||c=='}'||c=='/'||c=='%';}
static int pdf_eq(pdf_scan s,pdf_tok t,const char *v){unsigned i=t.a;while(*v&&i<t.b)if(s.p[i++]!=(uint8_t)*v++)return 0;return !*v&&i==t.b;}
static void pdf_skip(pdf_scan *s){while(s->i<s->n){unsigned c=s->p[s->i];if(pdf_ws(c)){s->i++;continue;}if(c!='%')break;while(s->i<s->n&&s->p[s->i]!=10&&s->p[s->i]!=13)s->i++;}}
static int pdf_next(pdf_scan *s,pdf_tok *t){pdf_skip(s);t->a=t->b=s->i;if(s->i>=s->n)return 0;unsigned c=s->p[s->i++];if(c=='('){unsigned depth=1;while(s->i<s->n&&depth){c=s->p[s->i++];if(c=='\\'){if(s->i<s->n)s->i++;else return 0;}else if(c=='('){if(++depth>64)return 0;}else if(c==')')depth--;}if(depth)return 0;}else if(c=='<'||c=='>'){if(s->i<s->n&&s->p[s->i]==c)s->i++;else if(c=='<'){while(s->i<s->n&&s->p[s->i]!='>')s->i++;if(s->i==s->n)return 0;s->i++;}}else if(c=='/'){while(s->i<s->n&&!pdf_del(s->p[s->i]))s->i++;}else if(!pdf_del(c)){while(s->i<s->n&&!pdf_del(s->p[s->i]))s->i++;}t->b=s->i;return 1;}
static int pdf_uint(pdf_scan s,pdf_tok t,unsigned *v){unsigned n=0;if(t.a==t.b)return 0;for(unsigned i=t.a;i<t.b;i++){unsigned c=s.p[i];if(c<'0'||c>'9'||n>429496729u||(n==429496729u&&c>'5'))return 0;n=n*10+c-'0';}*v=n;return 1;}
static int pdf_getnum(pdf_scan *s,unsigned *v){pdf_tok t;return pdf_next(s,&t)&&pdf_uint(*s,t,v);}
static int pdf_ref(pdf_scan *s,unsigned *id){pdf_scan p=*s;pdf_tok t;unsigned g;if(!pdf_getnum(&p,id)||!pdf_getnum(&p,&g)||!pdf_next(&p,&t)||!pdf_eq(p,t,"R")||!*id||*id>=PDF_OBJS||(pdf_xtype[*id]!=1&&pdf_xtype[*id]!=2)||pdf_gen[*id]!=g)return 0;*s=p;return 1;}
static int pdf_value(pdf_scan *s,unsigned dep){pdf_tok t;if(dep>24||!pdf_next(s,&t))return 0;if(pdf_eq(*s,t,"<<")||pdf_eq(*s,t,"[")){int dict=pdf_eq(*s,t,"<<");for(;;){pdf_scan q=*s;if(!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,dict?">>":"]")){*s=q;return 1;}if(dict){if(q.p[t.a]!='/')return 0;*s=q;}if(!pdf_value(s,dep+1))return 0;}}else{unsigned a,b;pdf_scan q=*s;if(pdf_uint(*s,t,&a)&&pdf_getnum(&q,&b)&&pdf_next(&q,&t)&&pdf_eq(q,t,"R"))*s=q;}return 1;}
/* Return position of dictionary value, or -1 missing, -2 malformed. */
static int pdf_dict(pdf_scan s,const char *key,pdf_scan *out){pdf_tok t;if(!pdf_next(&s,&t)||!pdf_eq(s,t,"<<"))return -2;while(pdf_next(&s,&t)){if(pdf_eq(s,t,">>"))return -1;if(s.p[t.a]!='/')return -2;if(pdf_eq(s,t,key)){*out=s;return 0;}if(!pdf_value(&s,0))return -2;}return -2;}
static int pdf_obj(unsigned id,pdf_scan *s){unsigned a,b;pdf_tok t;if(!id||id>=PDF_OBJS)return 0;if(pdf_xtype[id]==2){if(!pdf_objlen[id])return 0;*s=(pdf_scan){pdf_objpool+pdf_objstart[id],pdf_objlen[id],0};return 1;}if(pdf_xtype[id]!=1||!pdf_off[id]||pdf_off[id]>=pdf_size)return 0;*s=(pdf_scan){pdf_data,pdf_size,pdf_off[id]};return pdf_getnum(s,&a)&&a==id&&pdf_getnum(s,&b)&&b==pdf_gen[id]&&pdf_next(s,&t)&&pdf_eq(*s,t,"obj");}
static int pdf_walk(unsigned id,unsigned depth){pdf_scan s,q;pdf_tok t;if(depth>24||pdf_seen[id]||!pdf_obj(id,&s))return 0;pdf_seen[id]=1;if(pdf_dict(s,"/Type",&q)||!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"/Page")){if(pdf_count==PDF_PAGES)return 0;pdf_pages[pdf_count++]=id;return 1;}if(!pdf_eq(q,t,"/Pages")||pdf_dict(s,"/Kids",&q))return 0;pdf_scan a=q;unsigned list;if(pdf_ref(&a,&list)){if(!pdf_obj(list,&q))return 0;}if(!pdf_next(&q,&t)||!pdf_eq(q,t,"["))return 0;for(;;){pdf_scan r=q;unsigned k;if(!pdf_next(&r,&t))return 0;if(pdf_eq(r,t,"]"))return 1;if(!pdf_ref(&q,&k)||!pdf_walk(k,depth+1))return 0;}}
/* RFC 1950/1951, bounded inflater. Canonical Huffman codes, no allocation. */
typedef struct {const uint8_t *p;unsigned n,i,bits,nb,err;} pdf_bits;
typedef struct {unsigned short count[16],sym[288];} pdf_huff;
static unsigned pdf_bits_get(pdf_bits *s,unsigned n){while(s->nb<n){if(s->i>=s->n){s->err=1;return 0;}s->bits|=(unsigned)s->p[s->i++]<<s->nb;s->nb+=8;}unsigned v=s->bits&((1u<<n)-1);s->bits>>=n;s->nb-=n;return v;}
static int pdf_hbuild(pdf_huff *h,const uint8_t *l,unsigned n){unsigned off[16],i;int left=1;for(i=0;i<16;i++)h->count[i]=0;for(i=0;i<n;i++){if(l[i]>15)return 0;h->count[l[i]]++;}if(h->count[0]==n)return 0;off[1]=0;for(i=1;i<=15;i++){left=left*2-h->count[i];if(left<0)return 0;if(i<15)off[i+1]=off[i]+h->count[i];}for(i=0;i<n;i++)if(l[i])h->sym[off[l[i]]++]=i;return 1;}
static int pdf_hdecode(pdf_bits *s,const pdf_huff *h){unsigned code=0,first=0,index=0;for(unsigned len=1;len<=15;len++){code|=pdf_bits_get(s,1);if(s->err)return -1;unsigned cnt=h->count[len];if(code>=first&&code-first<cnt)return h->sym[index+code-first];index+=cnt;first=(first+cnt)<<1;code<<=1;}return -1;}
static int pdf_inflate(const uint8_t *p,unsigned n,uint8_t *out,unsigned cap,unsigned *size){static const unsigned short lb[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};static const uint8_t le[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};static const unsigned short db[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};static const uint8_t order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};if(n<6||(p[0]&15)!=8||(p[0]>>4)>7||((p[0]*256u+p[1])%31)||(p[1]&32))return 0;pdf_bits s={p+2,n-6,0,0,0,0};unsigned w=0,final=0;while(!final){final=pdf_bits_get(&s,1);unsigned type=pdf_bits_get(&s,2);if(s.err)return 0;if(type==0){s.bits=0;s.nb=0;unsigned len=pdf_bits_get(&s,16),inv=pdf_bits_get(&s,16);if(s.err||(len^inv)!=65535||len>cap-w)return 0;while(len--)out[w++]=pdf_bits_get(&s,8);if(s.err)return 0;continue;}if(type==3)return 0;pdf_huff lit,dist,cl;uint8_t l[320]={0};unsigned nl=288,nd=32;if(type==1){for(unsigned i=0;i<288;i++)l[i]=i<144?8:i<256?9:i<280?7:8;for(unsigned i=288;i<320;i++)l[i]=5;}else{nl=257+pdf_bits_get(&s,5);nd=1+pdf_bits_get(&s,5);unsigned nc=4+pdf_bits_get(&s,4);uint8_t c[19]={0};if(nl>286||nd>32)return 0;for(unsigned i=0;i<nc;i++)c[order[i]]=pdf_bits_get(&s,3);if(s.err||!pdf_hbuild(&cl,c,19))return 0;unsigned i=0;while(i<nl+nd){int v=pdf_hdecode(&s,&cl);if(v<0)return 0;if(v<16){l[i++]=v;continue;}unsigned r,val=0;if(v==16){if(!i)return 0;val=l[i-1];r=3+pdf_bits_get(&s,2);}else if(v==17)r=3+pdf_bits_get(&s,3);else if(v==18)r=11+pdf_bits_get(&s,7);else return 0;if(s.err||r>nl+nd-i)return 0;while(r--)l[i++]=val;}}if(!l[256]||!pdf_hbuild(&lit,l,nl))return 0;int have_dist=pdf_hbuild(&dist,l+nl,nd);for(;;){int v=pdf_hdecode(&s,&lit);if(v<0)return 0;if(v<256){if(w==cap)return 0;out[w++]=v;}else if(v==256)break;else{if(v>285||!have_dist)return 0;unsigned len=lb[v-257]+pdf_bits_get(&s,le[v-257]);int d=pdf_hdecode(&s,&dist);if(d<0||d>29)return 0;unsigned back=db[d]+pdf_bits_get(&s,d<4?0:(d/2-1));if(s.err||back>w||len>cap-w)return 0;while(len--){out[w]=out[w-back];w++;}}}}if(s.err||s.i!=s.n)return 0;unsigned a=1,b=0;for(unsigned i=0;i<w;i++){a=(a+out[i])%65521;b=(b+a)%65521;}unsigned check=((unsigned)p[n-4]<<24)|((unsigned)p[n-3]<<16)|((unsigned)p[n-2]<<8)|p[n-1];if(((b<<16)|a)!=check)return 0;*size=w;return 1;}
static unsigned pdf_glyph(unsigned c){switch(c){case 0xe1:return 160;case 0xe9:return 130;case 0xed:return 161;case 0xf3:return 162;case 0xfa:return 163;case 0xf1:return 164;case 0xd1:return 165;case 0xfc:return 129;case 0xdc:return 154;case 0xe7:return 135;case 0xe0:return 133;case 0xe8:return 138;case 0xf6:return 148;case 0xe4:return 132;case 0xc9:return 144;case 0xc1:return 'A';case 0xcd:return 'I';case 0xd3:return 'O';case 0xda:return 'U';case 0xbf:return 168;case 0xa1:return 173;case 0x96:case 0x97:return '-';case 0x91:case 0x92:return '\'';case 0x93:case 0x94:return '"';default:return c>=32&&c<127?c:c==10?10:c==9||c==13?' ':'?';}}
static void pdf_put(unsigned c){if(pdf_len+1>=PDF_TEXT){pdf_warn=1;return;}pdf_text[pdf_len++]=c;pdf_text[pdf_len]=0;}
static void pdf_break(void){if(pdf_len&&pdf_text[pdf_len-1]!='\n')pdf_put('\n');}
static int pdf_hex(unsigned c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;}
/* Supported filter chains: ASCII85/ASCIIHex, optionally followed by Flate.
 * Scratch space is independent of the content and font/image output buffers. */
static uint8_t pdf_filter_scratch[PDF_STREAM],pdf_page_content[PDF_STREAM];
static int pdf_ascii_decode(const uint8_t *p,unsigned n,uint8_t *out,unsigned cap,unsigned *size,int mode){
    unsigned w=0,group=0,v=0,i=0;int ended=0;
    for(;i<n;i++){
        unsigned c=p[i];if(pdf_ws(c))continue;
        if(mode==2){
            if(c=='>'){ended=1;i++;break;}int h=pdf_hex(c);if(h<0)return 0;
            if(!group){v=(unsigned)h;group=1;}else{if(w==cap)return 0;out[w++]=(uint8_t)((v<<4)|h);group=0;}
        }else{
            if(c=='~'){if(i+1>=n||p[i+1]!='>')return 0;i+=2;ended=1;break;}
            if(c=='z'){if(group||cap-w<4)return 0;for(unsigned j=0;j<4;j++)out[w++]=0;continue;}
            if(c<'!'||c>'u')return 0;unsigned d=c-'!';if(v>(0xffffffffu-d)/85u)return 0;v=v*85u+d;
            if(++group==5){if(cap-w<4)return 0;for(unsigned j=0;j<4;j++)out[w++]=(uint8_t)(v>>(24-8*j));v=group=0;}
        }
    }
    if(!ended)return 0;for(;i<n;i++)if(!pdf_ws(p[i]))return 0;
    if(mode==2&&group){if(w==cap)return 0;out[w++]=(uint8_t)(v<<4);}
    if(mode==3&&group){if(group==1||cap-w<group-1)return 0;for(unsigned j=group;j<5;j++){if(v>(0xffffffffu-84u)/85u)return 0;v=v*85u+84u;}for(unsigned j=0;j<group-1;j++)out[w++]=(uint8_t)(v>>(24-8*j));}
    *size=w;return 1;
}
static int pdf_filter(pdf_scan s,pdf_tok t){
    if(pdf_eq(s,t,"/FlateDecode")||pdf_eq(s,t,"/Fl"))return 1;
    if(pdf_eq(s,t,"/ASCIIHexDecode")||pdf_eq(s,t,"/AHx"))return 2;
    if(pdf_eq(s,t,"/ASCII85Decode")||pdf_eq(s,t,"/A85"))return 3;
    return 0;
}
static int pdf_stream_data(unsigned id,uint8_t *buf,unsigned cap,const uint8_t **out,unsigned *size){
    pdf_scan s,q,r;pdf_tok t;unsigned len,ref,nf=0;int f[2]={0,0};
    if(!pdf_obj(id,&s)||pdf_dict(s,"/Length",&q))return 0;r=q;
    if(pdf_ref(&r,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&q,&len))return 0;
    int filter=pdf_dict(s,"/Filter",&q);
    if(!filter){if(!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"[")){
        for(;;){if(!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"]"))break;if(nf==2||!(f[nf]=pdf_filter(q,t)))return 0;nf++;}if(!nf)return 0;
    }else{if(!(f[0]=pdf_filter(q,t)))return 0;nf=1;}}else if(filter!=-1)return 0;
    if(nf==2&&(f[0]==1||f[1]!=1))return 0;
    int dp=pdf_dict(s,"/DecodeParms",&q);
    if(dp!=-1){if(dp||!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"[")){for(unsigned j=0;j<nf;j++)if(!pdf_next(&q,&t)||!pdf_eq(q,t,"null"))return 0;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))return 0;}else if(!pdf_eq(q,t,"null"))return 0;}
    if(!pdf_value(&s,0)||!pdf_next(&s,&t)||!pdf_eq(s,t,"stream"))return 0;
    if(s.i<s.n&&s.p[s.i]=='\r'){s.i++;if(s.i>=s.n||s.p[s.i]!='\n')return 0;s.i++;}else if(s.i<s.n&&s.p[s.i]=='\n')s.i++;else return 0;
    if(len>s.n-s.i||len>PDF_STREAM)return 0;q=s;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream"))return 0;
    const uint8_t *data=s.p+s.i;
    for(unsigned j=0;j<nf;j++){unsigned z;uint8_t *dst=j+1<nf?pdf_filter_scratch:buf;unsigned max=j+1<nf?PDF_STREAM:cap;
        if(f[j]==1){if(!pdf_inflate(data,len,dst,max,&z))return 0;}else if(!pdf_ascii_decode(data,len,dst,max,&z,f[j]))return 0;data=dst;len=z;}
    *out=data;*size=len;return 1;
}
#include "mios_pdf_security.h"
#include "mios_pdf_xref.h"
/* ToUnicode CMap subset: 1/2-byte source codes, UTF-16BE destinations.
 * The stream buffer is separate from page contents. Never execute PostScript. */
#define PDF_MAPBUF (256u*1024u)
#define PDF_MAPSIZE 65792u
static uint8_t pdf_mapbuf[PDF_MAPBUF],pdf_maplen[PDF_MAPSIZE],pdf_mapval[PDF_MAPSIZE][8];
static struct {unsigned lo,hi,w;} pdf_ranges[32];
static unsigned pdf_nranges,pdf_mapped,pdf_font_mode,pdf_font_id,pdf_font_simple;
/* Per-page observations of codes actually consumed by the text interpreter. */
typedef struct {unsigned used,mapped,fallback,missing,unsupported,invalid,first_code,first_width,first_unicode,first_kind;} pdf_font_usage;
static pdf_font_usage pdf_usage[PDF_OBJS];
static uint32_t pdf_mapbad[PDF_MAPSIZE]; /* first unrepresentable Unicode + 1 */
static void pdf_usage_reset(void){for(unsigned i=0;i<PDF_OBJS;i++)pdf_usage[i]=(pdf_font_usage){0};}
static pdf_font_usage *pdf_usage_current(void){return &pdf_usage[pdf_font_id<PDF_OBJS?pdf_font_id:0];}
static void pdf_usage_bad(unsigned code,unsigned width,unsigned kind,unsigned unicode){
    pdf_font_usage *u=pdf_usage_current();
    if(kind==1)u->missing++;else if(kind==2)u->unsupported++;else u->invalid++;
    if(!u->first_kind){u->first_kind=kind;u->first_code=code;u->first_width=width;u->first_unicode=unicode;}
}
static pdf_scan pdf_fonts;
static int pdf_have_fonts;
static unsigned pdf_unicode_seq(unsigned u,uint8_t *out){
    switch(u){
    case 0xa0:out[0]=32;return 1;
    case 0xa1:out[0]=173;return 1;
    case 0xa2:out[0]=155;return 1;
    case 0xa3:out[0]=156;return 1;
    case 0xa5:out[0]=157;return 1;
    case 0xaa:out[0]=166;return 1;
    case 0xab:out[0]=174;return 1;
    case 0xac:out[0]=170;return 1;
    case 0xad:out[0]=45;return 1;
    case 0xb0:out[0]=248;return 1;
    case 0xb1:out[0]=241;return 1;
    case 0xb2:out[0]=253;return 1;
    case 0xb5:out[0]=230;return 1;
    case 0xb7:out[0]=250;return 1;
    case 0xba:out[0]=167;return 1;
    case 0xbb:out[0]=175;return 1;
    case 0xbc:out[0]=172;return 1;
    case 0xbd:out[0]=171;return 1;
    case 0xbf:out[0]=168;return 1;
    case 0xc0:out[0]=65;return 1;
    case 0xc1:out[0]=65;return 1;
    case 0xc2:out[0]=65;return 1;
    case 0xc3:out[0]=65;return 1;
    case 0xc4:out[0]=142;return 1;
    case 0xc5:out[0]=143;return 1;
    case 0xc6:out[0]=146;return 1;
    case 0xc7:out[0]=128;return 1;
    case 0xc8:out[0]=69;return 1;
    case 0xc9:out[0]=144;return 1;
    case 0xca:out[0]=69;return 1;
    case 0xcb:out[0]=69;return 1;
    case 0xcc:out[0]=73;return 1;
    case 0xcd:out[0]=73;return 1;
    case 0xce:out[0]=73;return 1;
    case 0xcf:out[0]=73;return 1;
    case 0xd1:out[0]=165;return 1;
    case 0xd2:out[0]=79;return 1;
    case 0xd3:out[0]=79;return 1;
    case 0xd4:out[0]=79;return 1;
    case 0xd5:out[0]=79;return 1;
    case 0xd6:out[0]=153;return 1;
    case 0xd9:out[0]=85;return 1;
    case 0xda:out[0]=85;return 1;
    case 0xdb:out[0]=85;return 1;
    case 0xdc:out[0]=154;return 1;
    case 0xdd:out[0]=89;return 1;
    case 0xdf:out[0]=225;return 1;
    case 0xe0:out[0]=133;return 1;
    case 0xe1:out[0]=160;return 1;
    case 0xe2:out[0]=131;return 1;
    case 0xe3:out[0]=97;return 1;
    case 0xe4:out[0]=132;return 1;
    case 0xe5:out[0]=134;return 1;
    case 0xe6:out[0]=145;return 1;
    case 0xe7:out[0]=135;return 1;
    case 0xe8:out[0]=138;return 1;
    case 0xe9:out[0]=130;return 1;
    case 0xea:out[0]=136;return 1;
    case 0xeb:out[0]=137;return 1;
    case 0xec:out[0]=141;return 1;
    case 0xed:out[0]=161;return 1;
    case 0xee:out[0]=140;return 1;
    case 0xef:out[0]=139;return 1;
    case 0xf1:out[0]=164;return 1;
    case 0xf2:out[0]=149;return 1;
    case 0xf3:out[0]=162;return 1;
    case 0xf4:out[0]=147;return 1;
    case 0xf5:out[0]=111;return 1;
    case 0xf6:out[0]=148;return 1;
    case 0xf7:out[0]=246;return 1;
    case 0xf9:out[0]=151;return 1;
    case 0xfa:out[0]=163;return 1;
    case 0xfb:out[0]=150;return 1;
    case 0xfc:out[0]=129;return 1;
    case 0xfd:out[0]=121;return 1;
    case 0xff:out[0]=152;return 1;
    case 0x100:out[0]=65;return 1;
    case 0x101:out[0]=97;return 1;
    case 0x102:out[0]=65;return 1;
    case 0x103:out[0]=97;return 1;
    case 0x104:out[0]=65;return 1;
    case 0x105:out[0]=97;return 1;
    case 0x106:out[0]=67;return 1;
    case 0x107:out[0]=99;return 1;
    case 0x108:out[0]=67;return 1;
    case 0x109:out[0]=99;return 1;
    case 0x10a:out[0]=67;return 1;
    case 0x10b:out[0]=99;return 1;
    case 0x10c:out[0]=67;return 1;
    case 0x10d:out[0]=99;return 1;
    case 0x10e:out[0]=68;return 1;
    case 0x10f:out[0]=100;return 1;
    case 0x112:out[0]=69;return 1;
    case 0x113:out[0]=101;return 1;
    case 0x114:out[0]=69;return 1;
    case 0x115:out[0]=101;return 1;
    case 0x116:out[0]=69;return 1;
    case 0x117:out[0]=101;return 1;
    case 0x118:out[0]=69;return 1;
    case 0x119:out[0]=101;return 1;
    case 0x11a:out[0]=69;return 1;
    case 0x11b:out[0]=101;return 1;
    case 0x11c:out[0]=71;return 1;
    case 0x11d:out[0]=103;return 1;
    case 0x11e:out[0]=71;return 1;
    case 0x11f:out[0]=103;return 1;
    case 0x120:out[0]=71;return 1;
    case 0x121:out[0]=103;return 1;
    case 0x122:out[0]=71;return 1;
    case 0x123:out[0]=103;return 1;
    case 0x124:out[0]=72;return 1;
    case 0x125:out[0]=104;return 1;
    case 0x128:out[0]=73;return 1;
    case 0x129:out[0]=105;return 1;
    case 0x12a:out[0]=73;return 1;
    case 0x12b:out[0]=105;return 1;
    case 0x12c:out[0]=73;return 1;
    case 0x12d:out[0]=105;return 1;
    case 0x12e:out[0]=73;return 1;
    case 0x12f:out[0]=105;return 1;
    case 0x130:out[0]=73;return 1;
    case 0x134:out[0]=74;return 1;
    case 0x135:out[0]=106;return 1;
    case 0x136:out[0]=75;return 1;
    case 0x137:out[0]=107;return 1;
    case 0x139:out[0]=76;return 1;
    case 0x13a:out[0]=108;return 1;
    case 0x13b:out[0]=76;return 1;
    case 0x13c:out[0]=108;return 1;
    case 0x13d:out[0]=76;return 1;
    case 0x13e:out[0]=108;return 1;
    case 0x143:out[0]=78;return 1;
    case 0x144:out[0]=110;return 1;
    case 0x145:out[0]=78;return 1;
    case 0x146:out[0]=110;return 1;
    case 0x147:out[0]=78;return 1;
    case 0x148:out[0]=110;return 1;
    case 0x14c:out[0]=79;return 1;
    case 0x14d:out[0]=111;return 1;
    case 0x14e:out[0]=79;return 1;
    case 0x14f:out[0]=111;return 1;
    case 0x150:out[0]=79;return 1;
    case 0x151:out[0]=111;return 1;
    case 0x152:out[0]=79;out[1]=69;return 2;
    case 0x153:out[0]=111;out[1]=101;return 2;
    case 0x154:out[0]=82;return 1;
    case 0x155:out[0]=114;return 1;
    case 0x156:out[0]=82;return 1;
    case 0x157:out[0]=114;return 1;
    case 0x158:out[0]=82;return 1;
    case 0x159:out[0]=114;return 1;
    case 0x15a:out[0]=83;return 1;
    case 0x15b:out[0]=115;return 1;
    case 0x15c:out[0]=83;return 1;
    case 0x15d:out[0]=115;return 1;
    case 0x15e:out[0]=83;return 1;
    case 0x15f:out[0]=115;return 1;
    case 0x160:out[0]=83;return 1;
    case 0x161:out[0]=115;return 1;
    case 0x162:out[0]=84;return 1;
    case 0x163:out[0]=116;return 1;
    case 0x164:out[0]=84;return 1;
    case 0x165:out[0]=116;return 1;
    case 0x168:out[0]=85;return 1;
    case 0x169:out[0]=117;return 1;
    case 0x16a:out[0]=85;return 1;
    case 0x16b:out[0]=117;return 1;
    case 0x16c:out[0]=85;return 1;
    case 0x16d:out[0]=117;return 1;
    case 0x16e:out[0]=85;return 1;
    case 0x16f:out[0]=117;return 1;
    case 0x170:out[0]=85;return 1;
    case 0x171:out[0]=117;return 1;
    case 0x172:out[0]=85;return 1;
    case 0x173:out[0]=117;return 1;
    case 0x174:out[0]=87;return 1;
    case 0x175:out[0]=119;return 1;
    case 0x176:out[0]=89;return 1;
    case 0x177:out[0]=121;return 1;
    case 0x178:out[0]=89;return 1;
    case 0x179:out[0]=90;return 1;
    case 0x17a:out[0]=122;return 1;
    case 0x17b:out[0]=90;return 1;
    case 0x17c:out[0]=122;return 1;
    case 0x17d:out[0]=90;return 1;
    case 0x17e:out[0]=122;return 1;
    case 0x192:out[0]=159;return 1;
    case 0x1a0:out[0]=79;return 1;
    case 0x1a1:out[0]=111;return 1;
    case 0x1af:out[0]=85;return 1;
    case 0x1b0:out[0]=117;return 1;
    case 0x1cd:out[0]=65;return 1;
    case 0x1ce:out[0]=97;return 1;
    case 0x1cf:out[0]=73;return 1;
    case 0x1d0:out[0]=105;return 1;
    case 0x1d1:out[0]=79;return 1;
    case 0x1d2:out[0]=111;return 1;
    case 0x1d3:out[0]=85;return 1;
    case 0x1d4:out[0]=117;return 1;
    case 0x1d5:out[0]=85;return 1;
    case 0x1d6:out[0]=117;return 1;
    case 0x1d7:out[0]=85;return 1;
    case 0x1d8:out[0]=117;return 1;
    case 0x1d9:out[0]=85;return 1;
    case 0x1da:out[0]=117;return 1;
    case 0x1db:out[0]=85;return 1;
    case 0x1dc:out[0]=117;return 1;
    case 0x1de:out[0]=65;return 1;
    case 0x1df:out[0]=97;return 1;
    case 0x1e0:out[0]=65;return 1;
    case 0x1e1:out[0]=97;return 1;
    case 0x1e6:out[0]=71;return 1;
    case 0x1e7:out[0]=103;return 1;
    case 0x1e8:out[0]=75;return 1;
    case 0x1e9:out[0]=107;return 1;
    case 0x1ea:out[0]=79;return 1;
    case 0x1eb:out[0]=111;return 1;
    case 0x1ec:out[0]=79;return 1;
    case 0x1ed:out[0]=111;return 1;
    case 0x1f0:out[0]=106;return 1;
    case 0x1f4:out[0]=71;return 1;
    case 0x1f5:out[0]=103;return 1;
    case 0x1f8:out[0]=78;return 1;
    case 0x1f9:out[0]=110;return 1;
    case 0x1fa:out[0]=65;return 1;
    case 0x1fb:out[0]=97;return 1;
    case 0x200:out[0]=65;return 1;
    case 0x201:out[0]=97;return 1;
    case 0x202:out[0]=65;return 1;
    case 0x203:out[0]=97;return 1;
    case 0x204:out[0]=69;return 1;
    case 0x205:out[0]=101;return 1;
    case 0x206:out[0]=69;return 1;
    case 0x207:out[0]=101;return 1;
    case 0x208:out[0]=73;return 1;
    case 0x209:out[0]=105;return 1;
    case 0x20a:out[0]=73;return 1;
    case 0x20b:out[0]=105;return 1;
    case 0x20c:out[0]=79;return 1;
    case 0x20d:out[0]=111;return 1;
    case 0x20e:out[0]=79;return 1;
    case 0x20f:out[0]=111;return 1;
    case 0x210:out[0]=82;return 1;
    case 0x211:out[0]=114;return 1;
    case 0x212:out[0]=82;return 1;
    case 0x213:out[0]=114;return 1;
    case 0x214:out[0]=85;return 1;
    case 0x215:out[0]=117;return 1;
    case 0x216:out[0]=85;return 1;
    case 0x217:out[0]=117;return 1;
    case 0x218:out[0]=83;return 1;
    case 0x219:out[0]=115;return 1;
    case 0x21a:out[0]=84;return 1;
    case 0x21b:out[0]=116;return 1;
    case 0x21e:out[0]=72;return 1;
    case 0x21f:out[0]=104;return 1;
    case 0x226:out[0]=65;return 1;
    case 0x227:out[0]=97;return 1;
    case 0x228:out[0]=69;return 1;
    case 0x229:out[0]=101;return 1;
    case 0x22a:out[0]=79;return 1;
    case 0x22b:out[0]=111;return 1;
    case 0x22c:out[0]=79;return 1;
    case 0x22d:out[0]=111;return 1;
    case 0x22e:out[0]=79;return 1;
    case 0x22f:out[0]=111;return 1;
    case 0x230:out[0]=79;return 1;
    case 0x231:out[0]=111;return 1;
    case 0x232:out[0]=89;return 1;
    case 0x233:out[0]=121;return 1;
    case 0x393:out[0]=226;return 1;
    case 0x398:out[0]=233;return 1;
    case 0x3a3:out[0]=228;return 1;
    case 0x3a6:out[0]=232;return 1;
    case 0x3a9:out[0]=234;return 1;
    case 0x3b1:out[0]=224;return 1;
    case 0x3b4:out[0]=235;return 1;
    case 0x3b5:out[0]=238;return 1;
    case 0x3c0:out[0]=227;return 1;
    case 0x3c3:out[0]=229;return 1;
    case 0x3c4:out[0]=231;return 1;
    case 0x3c6:out[0]=237;return 1;
    case 0x2010:out[0]=45;return 1;
    case 0x2011:out[0]=45;return 1;
    case 0x2012:out[0]=45;return 1;
    case 0x2013:out[0]=45;return 1;
    case 0x2014:out[0]=45;return 1;
    case 0x2018:out[0]=39;return 1;
    case 0x2019:out[0]=39;return 1;
    case 0x201a:out[0]=39;return 1;
    case 0x201c:out[0]=34;return 1;
    case 0x201d:out[0]=34;return 1;
    case 0x201e:out[0]=34;return 1;
    case 0x2022:out[0]=249;return 1;
    case 0x2026:out[0]=46;out[1]=46;out[2]=46;return 3;
    case 0x2039:out[0]=60;return 1;
    case 0x203a:out[0]=62;return 1;
    case 0x207f:out[0]=252;return 1;
    case 0x20a7:out[0]=158;return 1;
    case 0x20ac:out[0]=69;out[1]=85;out[2]=82;return 3;
    case 0x2122:out[0]=84;out[1]=77;return 2;
    case 0x2212:out[0]=45;return 1;
    case 0x2219:out[0]=249;return 1;
    case 0x221a:out[0]=251;return 1;
    case 0x221e:out[0]=236;return 1;
    case 0x2229:out[0]=239;return 1;
    case 0x2248:out[0]=247;return 1;
    case 0x2261:out[0]=240;return 1;
    case 0x2264:out[0]=243;return 1;
    case 0x2265:out[0]=242;return 1;
    case 0x2310:out[0]=169;return 1;
    case 0x2320:out[0]=244;return 1;
    case 0x2321:out[0]=245;return 1;
    case 0x2500:out[0]=196;return 1;
    case 0x2502:out[0]=179;return 1;
    case 0x250c:out[0]=218;return 1;
    case 0x2510:out[0]=191;return 1;
    case 0x2514:out[0]=192;return 1;
    case 0x2518:out[0]=217;return 1;
    case 0x251c:out[0]=195;return 1;
    case 0x2524:out[0]=180;return 1;
    case 0x252c:out[0]=194;return 1;
    case 0x2534:out[0]=193;return 1;
    case 0x253c:out[0]=197;return 1;
    case 0x2550:out[0]=205;return 1;
    case 0x2551:out[0]=186;return 1;
    case 0x2552:out[0]=213;return 1;
    case 0x2553:out[0]=214;return 1;
    case 0x2554:out[0]=201;return 1;
    case 0x2555:out[0]=184;return 1;
    case 0x2556:out[0]=183;return 1;
    case 0x2557:out[0]=187;return 1;
    case 0x2558:out[0]=212;return 1;
    case 0x2559:out[0]=211;return 1;
    case 0x255a:out[0]=200;return 1;
    case 0x255b:out[0]=190;return 1;
    case 0x255c:out[0]=189;return 1;
    case 0x255d:out[0]=188;return 1;
    case 0x255e:out[0]=198;return 1;
    case 0x255f:out[0]=199;return 1;
    case 0x2560:out[0]=204;return 1;
    case 0x2561:out[0]=181;return 1;
    case 0x2562:out[0]=182;return 1;
    case 0x2563:out[0]=185;return 1;
    case 0x2564:out[0]=209;return 1;
    case 0x2565:out[0]=210;return 1;
    case 0x2566:out[0]=203;return 1;
    case 0x2567:out[0]=207;return 1;
    case 0x2568:out[0]=208;return 1;
    case 0x2569:out[0]=202;return 1;
    case 0x256a:out[0]=216;return 1;
    case 0x256b:out[0]=215;return 1;
    case 0x256c:out[0]=206;return 1;
    case 0x2580:out[0]=223;return 1;
    case 0x2584:out[0]=220;return 1;
    case 0x2588:out[0]=219;return 1;
    case 0x258c:out[0]=221;return 1;
    case 0x2590:out[0]=222;return 1;
    case 0x2591:out[0]=176;return 1;
    case 0x2592:out[0]=177;return 1;
    case 0x2593:out[0]=178;return 1;
    case 0x25a0:out[0]=254;return 1;
    case 0xfb00:out[0]=102;out[1]=102;return 2;
    case 0xfb01:out[0]=102;out[1]=105;return 2;
    case 0xfb02:out[0]=102;out[1]=108;return 2;
    case 0xfb03:out[0]=102;out[1]=102;out[2]=105;return 3;
    case 0xfb04:out[0]=102;out[1]=102;out[2]=108;return 3;
    case 0xfb05:out[0]=115;out[1]=116;return 2;
    case 0xfb06:out[0]=115;out[1]=116;return 2;
    default:if(u>=32&&u<127){out[0]=(uint8_t)u;return 1;}return 0;
    }
}
static int pdf_hexbytes(pdf_scan s,pdf_tok t,uint8_t *out,unsigned cap,unsigned *n){
    if(t.b<t.a+2||s.p[t.a]!='<'||s.p[t.b-1]!='>'||s.p[t.a+1]=='<')return 0;
    unsigned w=0;int hi=-1;for(unsigned i=t.a+1;i<t.b-1;i++){if(pdf_ws(s.p[i]))continue;int h=pdf_hex(s.p[i]);if(h<0)return 0;if(hi<0)hi=h;else{if(w==cap)return 0;out[w++]=(hi<<4)|h;hi=-1;}}
    if(hi>=0||!w)return 0;*n=w;return 1;
}
static int pdf_csource(pdf_scan *s,unsigned *code,unsigned *w){pdf_tok t;uint8_t b[2];if(!pdf_next(s,&t)||!pdf_hexbytes(*s,t,b,2,w))return 0;*code=*w==1?b[0]:((unsigned)b[0]<<8)|b[1];return 1;}
static unsigned pdf_mapindex(unsigned code,unsigned w){return w==1?65536u+code:code;}
static int pdf_cdest(pdf_scan *s,uint8_t *b,unsigned *n){pdf_tok t;return pdf_next(s,&t)&&pdf_hexbytes(*s,t,b,16,n)&&!(*n&1);}
static int pdf_mapadd(unsigned code,unsigned w,const uint8_t *b,unsigned n){
    unsigned k=pdf_mapindex(code,w),j=0;if(k>=PDF_MAPSIZE||!n||(n&1)||n>16)return 0;pdf_mapbad[k]=0;
    for(unsigned i=0;i<n;i+=2){unsigned u=((unsigned)b[i]<<8)|b[i+1];if(u>=0xd800&&u<=0xdbff&&i+3<n){unsigned lo=((unsigned)b[i+2]<<8)|b[i+3];if(lo>=0xdc00&&lo<=0xdfff){u=0x10000+((u-0xd800)<<10)+(lo-0xdc00);i+=2;}}uint8_t tmp[3];unsigned z=pdf_unicode_seq(u,tmp);if(!z){tmp[0]='?';z=1;if(!pdf_mapbad[k])pdf_mapbad[k]=u+1;}if(z>8-j)return 0;for(unsigned m=0;m<z;m++)pdf_mapval[k][j++]=tmp[m];}
    if(!pdf_maplen[k])pdf_mapped++;pdf_maplen[k]=j;return 1;
}
static unsigned pdf_diag_cmap_at,pdf_diag_cmap_line;
static int pdf_cmap(const uint8_t *p,unsigned n){
    pdf_scan s={p,n,0};pdf_tok t,last={0,0};unsigned count,operations=0;
    pdf_diag_cmap_at=pdf_diag_cmap_line=0;pdf_nranges=pdf_mapped=0;for(unsigned i=0;i<PDF_MAPSIZE;i++){pdf_maplen[i]=0;pdf_mapbad[i]=0;}
    if(n>PDF_MAPBUF)do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
    while(pdf_next(&s,&t)){
        int mode=pdf_eq(s,t,"begincodespacerange")?1:pdf_eq(s,t,"beginbfchar")?2:pdf_eq(s,t,"beginbfrange")?3:0;
        if(pdf_eq(s,t,"usecmap"))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
        if(mode){if(!pdf_uint(s,last,&count)||count>4096)do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
            for(unsigned i=0;i<count;i++){
                unsigned a,b,w,v;uint8_t d[16];unsigned dn;
                if(!pdf_csource(&s,&a,&w))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
                if(mode==2){if(++operations>32768)do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);if(!pdf_cdest(&s,d,&dn)||!pdf_mapadd(a,w,d,dn))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);continue;}
                if(!pdf_csource(&s,&b,&v)||v!=w||b<a)do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
                if(mode==1){if(pdf_nranges==32)do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);pdf_ranges[pdf_nranges].lo=a;pdf_ranges[pdf_nranges].hi=b;pdf_ranges[pdf_nranges++].w=w;continue;}
                if(b-a>=4096||operations>32768-(b-a+1))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);operations+=b-a+1;
                pdf_scan q=s;pdf_tok z;if(!pdf_next(&q,&z))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
                if(pdf_eq(q,z,"[")){s=q;for(unsigned c=a;c<=b;c++){if(!pdf_cdest(&s,d,&dn)||!pdf_mapadd(c,w,d,dn))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);}if(!pdf_next(&s,&z)||!pdf_eq(s,z,"]"))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);}
                else {if(!pdf_cdest(&s,d,&dn))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);for(unsigned c=a;c<=b;c++){if(!pdf_mapadd(c,w,d,dn))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);if(c!=b){unsigned j=dn;while(j){--j;if(++d[j])break;}if(!j&&!d[0])do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);}}}
                if(pdf_mapped>16384)do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
            }
            const char *end=mode==1?"endcodespacerange":mode==2?"endbfchar":"endbfrange";
            if(!pdf_next(&s,&t)||!pdf_eq(s,t,end))do{pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}while(0);
        }last=t;
    }
    if(!(pdf_mapped&&pdf_nranges&&s.i==n)){pdf_diag_cmap_at=s.i;pdf_diag_cmap_line=__LINE__;return 0;}return 1;
}
static int pdf_deref_dict(pdf_scan *s){pdf_scan q=*s;unsigned id;pdf_tok t;if(pdf_ref(&q,&id)){if(!pdf_obj(id,s))return 0;}q=*s;return pdf_next(&q,&t)&&pdf_eq(q,t,"<<");}
/* Glyph advances in thousandths of an em, from the PDF font dictionary.
 * Missing metrics remain unknown; do not treat a Unicode ligature as two glyphs. */
static uint16_t pdf_widths[65536];
static unsigned pdf_width_default,pdf_metric_sum,pdf_metric_known,pdf_metric_glyphs;
static int pdf_decimal(pdf_scan s,pdf_tok t,int *out);
static void pdf_width_reset(void){for(unsigned i=0;i<65536;i++)pdf_widths[i]=65535;pdf_width_default=65535;}
static int pdf_array(pdf_scan *s){pdf_scan q=*s;unsigned id;pdf_tok t;if(pdf_ref(&q,&id)&&!pdf_obj(id,s))return 0;return pdf_next(s,&t)&&pdf_eq(*s,t,"[");}
static int pdf_width_num(pdf_scan s,pdf_tok t,unsigned *w){int v;if(!pdf_decimal(s,t,&v)||v<0||v>10000000)return 0;*w=(unsigned)(v+500)/1000;return 1;}
static void pdf_font_widths(pdf_scan f){
    pdf_scan q,r;pdf_tok t;unsigned first,w;
    if(!pdf_dict(f,"/Subtype",&q)&&pdf_next(&q,&t)&&pdf_eq(q,t,"/Type0")){
        /* CID widths are usable only when the character code is the CID. */
        if(pdf_dict(f,"/Encoding",&q)||!pdf_next(&q,&t)||!pdf_eq(q,t,"/Identity-H"))return;
        if(pdf_dict(f,"/DescendantFonts",&q)||!pdf_array(&q)||!pdf_deref_dict(&q))return;
        pdf_width_default=1000;
        if(!pdf_dict(q,"/DW",&r)){if(!pdf_next(&r,&t)||!pdf_width_num(r,t,&w)){pdf_width_reset();return;}pdf_width_default=w;}
        int rc=pdf_dict(q,"/W",&r);if(rc==-1)return;
        if(rc||!pdf_array(&r)){pdf_width_reset();return;}
        unsigned count=0;
        while(pdf_next(&r,&t)){
            if(pdf_eq(r,t,"]"))return;
            if(!pdf_uint(r,t,&first)||first>=65536||!pdf_next(&r,&t))break;
            if(pdf_eq(r,t,"[")){
                for(;;){if(!pdf_next(&r,&t))goto invalid_width;if(pdf_eq(r,t,"]"))break;
                    if(first>=65536||++count>65536||!pdf_width_num(r,t,&w))goto invalid_width;pdf_widths[first++]=(uint16_t)w;}
            }else{unsigned last;if(!pdf_uint(r,t,&last)||last<first||last>=65536||last-first+1>65536-count||!pdf_next(&r,&t)||!pdf_width_num(r,t,&w))break;count+=last-first+1;for(unsigned i=first;i<=last;i++)pdf_widths[i]=(uint16_t)w;}
        }
        invalid_width:pdf_width_reset();return;
    }
    if(!pdf_dict(f,"/FirstChar",&q)&&pdf_getnum(&q,&first)&&first<256&&!pdf_dict(f,"/Widths",&r)&&pdf_array(&r)){
        while(pdf_next(&r,&t)){if(pdf_eq(r,t,"]"))return;if(first>=256||!pdf_width_num(r,t,&w))break;pdf_widths[first++]=(uint16_t)w;}
        pdf_width_reset();
    }
}
static void pdf_metric(unsigned code){unsigned w=pdf_widths[code];if(w==65535)w=pdf_width_default;pdf_metric_glyphs++;if(w==65535){pdf_metric_known=0;return;}if(w>10000||pdf_metric_sum>100000000-w){pdf_metric_known=0;return;}pdf_metric_sum+=w;}
#include "mios_pdf_encoding.h"
#include "mios_pdf_tt.h"
static void pdf_page_fonts(pdf_scan page){
    pt_reset();
    pdf_have_fonts=0;pdf_font_mode=0;pdf_font_id=0;pdf_font_simple=0;pdf_width_reset();
    for(unsigned depth=0;depth<25;depth++){pdf_scan q,r;unsigned id;int rc=pdf_dict(page,"/Resources",&q);if(!rc){if(pdf_deref_dict(&q)&&!pdf_dict(q,"/Font",&r)&&pdf_deref_dict(&r)){pdf_fonts=r;pdf_have_fonts=1;}return;}if(rc!=-1||pdf_dict(page,"/Parent",&q)||!pdf_ref(&q,&id)||!pdf_obj(id,&page))return;}
}
#include "mios_pdf_encoding.h"
static uint8_t pdf_simple_len[256],pdf_simple_val[256][8];
static unsigned pdf_name_unicode(const char *s,unsigned len,uint32_t *u){
    if(!len)return 0;
    /* Adobe glyph-name convention: uniXXXX or uXXXX[X[X]]. */
    if(len>=7&&s[0]=='u'&&s[1]=='n'&&s[2]=='i'&&(len-3)%4==0&&(len-3)/4<=3){
        for(unsigned i=0;i<(len-3)/4;i++){unsigned v=0;for(unsigned j=0;j<4;j++){int h=pdf_hex(s[3+4*i+j]);if(h<0)return 0;v=(v<<4)|h;}if(v>=0xd800&&v<=0xdfff)return 0;u[i]=v;}return (len-3)/4;
    }
    if(len>=5&&len<=7&&s[0]=='u'){unsigned v=0;for(unsigned i=1;i<len;i++){int h=pdf_hex(s[i]);if(h<0)return 0;v=(v<<4)|h;}if(v>0x10ffff||(v>=0xd800&&v<=0xdfff))return 0;u[0]=v;return 1;}
    unsigned lo=0,hi=sizeof(pdf_gnames)/sizeof(pdf_gnames[0]);
    while(lo<hi){unsigned mid=(lo+hi)/2,i=0;const char *name=pdf_gnames[mid].name;while(i<len&&name[i]&&s[i]==name[i])i++;int cmp=(i<len?(unsigned char)s[i]:0)-(unsigned char)name[i];if(cmp<0)hi=mid;else if(cmp>0)lo=mid+1;else{unsigned n=0;while(n<3&&pdf_gnames[mid].u[n]){u[n]=pdf_gnames[mid].u[n];n++;}return n;}}
    return 0;
}
static unsigned pdf_simple_name(pdf_scan s,pdf_tok t,uint8_t *out){
    char name[96];unsigned n=0,w=0;if(s.p[t.a]!='/'||t.b-t.a>=sizeof(name))return 0;
    for(unsigned i=t.a+1;i<t.b;i++){unsigned c=s.p[i];if(c=='#'){if(i+2>=t.b)return 0;int a=pdf_hex(s.p[i+1]),b=pdf_hex(s.p[i+2]);if(a<0||b<0)return 0;c=(a<<4)|b;i+=2;}if(!c)return 0;if(c=='.')break;name[n++]=(char)c;}
    for(unsigned i=0;i<n;){unsigned j=i;while(j<n&&name[j]!='_')j++;uint32_t u[3];unsigned k=pdf_name_unicode(name+i,j-i,u);if(!k)return 0;for(unsigned h=0;h<k;h++){uint8_t b[3];unsigned z=pdf_unicode_seq(u[h],b);if(!z||z>8-w)return 0;for(unsigned a=0;a<z;a++)out[w++]=b[a];}i=j+1;}
    return w;
}
static const uint16_t *pdf_base_encoding(pdf_scan s,pdf_tok t){
    if(pdf_eq(s,t,"/WinAnsiEncoding"))return pdf_enc_WinAnsiEncoding;
    if(pdf_eq(s,t,"/MacRomanEncoding"))return pdf_enc_MacRomanEncoding;
    if(pdf_eq(s,t,"/StandardEncoding"))return pdf_enc_StandardEncoding;
    return 0;
}
static void pdf_simple_base(const uint16_t *base){
    for(unsigned i=0;i<256;i++){pdf_simple_len[i]=0;if(!base||!base[i])continue;const uint32_t *u=pdf_gnames[base[i]-1].u;unsigned w=0;for(unsigned j=0;j<3&&u[j];j++){uint8_t b[3];unsigned z=pdf_unicode_seq(u[j],b);if(!z||z>8-w){w=0;break;}for(unsigned k=0;k<z;k++)pdf_simple_val[i][w++]=b[k];}pdf_simple_len[i]=w;}
}
/* An explicit encoding dictionary overrides the base encoding by glyph name.
 * With no explicit base, leave unspecified codes unknown rather than guessing
 * the built-in encoding of an arbitrary embedded font. */
static int pdf_simple_encoding(pdf_scan f){
    pdf_scan r,q;pdf_tok t;const uint16_t *base=0;
    if(pdf_dict(f,"/Encoding",&r))return 0;
    q=r;if(pdf_next(&q,&t)&&(base=pdf_base_encoding(q,t))){pdf_simple_base(base);return 1;}
    if(!pdf_deref_dict(&r))return 0;
    int rc=pdf_dict(r,"/BaseEncoding",&q);if(!rc){if(!pdf_next(&q,&t)||(base=pdf_base_encoding(q,t))==0)return 0;}else if(rc!=-1)return 0;
    pdf_simple_base(base);
    rc=pdf_dict(r,"/Differences",&q);if(rc==-1)return base!=0;
    if(rc||!pdf_array(&q))return 0;
    unsigned code=256,steps=0;int have=0;
    while(pdf_next(&q,&t)){
        if(pdf_eq(q,t,"]"))return have||base!=0;
        if(++steps>2048)return 0;
        unsigned a;if(pdf_uint(q,t,&a)){if(a>255)return 0;code=a;continue;}
        if(q.p[t.a]!='/'||code>=256)return 0;
        pdf_simple_len[code]=pdf_simple_name(q,t,pdf_simple_val[code]);code++;have=1;
    }
    return 0;
}
static void pdf_select_font(pdf_scan s,pdf_tok name){
    char key[96];unsigned len=name.b-name.a;if(!len||len>=sizeof key||s.p[name.a]!='/'){pdf_font_mode=2;pdf_font_id=0;pdf_font_simple=0;pt_active=0;pdf_width_reset();pdf_warn=1;return;}
    for(unsigned i=0;i<len;i++)key[i]=s.p[name.a+i];key[len]=0;
    pdf_scan f,q,r;unsigned id=0,ref;pdf_tok t;const uint8_t *p;unsigned n;
    if(!pdf_have_fonts||pdf_dict(pdf_fonts,key,&f)){pdf_font_mode=0;pdf_font_id=0;pdf_font_simple=0;pt_active=0;pdf_width_reset();return;}
    q=f;if(pdf_ref(&q,&id)&&id==pdf_font_id)return;
    pdf_font_id=id;pdf_font_mode=0;pdf_font_simple=0;pt_active=0;pdf_width_reset();if(!pdf_deref_dict(&f)){pdf_font_mode=2;pdf_warn=1;return;}
    pdf_font_widths(f);pt_select(f,id);
    int composite=!pdf_dict(f,"/Subtype",&r)&&pdf_next(&r,&t)&&pdf_eq(r,t,"/Type0");
    pdf_font_simple=!composite&&pdf_simple_encoding(f);
    int rc=pdf_dict(f,"/ToUnicode",&q);
    if(!rc&&pdf_ref(&q,&ref)&&pdf_stream_data(ref,pdf_mapbuf,PDF_MAPBUF,&p,&n)&&pdf_cmap(p,n)){pdf_font_mode=1;return;}
    if(pdf_font_simple){pdf_font_mode=3;if(rc!=-1)pdf_warn=1;return;}
    if(rc!=-1||composite||pdf_dict(f,"/Encoding",&r)!=-1){pdf_font_mode=2;pdf_warn=1;return;}
}
static unsigned pdf_pending,pdf_pending_n;
static void pdf_char_begin(void){pdf_pending=pdf_pending_n=0;}
static void pdf_emit_code(unsigned code,unsigned width){
    pdf_font_usage *u=pdf_usage_current();u->used++;
    if(pt_active&&width==(pt_fonts[pt_active-1].simple?1u:2u))pt_note(code,pdf_len);else pt_capture=0;
    pdf_metric(code);
    unsigned k=pdf_mapindex(code,width);
    if(pdf_maplen[k]){
        if(pdf_mapbad[k]){pdf_usage_bad(code,width,2,pdf_mapbad[k]-1);pdf_warn=1;}else u->mapped++;
        for(unsigned i=0;i<pdf_maplen[k];i++)pdf_put(pdf_mapval[k][i]);
    }else if(width==1&&pdf_font_simple&&pdf_simple_len[code]){
        u->fallback++;for(unsigned i=0;i<pdf_simple_len[code];i++)pdf_put(pdf_simple_val[code][i]);
    }else{pdf_usage_bad(code,width,1,0);pdf_put('?');pdf_warn=1;}
}
static void pdf_char_byte(unsigned c){
    pdf_font_usage *u=pdf_usage_current();
    if(pdf_font_mode==3){u->used++;if(pt_active&&pt_fonts[pt_active-1].simple)pt_note(c,pdf_len);pdf_metric(c);unsigned n=pdf_simple_len[c];if(!n){pdf_usage_bad(c,1,1,0);pdf_warn=1;pdf_put('?');}else{u->fallback++;for(unsigned i=0;i<n;i++)pdf_put(pdf_simple_val[c][i]);}return;}
    if(pdf_font_mode==0){u->used++;pdf_metric(c);unsigned v=pdf_glyph(c);if(v=='?'&&c!='?')pdf_usage_bad(c,1,1,0);else u->fallback++;pdf_put(v);return;}
    if(pdf_font_mode==2){u->used++;pdf_usage_bad(c,1,3,0);pdf_metric_known=0;pdf_warn=1;pdf_put('?');return;}
    /* Simple PDF fonts consume exactly one byte. A declared simple encoding
     * is a fallback only when ToUnicode has no entry, never overrides one. */
    if(pdf_font_simple){pdf_emit_code(c,1);return;}
    pdf_pending=(pdf_pending<<8)|c;pdf_pending_n++;
    unsigned full=0,more=0;for(unsigned i=0;i<pdf_nranges;i++){unsigned w=pdf_ranges[i].w;if(w==pdf_pending_n&&pdf_pending>=pdf_ranges[i].lo&&pdf_pending<=pdf_ranges[i].hi)full=1;if(w==2&&pdf_pending_n==1&&pdf_pending>=(pdf_ranges[i].lo>>8)&&pdf_pending<=(pdf_ranges[i].hi>>8))more=1;}
    if(full&&!more){pdf_emit_code(pdf_pending,pdf_pending_n);pdf_char_begin();}
    else if(!more||full){u->used++;pdf_usage_bad(pdf_pending,pdf_pending_n,3,0);pt_capture=0;pdf_metric_known=0;pdf_warn=1;pdf_put('?');pdf_char_begin();}
}
static void pdf_char_end(void){if(pdf_pending_n){pdf_usage_current()->used++;pdf_usage_bad(pdf_pending,pdf_pending_n,3,0);pt_capture=0;pdf_metric_known=0;pdf_warn=1;pdf_put('?');pdf_char_begin();}}
static void pdf_string(pdf_scan s,pdf_tok t){unsigned i=t.a+1,end=t.b-1;pdf_char_begin();if(s.p[t.a]=='('){while(i<end){unsigned c=s.p[i++];if(c=='\\'&&i<end){c=s.p[i++];if(c=='\n')continue;if(c=='\r'){if(i<end&&s.p[i]=='\n')i++;continue;}if(c>='0'&&c<='7'){unsigned v=c-'0';for(int j=0;j<2&&i<end&&s.p[i]>='0'&&s.p[i]<='7';j++)v=v*8+s.p[i++]-'0';c=v&255;}else if(c=='n')c=10;else if(c=='r')c=13;else if(c=='t')c=9;else if(c=='b')c=8;else if(c=='f')c=12;}else if(c=='\r'){if(i<end&&s.p[i]=='\n')i++;c=10;}pdf_char_byte(c);}}else{int hi=-1;while(i<end){unsigned c=s.p[i++];if(pdf_ws(c))continue;int h=pdf_hex(c);if(h<0){pdf_warn=1;return;}if(hi<0)hi=h;else{pdf_char_byte((hi<<4)|h);hi=-1;}}if(hi>=0)pdf_char_byte(hi<<4);}pdf_char_end();}
static int pdf_isstr(pdf_scan s,pdf_tok t){return s.p[t.a]=='('||(s.p[t.a]=='<'&&t.b>t.a+1&&s.p[t.a+1]!='<');}
/* Text positions in thousandths of a PDF user unit. Approximate horizontal
 * layout only; keep fragments on the same baseline together. */
static int pdf_decimal(pdf_scan s,pdf_tok t,int *out){
    unsigned i=t.a,whole=0,frac=0,scale=100,nd=0;int neg=0;
    if(i<t.b&&(s.p[i]=='+'||s.p[i]=='-'))neg=s.p[i++]=='-';
    while(i<t.b&&s.p[i]>='0'&&s.p[i]<='9'){if(whole>100000u)return 0;whole=whole*10+s.p[i++]-'0';nd++;}
    if(i<t.b&&s.p[i]=='.'){i++;while(i<t.b&&s.p[i]>='0'&&s.p[i]<='9'){if(scale){frac+=(s.p[i]-'0')*scale;scale/=10;}i++;nd++;}}
    if(i!=t.b||!nd||whole>100000u)return 0;
    *out=(int)(whole*1000+frac);if(neg)*out=-*out;return 1;
}
static int pdf_pos_add(int a,int b){int64_t v=(int64_t)a+b;if(v>100000000)return 100000000;if(v< -100000000)return -100000000;return (int)v;}
static int pdf_abs(int a){return a<0?-a:a;}
static void pdf_space(void){if(pdf_len&&pdf_text[pdf_len-1]!=' '&&pdf_text[pdf_len-1]!='\n')pdf_put(' ');}
/* Positioned preview: axis-aligned PDF text, not a complete renderer. */
#define PDF_RUNS 8192u
typedef struct {int x,y,w,h;unsigned start,n,order,color;unsigned font,code_start,code_n;int emx;unsigned alpha,blend;} pdf_run;
static pdf_run pdf_runs[PDF_RUNS];
static unsigned pdf_run_count,pdf_pos_warn,pdf_box_ok;
static int pdf_box[4];
typedef struct {int a,d,e,f,ok;} pdf_axis;
static pdf_axis pdf_identity(void){return (pdf_axis){1000,1000,0,0,1};}
/* Saturating fixed point product / 1000, without 64-bit division runtime. */
static int pdf_mul(int a,int b){int64_t r=(int64_t)(a/1000)*b+(int64_t)(a%1000)*(b/1000)+(a%1000)*(b%1000)/1000;if(r>100000000)return 100000000;if(r< -100000000)return -100000000;return (int)r;}
static int pdf_matrix(pdf_scan s,pdf_tok *h,pdf_axis *m){int a,b,c,d,e,f;if(!pdf_decimal(s,h[0],&a)||!pdf_decimal(s,h[1],&b)||!pdf_decimal(s,h[2],&c)||!pdf_decimal(s,h[3],&d)||!pdf_decimal(s,h[4],&e)||!pdf_decimal(s,h[5],&f)||b||c||a<=0||d<=0||a>20000000||d>20000000)return 0;*m=(pdf_axis){a,d,e,f,1};return 1;}
static pdf_axis pdf_compose(pdf_axis a,pdf_axis b){if(!a.ok||!b.ok)return (pdf_axis){0};pdf_axis c={pdf_mul(a.a,b.a),pdf_mul(a.d,b.d),pdf_pos_add(a.e,pdf_mul(a.a,b.e)),pdf_pos_add(a.f,pdf_mul(a.d,b.f)),1};if(c.a<=0||c.d<=0||c.a>20000000||c.d>20000000)c.ok=0;return c;}
#include "mios_pdf_shapes.h"
#include "mios_pdf_alpha.h"
#include "mios_pdf_images.h"
static int pdf_box_read(pdf_scan s,const char *key,int *box){pdf_scan q;pdf_tok t;int r=pdf_dict(s,key,&q);if(r)return r;if(!pdf_array(&q))return -2;for(unsigned i=0;i<4;i++)if(!pdf_next(&q,&t)||!pdf_decimal(q,t,&box[i]))return -2;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"]")||box[2]-box[0]<1000||box[3]-box[1]<1000||box[2]-box[0]>20000000||box[3]-box[1]>20000000)return -2;return 0;}
#include "mios_pdf_group.h"
static void pdf_page_box(pdf_scan s){int media[4],crop[4],have_m=0,have_c=0,rotate=0,have_r=0;pdf_box_ok=0;for(unsigned depth=0;depth<25;depth++){pdf_scan q;pdf_tok t;unsigned id;int r;if(!have_m){r=pdf_box_read(s,"/MediaBox",media);if(!r)have_m=1;else if(r!=-1)return;}if(!have_c){r=pdf_box_read(s,"/CropBox",crop);if(!r)have_c=1;else if(r!=-1)return;}if(!have_r){r=pdf_dict(s,"/Rotate",&q);if(!r){if(!pdf_next(&q,&t)||!pdf_decimal(q,t,&rotate))return;have_r=1;}else if(r!=-1)return;}r=pdf_dict(s,"/Parent",&q);if(r==-1)break;if(r||!pdf_ref(&q,&id)||!pdf_obj(id,&s))return;}
    if(!have_m||rotate%360000)return;
    for(unsigned i=0;i<4;i++)pdf_box[i]=have_c?(i<2?(crop[i]>media[i]?crop[i]:media[i]):(crop[i]<media[i]?crop[i]:media[i])):media[i];
    pdf_box_ok=pdf_box[2]-pdf_box[0]>=1000&&pdf_box[3]-pdf_box[1]>=1000;
}
typedef struct {int x,y,lx,ly,em,leading,have,shown,sx,sy,fresh,explicit_line,prev_known,prev_glyphs;pdf_axis ct,tm;int base_x,base_y;} pdf_layout;
static void pdf_record(pdf_layout *l,unsigned start,unsigned end,int x0){
    if(end<=start)return;
    if(!l->ct.ok||!l->tm.ok||pdf_run_count==PDF_RUNS){pdf_pos_warn=1;return;}
    pdf_axis m=pdf_compose(l->ct,l->tm);if(!m.ok){pdf_pos_warn=1;return;}
    int x=pdf_pos_add(m.e,pdf_mul(m.a,x0-l->base_x));int y=pdf_pos_add(m.f,pdf_mul(m.d,l->y-l->base_y));
    int w=pdf_mul(m.a,l->x-x0),h=pdf_mul(m.d,l->em);
    if(w<=0||h<=0){pdf_pos_warn=1;return;}
    pdf_run run={x,y,w,h,start,end-start,pdf_draw_order++,pdf_text_color,0,0,0,0,pdf_text_alpha,pdf_text_blend};
    if(pt_capture&&pt_active&&pt_code_count>pt_start&&pdf_metric_known&&pt_code_count-pt_start==pdf_metric_glyphs){run.font=pt_active;run.code_start=pt_start;run.code_n=pt_code_count-pt_start;run.emx=pdf_mul(m.a,l->em);}
    else pt_code_count=pt_start;
    pdf_runs[pdf_run_count++]=run;
}

static void pdf_before_text(pdf_layout *l){
    if(l->shown&&l->fresh){
        if(!l->have||l->explicit_line||pdf_abs(l->y-l->sy)> (l->em/4>750?l->em/4:750))pdf_break();
        else {
            /* Allow more error when width is guessed for several letters. */
            int tolerance=l->prev_known?22:22+(l->prev_glyphs>=4?18:0);
            if(l->x-l->sx>l->em*tolerance/100)pdf_space();
        }
    }
    l->fresh=0;l->explicit_line=0;
}
static void pdf_layout_string(pdf_layout *l,pdf_scan s,pdf_tok t){
    pdf_before_text(l);int x0=l->x;unsigned start=pdf_len;pdf_metric_sum=pdf_metric_glyphs=0;pdf_metric_known=1;pt_start=pt_code_count;pt_capture=pt_active&&(pdf_font_mode==1||pdf_font_mode==3);pdf_string(s,t);
    /* Fallback width estimate. Position changes smaller than 0.22 em are
       kerning, not word boundaries. Actual PDF glyph metrics are future work. */
    if(pdf_metric_known&&pdf_metric_glyphs){
        unsigned sum=pdf_metric_sum;
        /* Cap before multiplication; all positions are bounded. */
        if(sum>1000000)sum=1000000;
        int64_t delta=(int64_t)(l->em/1000)*sum+(int64_t)(l->em%1000)*(sum/1000)+(l->em%1000)*(sum%1000)/1000;
        l->x=pdf_pos_add(l->x,delta>100000000?100000000:(int)delta);
    }else for(unsigned i=start;i<pdf_len;i++){
        unsigned c=(uint8_t)pdf_text[i];int w=c==' '?250:c=='i'||c=='l'||c=='I'||c=='!'||c=='.'||c==','?250:c=='m'||c=='w'||c=='M'||c=='W'?800:c>='A'&&c<='Z'?650:500;
        l->x=pdf_pos_add(l->x,(l->em*w)/1000);
    }
    unsigned old_runs=pdf_run_count;pdf_record(l,start,pdf_len,x0);if(pdf_run_count==old_runs)pt_code_count=pt_start;pt_capture=0;
    if(pdf_len>start){l->shown=1;l->sx=l->x;l->sy=l->y;l->prev_known=pdf_metric_known&&pdf_metric_glyphs;l->prev_glyphs=pdf_metric_glyphs?pdf_metric_glyphs:pdf_len-start;}
}
static void pdf_next_line(pdf_layout *l){l->x=l->lx;l->ly=pdf_pos_add(l->ly,-l->leading);l->y=l->ly;l->fresh=1;l->explicit_line=1;}
static int pdf_content(const uint8_t *p,unsigned n){
    pdf_scan s={p,n,0};pdf_tok t,h[6]={{0,0}};unsigned nh=0;int in=0;pdf_layout l={0};l.em=12000;l.ct=l.tm=pdf_identity();pdf_paint g={pdf_identity(),1000,0,0,0,0,0,1000,1000,0},stack[32],overflow_saved=g;pdf_path path={0};pdf_text_color=0;pdf_text_alpha=1000;pdf_text_blend=0;unsigned depth=0,overflow=0;
    while(pdf_next(&s,&t)){
        pdf_tok last=nh?h[nh-1]:(pdf_tok){0,0};int a,b;
        if(pdf_eq(s,t,"BI")){pdf_warn=1;return 0;}
        if(!in&&pdf_eq(s,t,"q")){if(depth<32&&!overflow)stack[depth++]=g;else{if(!overflow)overflow_saved=g;overflow++;l.ct.ok=g.ct.ok=0;pdf_pos_warn=1;}}
        else if(!in&&pdf_eq(s,t,"Q")){if(overflow){overflow--;if(!overflow){g=overflow_saved;l.ct=g.ct;}}else if(depth){g=stack[--depth];l.ct=g.ct;}else{l.ct.ok=g.ct.ok=0;pdf_pos_warn=1;}pdf_text_color=g.fill;pdf_text_alpha=g.fill_alpha;pdf_text_blend=g.blend;}
        else if(!in&&pdf_eq(s,t,"cm")){pdf_axis m;if(nh<6||!pdf_matrix(s,h,&m)){l.ct.ok=0;pdf_pos_warn=1;}else l.ct=pdf_compose(l.ct,m);g.ct=l.ct;}
        else if(!in&&(pdf_eq(s,t,"m")||pdf_eq(s,t,"l"))){path.rect=0;if(nh<2||!pdf_decimal(s,h[nh-2],&a)||!pdf_decimal(s,last,&b))path.bad=1;else if(pdf_eq(s,t,"m"))pdf_path_move(&path,l.ct,a,b);else pdf_path_line(&path,l.ct,a,b);}
        else if(!in&&pdf_eq(s,t,"re")){int c,d;if(nh<4||!pdf_decimal(s,h[nh-4],&a)||!pdf_decimal(s,h[nh-3],&b)||!pdf_decimal(s,h[nh-2],&c)||!pdf_decimal(s,last,&d))path.bad=1;else{path.rect=!path.n&&!path.have;int x=pdf_pos_add(a,c),y=pdf_pos_add(b,d);pdf_path_move(&path,l.ct,a,b);pdf_path_line(&path,l.ct,x,b);pdf_path_line(&path,l.ct,x,y);pdf_path_line(&path,l.ct,a,y);pdf_path_close(&path);}}
        else if(!in&&pdf_eq(s,t,"h"))pdf_path_close(&path);
        else if(!in&&(pdf_eq(s,t,"c")||pdf_eq(s,t,"v")||pdf_eq(s,t,"y"))){path.bad=1;pdf_pos_warn=1;}
        else if(!in&&(pdf_eq(s,t,"W")||pdf_eq(s,t,"W*")))path.clip=1;
        else if(!in&&pdf_eq(s,t,"n")){if(path.clip){g.clip_bad=1;pdf_pos_warn=1;}pdf_path_clear(&path);}
        else if(!in&&(pdf_eq(s,t,"w"))){if(pdf_decimal(s,last,&a)&&a>=0&&a<=1000000)g.width=a;else pdf_pos_warn=1;}
        else if(pdf_eq(s,t,"gs")){if(!nh||!pdf_gs_apply(s,last,&g))pdf_pos_warn=1;pdf_text_alpha=g.fill_alpha;pdf_text_blend=g.blend;}
        else if(!in&&(pdf_eq(s,t,"d")||pdf_eq(s,t,"J")||pdf_eq(s,t,"j")||pdf_eq(s,t,"M"))){pdf_pos_warn=1;}
        else if(!in&&(pdf_eq(s,t,"G")||pdf_eq(s,t,"g")||pdf_eq(s,t,"RG")||pdf_eq(s,t,"rg")||pdf_eq(s,t,"K")||pdf_eq(s,t,"k"))){int c=0,d=0;unsigned color=0;int valid=0,stroke=s.p[t.a]>='A'&&s.p[t.a]<='Z';
            if(t.b-t.a==1&&(pdf_eq(s,t,"g")||pdf_eq(s,t,"G"))){valid=nh&&pdf_decimal(s,last,&a);if(valid)color=pdf_color(a,a,a);}
            else if(t.b-t.a==2){valid=nh>=3&&pdf_decimal(s,h[nh-3],&a)&&pdf_decimal(s,h[nh-2],&b)&&pdf_decimal(s,last,&c);if(valid)color=pdf_color(a,b,c);}
            else {valid=nh>=4&&pdf_decimal(s,h[nh-4],&a)&&pdf_decimal(s,h[nh-3],&b)&&pdf_decimal(s,h[nh-2],&c)&&pdf_decimal(s,last,&d)&&a>=0&&a<=1000&&b>=0&&b<=1000&&c>=0&&c<=1000&&d>=0&&d<=1000;if(valid)color=pdf_color((1000-a)*(1000-d)/1000,(1000-b)*(1000-d)/1000,(1000-c)*(1000-d)/1000);}
            if(stroke){g.stroke_bad=!valid;if(valid)g.stroke=color;}else{g.fill_bad=!valid;if(valid)g.fill=color;pdf_text_color=g.fill;}if(!valid)pdf_pos_warn=1;
        }
        else if(!in&&(pdf_eq(s,t,"CS")||pdf_eq(s,t,"cs")||pdf_eq(s,t,"SC")||pdf_eq(s,t,"sc")||pdf_eq(s,t,"SCN")||pdf_eq(s,t,"scn"))){if(s.p[t.a]>='A'&&s.p[t.a]<='Z')g.stroke_bad=1;else g.fill_bad=1;pdf_pos_warn=1;}
        else if(!in&&pdf_eq(s,t,"Do")){if(!nh||(!pdf_image_add(s,last,&g)&&!pdf_group_form(s,last,&g)))pdf_pos_warn=1;}
        else if(pdf_eq(s,t,"sh")){pdf_pos_warn=1;}
        else if(!in&&(pdf_eq(s,t,"S")||pdf_eq(s,t,"s")||pdf_eq(s,t,"f")||pdf_eq(s,t,"f*")||pdf_eq(s,t,"F")||pdf_eq(s,t,"B")||pdf_eq(s,t,"B*")||pdf_eq(s,t,"b")||pdf_eq(s,t,"b*"))){unsigned c=s.p[t.a];pdf_path_paint(&path,&g,c!='S'&&c!='s',c=='S'||c=='s'||c=='B'||c=='b',c=='s'||c=='b');}
        else if(pdf_eq(s,t,"BT")){in=1;l.tm=pdf_identity();l.base_x=l.base_y=0;l.x=l.y=l.lx=l.ly=0;l.have=0;l.fresh=1;l.explicit_line=0;}
        else if(pdf_eq(s,t,"ET")){in=0;}
        else if(pdf_eq(s,t,"Tf")){if(nh>=2)pdf_select_font(s,h[nh-2]);if(pdf_decimal(s,last,&a)&&a>0&&a<=1000000)l.em=a;}
        else if(in&&(pdf_eq(s,t,"Tc")||pdf_eq(s,t,"Tw")||pdf_eq(s,t,"Ts")||pdf_eq(s,t,"Tr"))){if(!pdf_decimal(s,last,&a)||a)pdf_pos_warn=1;}
        else if(in&&pdf_eq(s,t,"Tz")){if(!pdf_decimal(s,last,&a)||a!=100000)pdf_pos_warn=1;}
        else if(in&&pdf_eq(s,t,"TL")){if(pdf_decimal(s,last,&a))l.leading=a;}
        else if(in&&pdf_eq(s,t,"Tm")){
            if(nh>=6&&pdf_decimal(s,h[nh-2],&a)&&pdf_decimal(s,last,&b)){
                l.x=l.lx=a;l.y=l.ly=b;l.base_x=a;l.base_y=b;if(!pdf_matrix(s,h,&l.tm)){l.tm.ok=0;pdf_pos_warn=1;}l.have=1;l.fresh=1;l.explicit_line=0;
            }else{l.have=0;l.fresh=1;l.tm.ok=0;pdf_warn=1;pdf_pos_warn=1;}
        }
        else if(in&&(pdf_eq(s,t,"Td")||pdf_eq(s,t,"TD"))){
            if(nh>=2&&pdf_decimal(s,h[nh-2],&a)&&pdf_decimal(s,last,&b)){
                if(pdf_eq(s,t,"TD"))l.leading=-b;
                l.lx=pdf_pos_add(l.lx,a);l.ly=pdf_pos_add(l.ly,b);l.x=l.lx;l.y=l.ly;l.have=1;l.fresh=1;
            }else{l.have=0;l.fresh=1;pdf_warn=1;}
        }
        else if(in&&pdf_eq(s,t,"T*"))pdf_next_line(&l);
        else if(in&&(pdf_eq(s,t,"Tj")||pdf_eq(s,t,"'")||pdf_eq(s,t,"\""))){
            if(!pdf_eq(s,t,"Tj"))pdf_next_line(&l);
            if(last.b>last.a&&pdf_isstr(s,last))pdf_layout_string(&l,s,last);
        }
        else if(in&&pdf_eq(s,t,"[")){
            pdf_scan q=s;pdf_tok z;int end=0;while(pdf_next(&q,&z)){if(pdf_eq(q,z,"]")){end=1;break;}}if(!end)return 0;
            pdf_scan r=q;if(pdf_next(&r,&z)&&pdf_eq(r,z,"TJ")){
                while(pdf_next(&s,&z)&&!pdf_eq(s,z,"]")){
                    if(pdf_isstr(s,z))pdf_layout_string(&l,s,z);
                    else if(pdf_decimal(s,z,&a)){
                        /* TJ is in thousandths of text-space units. */
                        int k=a/1000;if(k< -10000||k>10000){pdf_warn=1;continue;}
                        if(k<=-250&&l.shown&&!l.fresh)pdf_space();
                        l.x=pdf_pos_add(l.x,-(l.em/100)*k/10);
                        if(l.shown&&!l.fresh)l.sx=l.x;
                    }
                }s=r;
            }else s=q;
        }
        if(nh==6){for(unsigned i=0;i<5;i++)h[i]=h[i+1];nh=5;}h[nh++]=t;
    }
    pdf_break();return s.i==n;
}
static int pdf_stream(unsigned id){const uint8_t *p;unsigned n;return pdf_stream_data(id,pdf_buf,PDF_STREAM,&p,&n)&&pdf_content(p,n);}
/* A page's content array is one logical program: maintain BT, font, q/Q,
 * and drawing order across stream boundaries. Limit total decoded bytes. */
static int pdf_page(unsigned pg){
    pdf_group_count=0;pdf_len=pdf_warn=pdf_run_count=pdf_pos_warn=pdf_box_ok=pdf_shape_count=pdf_draw_order=0;pdf_text[0]=0;pdf_usage_reset();
    pdf_scan s,q,r;pdf_tok t;unsigned id;
    if(pg>=pdf_count||!pdf_obj(pdf_pages[pg],&s))return 0;
    pdf_page_box(s);pdf_page_fonts(s);pdf_page_images(s);pdf_page_extstates(s);
    if(pdf_dict(s,"/Group",&r)!=-1)pdf_pos_warn=1; /* no group compositor yet */
    int k=pdf_dict(s,"/Contents",&q);if(k==-1)return 1;if(k)return 0;
    r=q;if(pdf_ref(&r,&id)){
        if(!pdf_obj(id,&r))return 0;pdf_scan probe=r;
        if(pdf_next(&probe,&t)&&pdf_eq(probe,t,"["))q=r;
        else{if(!pdf_stream(id))pdf_warn=1;return 1;}
    }
    if(!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"null"))return 1;if(!pdf_eq(q,t,"["))return 0;
    unsigned used=0,count=0;
    for(;;){r=q;if(!pdf_next(&r,&t))return 0;if(pdf_eq(r,t,"]"))break;
        const uint8_t *data;unsigned n;if(count++>=128){pdf_warn=pdf_pos_warn=1;return 0;}
        if(!pdf_ref(&q,&id)){unsigned gen;if(pdf_recovered&&pr_ref_raw(&q,&id,&gen)&&!pdf_xtype[id]){pdf_warn=pdf_pos_warn=1;continue;}pdf_warn=pdf_pos_warn=1;return 0;}
        if(!pdf_stream_data(id,pdf_buf,PDF_STREAM,&data,&n)){pdf_warn=pdf_pos_warn=1;if(pdf_recovered)continue;return 0;}
        if(used>=PDF_STREAM||n>PDF_STREAM-used-1){pdf_warn=pdf_pos_warn=1;return 0;}
        for(unsigned j=0;j<n;j++)pdf_page_content[used++]=data[j];pdf_page_content[used++]='\n';
    }
    if(!pdf_content(pdf_page_content,used))pdf_warn=1;return 1;
}
#endif
