/* Bounded CCITT T.4/T.6 decoder. Codewords are standardized run-length tables. */
typedef struct {uint16_t code,run;uint8_t bits;} pdf_fax_code;
static const pdf_fax_code fax_white[]={
{53,0,8},{7,1,6},{7,2,4},{8,3,4},{11,4,4},{12,5,4},{14,6,4},{15,7,4},{19,8,5},{20,9,5},{7,10,5},{8,11,5},{8,12,6},{3,13,6},{52,14,6},{53,15,6},{42,16,6},{43,17,6},{39,18,7},{12,19,7},{8,20,7},{23,21,7},{3,22,7},{4,23,7},{40,24,7},{43,25,7},{19,26,7},{36,27,7},{24,28,7},{2,29,8},{3,30,8},{26,31,8},{27,32,8},{18,33,8},{19,34,8},{20,35,8},{21,36,8},{22,37,8},{23,38,8},{40,39,8},{41,40,8},{42,41,8},{43,42,8},{44,43,8},{45,44,8},{4,45,8},{5,46,8},{10,47,8},{11,48,8},{82,49,8},{83,50,8},{84,51,8},{85,52,8},{36,53,8},{37,54,8},{88,55,8},{89,56,8},{90,57,8},{91,58,8},{74,59,8},{75,60,8},{50,61,8},{51,62,8},{52,63,8},{27,64,5},{18,128,5},{23,192,6},{55,256,7},{54,320,8},{55,384,8},{100,448,8},{101,512,8},{104,576,8},{103,640,8},{204,704,9},{205,768,9},{210,832,9},{211,896,9},{212,960,9},{213,1024,9},{214,1088,9},{215,1152,9},{216,1216,9},{217,1280,9},{218,1344,9},{219,1408,9},{152,1472,9},{153,1536,9},{154,1600,9},{24,1664,6},{155,1728,9},{8,1792,11},{12,1856,11},{13,1920,11},{18,1984,12},{19,2048,12},{20,2112,12},{21,2176,12},{22,2240,12},{23,2304,12},{28,2368,12},{29,2432,12},{30,2496,12},{31,2560,12}
};
static const pdf_fax_code fax_black[]={
{55,0,10},{2,1,3},{3,2,2},{2,3,2},{3,4,3},{3,5,4},{2,6,4},{3,7,5},{5,8,6},{4,9,6},{4,10,7},{5,11,7},{7,12,7},{4,13,8},{7,14,8},{24,15,9},{23,16,10},{24,17,10},{8,18,10},{103,19,11},{104,20,11},{108,21,11},{55,22,11},{40,23,11},{23,24,11},{24,25,11},{202,26,12},{203,27,12},{204,28,12},{205,29,12},{104,30,12},{105,31,12},{106,32,12},{107,33,12},{210,34,12},{211,35,12},{212,36,12},{213,37,12},{214,38,12},{215,39,12},{108,40,12},{109,41,12},{218,42,12},{219,43,12},{84,44,12},{85,45,12},{86,46,12},{87,47,12},{100,48,12},{101,49,12},{82,50,12},{83,51,12},{36,52,12},{55,53,12},{56,54,12},{39,55,12},{40,56,12},{88,57,12},{89,58,12},{43,59,12},{44,60,12},{90,61,12},{102,62,12},{103,63,12},{15,64,10},{200,128,12},{201,192,12},{91,256,12},{51,320,12},{52,384,12},{53,448,12},{108,512,13},{109,576,13},{74,640,13},{75,704,13},{76,768,13},{77,832,13},{114,896,13},{115,960,13},{116,1024,13},{117,1088,13},{118,1152,13},{119,1216,13},{82,1280,13},{83,1344,13},{84,1408,13},{85,1472,13},{90,1536,13},{91,1600,13},{100,1664,13},{101,1728,13},{8,1792,11},{12,1856,11},{13,1920,11},{18,1984,12},{19,2048,12},{20,2112,12},{21,2176,12},{22,2240,12},{23,2304,12},{28,2368,12},{29,2432,12},{30,2496,12},{31,2560,12}
};
typedef struct {const uint8_t *p;unsigned n,pos;} pdf_fax_bits;
static int fax_bit(pdf_fax_bits *b){if(b->pos>=b->n*8u)return -1;unsigned k=b->pos++;return (b->p[k/8]>>(7-k%8))&1;}
static uint16_t fax_lookup[2][8192];static int fax_ready;
static void fax_init(void){if(fax_ready)return;for(unsigned c=0;c<2;c++){
    const pdf_fax_code *t=c?fax_black:fax_white;
    for(unsigned i=0;i<sizeof fax_white/sizeof fax_white[0];i++){unsigned shift=13-t[i].bits,base=(unsigned)t[i].code<<shift;
        for(unsigned j=0;j<(1u<<shift);j++)fax_lookup[c][base+j]=(uint16_t)((t[i].run<<4)|t[i].bits);}
}fax_ready=1;}
static int fax_run(pdf_fax_bits *b,unsigned black,unsigned limit,unsigned *out){
    unsigned sum=0;
    for(unsigned part=0;part<=limit/64+1;part++){
        unsigned avail=b->n*8u-b->pos,take=avail<13?avail:13,code=0;
        for(unsigned j=0;j<take;j++){unsigned pos=b->pos+j;code=(code<<1)|((b->p[pos/8]>>(7-pos%8))&1);}
        code<<=13-take;unsigned entry=fax_lookup[black][code],len=entry&15,run=entry>>4;
        if(!len||len>avail||run>limit-sum)return 0;b->pos+=len;sum+=run;
        if(run<64){*out=sum;return 1;}
    }return 0;
}
/* Return 0=no EOL, 1=EOL consumed. No more than seven fill bits. */
static int fax_eol(pdf_fax_bits *b){pdf_fax_bits q=*b;for(unsigned z=0;z<=18;z++){int bit=fax_bit(&q);if(bit<0)return 0;if(bit){if(z<11)return 0;*b=q;return 1;}}return 0;}
static int fax_align(pdf_fax_bits *b){while(b->pos%8){if(fax_bit(b)!=0)return 0;}return 1;}
static int fax_mode(pdf_fax_bits *b){unsigned code=0;for(unsigned n=1;n<=7;n++){int t=fax_bit(b);if(t<0)return 99;code=code*2+(unsigned)t;
    if(n==1&&code==1)return 0;
    if(n==3){if(code==1)return 10;if(code==2)return -1;if(code==3)return 1;}
    if(n==4&&code==1)return 11;
    if(n==6){if(code==2)return -2;if(code==3)return 2;}
    if(n==7){if(code==2)return -3;if(code==3)return 3;}
}return 99;}
static int fax_line(pdf_fax_bits *b,uint8_t *line,const uint8_t *prev,unsigned w,int two){
    unsigned x=0,black=0,first=1;
    for(unsigned ops=0;x<w&&ops<2*w+16;ops++){
        unsigned end=x,len;
        if(!two){if(!fax_run(b,black,w-x,&len))return 0;end=x+len;}
        else{
            int mode=fax_mode(b);if(mode==99)return 0;
            if(mode==10){unsigned a,c;if(!fax_run(b,black,w-x,&a)||!fax_run(b,!black,w-x-a,&c)||(!a&&!c))return 0;
                for(unsigned j=0;j<a;j++)line[x++]=(uint8_t)black;
                for(unsigned j=0;j<c;j++)line[x++]=(uint8_t)!black;
                first=0;continue;}
            unsigned b1=w,b2=w;
            for(unsigned j=x+(first?0:1);j<w;j++)if(prev[j]!=black&&(j?prev[j-1]:0)==black){b1=j;break;}
            if(b1<w)for(unsigned j=b1+1;j<w;j++)if(prev[j]!=prev[b1]){b2=j;break;}
            if(mode==11){if(b2<=x)return 0;for(;x<b2;x++)line[x]=(uint8_t)black;first=0;continue;}
            int a1=(int)b1+mode;if(a1<(int)x||a1>(int)w)return 0;end=(unsigned)a1;
        }
        for(;x<end;x++)line[x]=(uint8_t)black;
        black=!black;first=0;
    }return x==w;
}
static int pdf_fax_decode(const uint8_t *p,unsigned n,uint8_t *out,unsigned cap,unsigned w,unsigned h,int k,int eol,int align,int black1,int eob){
    if(!w||!h||w>1024||h>1024||n>PDF_STREAM)return 0;unsigned stride=(w+7)/8;if(h>cap/stride)return 0;
    fax_init();uint8_t rows[2][1024];for(unsigned x=0;x<w;x++)rows[0][x]=0;
    pdf_fax_bits b={p,n,0};
    for(unsigned y=0;y<h;y++){
        int two=k<0;
        if(k>=0){int marker=fax_eol(&b);if((eol||k>0)&&!marker)return 0;if(k>0){int tag=fax_bit(&b);if(tag<0||(!y&&!tag))return 0;two=!tag;}}
        else if(eol&&!fax_eol(&b))return 0;
        uint8_t *line=rows[(y+1)%2];if(!fax_line(&b,line,rows[y%2],w,two))return 0;
        for(unsigned j=0;j<stride;j++)out[y*stride+j]=0;
        for(unsigned x=0;x<w;x++)if((line[x]!=0)==(black1!=0))out[y*stride+x/8]|=(uint8_t)(128u>>(x%8));
        if(align&&!fax_align(&b))return 0;
    }
    if(eob){unsigned count=k<0?2:6;for(unsigned j=0;j<count;j++){if(!fax_eol(&b))return 0;if(k>0&&fax_bit(&b)!=1)return 0;}}
    return 1;
}
