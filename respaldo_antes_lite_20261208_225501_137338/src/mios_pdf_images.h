/* PDF image XObjects: bounded DeviceRGB/DeviceGray/DeviceCMYK, raw or FlateDecode. */
#include "mios_pdf_jpeg.h"
#include "mios_pdf_fax.h"
#include "mios_pdf_jbig2.h"
#include "mios_jpx_render.h"
#define PDF_IMAGES 64u
#define PDF_IMAGE_PIXELS (1024u*1024u)
static uint32_t pdf_image_rgb[PDF_IMAGE_PIXELS];
static uint8_t pdf_image_pixels[PDF_IMAGE_PIXELS],pdf_image_opacity[PDF_IMAGE_PIXELS],pdf_image_raw[3u*PDF_IMAGE_PIXELS];
typedef struct {int x,y,w,h;unsigned width,height,offset,order,id,alpha,masked,blend,group;} pdf_image;
static pdf_image pdf_images[PDF_IMAGES];
static unsigned pdf_image_count,pdf_image_used,pdf_have_xobjects;
static pdf_scan pdf_xobjects,pdf_image_colors;
static unsigned pdf_have_image_colors;
static void pdf_page_images(pdf_scan page){
    pdf_have_xobjects=pdf_have_image_colors=0;pdf_image_count=pdf_image_used=0;
    for(unsigned depth=0;depth<25;depth++){
        pdf_scan q,r;unsigned id;int rc=pdf_dict(page,"/Resources",&q);
        if(!rc){if(pdf_deref_dict(&q)){if(!pdf_dict(q,"/XObject",&r)&&pdf_deref_dict(&r)){pdf_xobjects=r;pdf_have_xobjects=1;}if(!pdf_dict(q,"/ColorSpace",&r)&&pdf_deref_dict(&r)){pdf_image_colors=r;pdf_have_image_colors=1;}}return;}
        if(rc!=-1||pdf_dict(page,"/Parent",&q)||!pdf_ref(&q,&id)||!pdf_obj(id,&page))return;
    }
}
static int pdf_image_num(pdf_scan s,const char *key,unsigned *n){pdf_scan q;return !pdf_dict(s,key,&q)&&pdf_getnum(&q,n);}
static int pdf_image_name(pdf_scan s,const char *key,const char *v){pdf_scan q;pdf_tok t;return !pdf_dict(s,key,&q)&&pdf_next(&q,&t)&&pdf_eq(q,t,v);}
/* Optional ASCII transport wrapper, followed by one image codec. */
static int pdf_img_filter(pdf_scan o,pdf_scan *q,pdf_tok *t,int *wrap,int *arr){
    *wrap=0;*arr=0;if(pdf_dict(o,"/Filter",q)||!pdf_next(q,t))return 0;
    *arr=pdf_eq(*q,*t,"[");if(*arr){if(!pdf_next(q,t))return 0;int f=pdf_filter(*q,*t);if(f==2||f==3){*wrap=f;if(!pdf_next(q,t))return 0;}}
    return 1;
}
static int pdf_img_payload(pdf_scan o,unsigned len,int wrap,const uint8_t **data,unsigned *n){
    *data=o.p+o.i;*n=len;if(!wrap)return 1;
    if(!pdf_ascii_decode(*data,len,pdf_filter_scratch,sizeof pdf_filter_scratch,n,wrap))return 0;
    *data=pdf_filter_scratch;return 1;
}
/* For chained filters, the ASCII wrapper has no parameters. */
static int pdf_img_params(pdf_scan o,pdf_scan *q,int wrap,int *pa){
    pdf_scan r;pdf_tok t;*pa=0;int dp=pdf_dict(o,"/DecodeParms",q);if(dp==-1)return 0;if(dp)return -1;
    r=*q;if(!pdf_next(&r,&t))return -1;*pa=pdf_eq(r,t,"[");if(*pa){*q=r;if(wrap){if(!pdf_next(q,&t)||!pdf_eq(*q,t,"null"))return -1;}}
    else if(wrap&&!pdf_eq(r,t,"null"))return -1;
    return 1;
}
/* Extract a single DCT stream; PDF dictionary dimensions must match JPEG. */
static int pdf_jpeg_data(unsigned id,const uint8_t **out,unsigned *size){
    pdf_scan s,q,r;pdf_tok t;unsigned len,ref;
    if(!pdf_obj(id,&s)||pdf_dict(s,"/Length",&q))return 0;r=q;
    if(pdf_ref(&r,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&q,&len))return 0;
    int wrap,arr,pa;if(!pdf_img_filter(s,&q,&t,&wrap,&arr)||!(pdf_eq(q,t,"/DCTDecode")||pdf_eq(q,t,"/DCT"))||(arr&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    int dp=pdf_img_params(s,&q,wrap,&pa);if(dp<0)return 0;if(dp&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"null")||(pa&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]")))))return 0;
    if(!pdf_value(&s,0)||!pdf_next(&s,&t)||!pdf_eq(s,t,"stream"))return 0;
    if(s.i<s.n&&s.p[s.i]=='\r'){s.i++;if(s.i>=s.n||s.p[s.i]!='\n')return 0;s.i++;}else if(s.i<s.n&&s.p[s.i]=='\n')s.i++;else return 0;
    if(len>s.n-s.i||len>PDF_STREAM)return 0;q=s;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream"))return 0;
    return pdf_img_payload(s,len,wrap,out,size);
}
static int pdf_jpx_data(unsigned id,const uint8_t **out,unsigned *size){
    pdf_scan s,q,r;pdf_tok t;unsigned len,ref;
    if(!pdf_obj(id,&s)||pdf_dict(s,"/Length",&q))return 0;r=q;
    if(pdf_ref(&r,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&q,&len))return 0;
    int wrap,arr,pa;if(!pdf_img_filter(s,&q,&t,&wrap,&arr)||!pdf_eq(q,t,"/JPXDecode")||(arr&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    int dp=pdf_img_params(s,&q,wrap,&pa);if(dp<0)return 0;if(dp&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"null")||(pa&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]")))))return 0;
    if(!pdf_value(&s,0)||!pdf_next(&s,&t)||!pdf_eq(s,t,"stream"))return 0;
    if(s.i<s.n&&s.p[s.i]=='\r'){s.i++;if(s.i>=s.n||s.p[s.i]!='\n')return 0;s.i++;}else if(s.i<s.n&&s.p[s.i]=='\n')s.i++;else return 0;
    if(len>s.n-s.i||len>PDF_STREAM)return 0;q=s;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream"))return 0;
    return pdf_img_payload(s,len,wrap,out,size);
}
/* Independent scratch: global stream decoding must not overwrite the image wrapper. */
static uint8_t pdf_jb2_global_buf[PDF_STREAM];
static int pdf_jbig2_data(unsigned id,const uint8_t **out,unsigned *size,const uint8_t **glob,unsigned *gn){
    *glob=0;*gn=0;
    pdf_scan s,q,r;pdf_tok t;unsigned len,ref;
    if(!pdf_obj(id,&s)||pdf_dict(s,"/Length",&q))return 0;r=q;
    if(pdf_ref(&r,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&q,&len))return 0;
    int wrap,arr,pa;if(!pdf_img_filter(s,&q,&t,&wrap,&arr)||!pdf_eq(q,t,"/JBIG2Decode")||(arr&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    int dp=pdf_img_params(s,&q,wrap,&pa);if(dp<0)return 0;
    if(dp){
        r=q;if(!pdf_next(&r,&t))return 0;
        if(!pdf_eq(r,t,"null")){
            pdf_scan par=q,gr;unsigned gid;
            if(!pdf_deref_dict(&par)||pdf_dict(par,"/JBIG2Globals",&gr)||!pdf_ref(&gr,&gid)||gid==id||!pdf_stream_data(gid,pdf_jb2_global_buf,sizeof pdf_jb2_global_buf,glob,gn))return 0;
        }
        if(!pdf_value(&q,0)||(pa&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    }
    if(!pdf_value(&s,0)||!pdf_next(&s,&t)||!pdf_eq(s,t,"stream"))return 0;
    if(s.i<s.n&&s.p[s.i]=='\r'){s.i++;if(s.i>=s.n||s.p[s.i]!='\n')return 0;s.i++;}else if(s.i<s.n&&s.p[s.i]=='\n')s.i++;else return 0;
    if(len>s.n-s.i||len>PDF_STREAM)return 0;q=s;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream"))return 0;
    return pdf_img_payload(s,len,wrap,out,size);
}
/* Bounded image-only RunLength and PDF LZW. No dynamic allocation. */
static int pdf_img_rle(const uint8_t *p,unsigned n,uint8_t *out,unsigned cap,unsigned *size){
    unsigned i=0,w=0;while(i<n){unsigned a=p[i++];if(a==128){*size=w;return 1;}
        unsigned k=a<128?a+1:257-a;if(k>cap-w)return 0;
        if(a<128){if(k>n-i)return 0;while(k--)out[w++]=p[i++];}
        else{if(i==n)return 0;unsigned v=p[i++];while(k--)out[w++]=(uint8_t)v;}}
    return 0;
}
static uint16_t pdf_lzw_prefix[4096];static uint8_t pdf_lzw_suffix[4096],pdf_lzw_stack[4096];
static int pdf_img_lzw(const uint8_t *p,unsigned n,uint8_t *out,unsigned cap,unsigned *size,unsigned early){
    unsigned pos=0,bits=9,next=258,old=4096,w=0,first=0,clear=0;
    if(n>PDF_STREAM||early>1)return 0;
    while(pos+bits<=n*8u){unsigned code=0;for(unsigned k=0;k<bits;k++,pos++)code=(code<<1)|((p[pos/8]>>(7-pos%8))&1);
        if(code==256){bits=9;next=258;old=4096;clear=1;continue;}if(!clear)return 0;
        if(code==257){*size=w;return 1;}
        if(code>next||(code==next&&(old==4096||next==4096)))return 0;
        unsigned c=code,z=0;if(c==next){pdf_lzw_stack[z++]=(uint8_t)first;c=old;}
        while(c>=258){if(c>=next||z>=4095)return 0;pdf_lzw_stack[z++]=pdf_lzw_suffix[c];unsigned prev=pdf_lzw_prefix[c];if(prev>=c)return 0;c=prev;}
        if(c>=256||z>=4096)return 0;first=c;pdf_lzw_stack[z++]=(uint8_t)c;
        if(z>cap-w)return 0;while(z)out[w++]=pdf_lzw_stack[--z];
        if(old!=4096&&next<4096){pdf_lzw_prefix[next]=(uint16_t)old;pdf_lzw_suffix[next]=(uint8_t)first;next++;if(bits<12&&next+early==(1u<<bits))bits++;}
        old=code;
    }return 0;
}
/* TIFF Predictor 2 works on samples, not bytes. Preserve padding bits. */
static int pdf_img_tiff(uint8_t *p,unsigned n,unsigned w,unsigned h,unsigned channels,unsigned bits){
    if(bits!=1&&bits!=2&&bits!=4&&bits!=8&&bits!=16)return 0;
    unsigned row=(w*channels*bits+7)/8,mask=(1u<<bits)-1;
    if(!row||h>n/row||n!=row*h)return 0;
    for(unsigned y=0;y<h;y++)for(unsigned x=channels;x<w*channels;x++){
        unsigned a=x*bits,b=(x-channels)*bits;
        if(bits==16){uint8_t *d=p+y*row;unsigned u=a/8,v=b/8,z=(((unsigned)d[u]<<8)|d[u+1])+(((unsigned)d[v]<<8)|d[v+1]);d[u]=(uint8_t)(z>>8);d[u+1]=(uint8_t)z;continue;}
        unsigned sa=8-bits-a%8,sb=8-bits-b%8;
        uint8_t *d=p+y*row;unsigned v=((d[a/8]>>sa)+(d[b/8]>>sb))&mask;
        d[a/8]=(uint8_t)((d[a/8]&~(mask<<sa))|(v<<sa));
    }return 1;
}
/* CCITT with optional ASCII transport and aligned parameter array. */
static int pdf_fax_stream(unsigned id,pdf_scan o,unsigned w,unsigned h,unsigned channels,unsigned bits,int wrap,const uint8_t **out,unsigned *size){
    pdf_scan q,r;pdf_tok t;unsigned len,ref,col=1728,rows=0,damaged=0;int k=0,eol=0,align=0,black=0,eob=1;
    if(channels!=1||bits!=1)return 0;
    int arr,dp=pdf_img_params(o,&q,wrap,&arr);if(dp<0)return 0;if(dp){r=q;if(!pdf_next(&r,&t))return 0;
        if(!pdf_eq(r,t,"null")){
            if(!pdf_eq(r,t,"<<"))return 0;
            const char *keys[]={"/Columns","/Rows","/DamagedRowsBeforeError"};unsigned *vals[]={&col,&rows,&damaged};
            for(unsigned i=0;i<3;i++){int rc=pdf_dict(q,keys[i],&r);if(rc!=-1&&(rc||!pdf_getnum(&r,vals[i])))return 0;}
            int rc=pdf_dict(q,"/K",&r);if(rc!=-1){if(rc||!pdf_next(&r,&t))return 0;int neg=r.p[t.a]=='-';if(neg)t.a++;unsigned v;if(!pdf_uint(r,t,&v)||v>1000000)return 0;k=neg?-(int)v:(int)v;}
            const char *flags[]={"/EndOfLine","/EncodedByteAlign","/BlackIs1","/EndOfBlock"};int *fv[]={&eol,&align,&black,&eob};
            for(unsigned i=0;i<4;i++){rc=pdf_dict(q,flags[i],&r);if(rc!=-1){if(rc||!pdf_next(&r,&t))return 0;if(pdf_eq(r,t,"true"))*fv[i]=1;else if(pdf_eq(r,t,"false"))*fv[i]=0;else return 0;}}
        }
        if(!pdf_value(&q,0)||(arr&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    }
    if(col!=w||(rows&&rows!=h)||damaged)return 0;
    if(pdf_dict(o,"/Length",&q))return 0;r=q;
    if(pdf_ref(&r,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&q,&len))return 0;
    if(!pdf_value(&o,0)||!pdf_next(&o,&t)||!pdf_eq(o,t,"stream"))return 0;
    if(o.i<o.n&&o.p[o.i]=='\r'){o.i++;if(o.i>=o.n||o.p[o.i++]!='\n')return 0;}else if(o.i<o.n&&o.p[o.i]=='\n')o.i++;else return 0;
    if(len>o.n-o.i||len>PDF_STREAM)return 0;q=o;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream"))return 0;
    const uint8_t *data;unsigned dn;if(!pdf_img_payload(o,len,wrap,&data,&dn))return 0;
    if(!pdf_fax_decode(data,dn,pdf_image_raw,sizeof pdf_image_raw,w,h,k,eol,align,black,eob))return 0;
    *out=pdf_image_raw;*size=((w+7)/8)*h;return 1;
}
/* Image-specific compression and predictors. Standard content decoder unchanged. */
static int pdf_image_stream(unsigned id,unsigned w,unsigned h,unsigned channels,unsigned bits,const uint8_t **out,unsigned *size){
    pdf_scan o,q,r;pdf_tok t;unsigned len,ref,pred=1,col=1,colors=1,bpc=8,early=1;
    if(!pdf_obj(id,&o))return 0;
    if(pdf_stream_data(id,pdf_image_raw,sizeof pdf_image_raw,out,size))return 1;
    if(pdf_image_name(o,"/Subtype","/Image")&&channels==1&&bits==1){const uint8_t *jb,*glob;unsigned jn,gn;
        if(pdf_jbig2_data(id,&jb,&jn,&glob,&gn)){if(!jb2_decode_global(jb,jn,glob,gn,w,h,pdf_image_raw,sizeof pdf_image_raw))return 0;*out=pdf_image_raw;*size=((w+7)/8)*h;return 1;}}
    int wrap,arr;if(!pdf_img_filter(o,&q,&t,&wrap,&arr))return 0;
    int fl=pdf_filter(q,t)==1,lzw=pdf_eq(q,t,"/LZWDecode")||pdf_eq(q,t,"/LZW"),rl=pdf_eq(q,t,"/RunLengthDecode")||pdf_eq(q,t,"/RL");
    int fax=pdf_eq(q,t,"/CCITTFaxDecode")||pdf_eq(q,t,"/CCF");
    if((!fl&&!lzw&&!rl&&!fax)||(arr&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    if(fax)return pdf_fax_stream(id,o,w,h,channels,bits,wrap,out,size);
    int pa,dp=pdf_img_params(o,&q,wrap,&pa);if(dp<0)return 0;if(dp){r=q;if(!pdf_next(&r,&t))return 0;
        if(!pdf_eq(r,t,"null")){
            if(rl||!pdf_eq(r,t,"<<"))return 0;
            const char *keys[]={"/Predictor","/Columns","/Colors","/BitsPerComponent","/EarlyChange"};unsigned *vals[]={&pred,&col,&colors,&bpc,&early};
            for(unsigned i=0;i<5;i++){int rc=pdf_dict(q,keys[i],&r);if(rc!=-1&&(rc||!pdf_getnum(&r,vals[i])||(i==4&&!lzw)))return 0;}
        }
        if(!pdf_value(&q,0)||(pa&&(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))))return 0;
    }
    if(early>1||(pred!=1&&pred!=2&&(pred<10||pred>15))||(pred!=1&&(col!=w||colors!=channels||bpc!=bits)))return 0;
    unsigned row=(w*channels*bits+7)/8,bpp=(channels*bits+7)/8;
    if(!row||!bpp||h>sizeof pdf_image_raw/(row+(pred>=10)))return 0;
    if(pdf_dict(o,"/Length",&q))return 0;r=q;
    if(pdf_ref(&r,&ref)){if(!pdf_obj(ref,&r)||!pdf_getnum(&r,&len))return 0;}else if(!pdf_getnum(&q,&len))return 0;
    if(!pdf_value(&o,0)||!pdf_next(&o,&t)||!pdf_eq(o,t,"stream"))return 0;
    if(o.i<o.n&&o.p[o.i]=='\r'){o.i++;if(o.i>=o.n||o.p[o.i++]!='\n')return 0;}else if(o.i<o.n&&o.p[o.i]=='\n')o.i++;else return 0;
    if(len>o.n-o.i||len>PDF_STREAM)return 0;q=o;q.i+=len;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"endstream"))return 0;
    unsigned n,expected=(row+(pred>=10))*h;
    const uint8_t *data;unsigned dn;if(!pdf_img_payload(o,len,wrap,&data,&dn))return 0;
    int ok=fl?pdf_inflate(data,dn,pdf_image_raw,expected,&n):lzw?pdf_img_lzw(data,dn,pdf_image_raw,expected,&n,early):pdf_img_rle(data,dn,pdf_image_raw,expected,&n);
    if(!ok||n!=expected)return 0;
    if(pred<10){if(pred==2&&!pdf_img_tiff(pdf_image_raw,n,w,h,channels,bits))return 0;*out=pdf_image_raw;*size=n;return 1;}
    unsigned rd=0,wr=0;for(unsigned y=0;y<h;y++){unsigned mode=pdf_image_raw[rd++];if(mode>4)return 0;
        for(unsigned x=0;x<row;x++){unsigned a=x>=bpp?pdf_image_raw[wr-bpp]:0,b=y?pdf_image_raw[wr-row]:0,c=y&&x>=bpp?pdf_image_raw[wr-row-bpp]:0,v=pdf_image_raw[rd++];
            if(mode==1)v+=a;else if(mode==2)v+=b;else if(mode==3)v+=(a+b)/2;else if(mode==4)v+=pdf_paeth(a,b,c);pdf_image_raw[wr++]=(uint8_t)v;}}
    *out=pdf_image_raw;*size=wr;return 1;
}
/* Read literal binary palette strings, including octal escapes and CRLF. */
static int pdf_palette_bytes(pdf_scan q,pdf_tok t,uint8_t *pal,unsigned cap,unsigned *n){
    if(t.b<t.a+2)return 0;unsigned w=0,i=t.a+1,end=t.b-1;
    if(q.p[t.a]=='<'&&q.p[end]=='>'&&q.p[i]!='<'){
        int hi=-1;while(i<end){unsigned c=q.p[i++];if(pdf_ws(c))continue;int h=pdf_hex(c);if(h<0)return 0;
            if(hi<0)hi=h;else{if(w==cap)return 0;pal[w++]=(uint8_t)((hi<<4)|h);hi=-1;}}
        if(hi>=0){if(w==cap)return 0;pal[w++]=(uint8_t)(hi<<4);}
    }else if(q.p[t.a]=='('&&q.p[end]==')'){
        while(i<end){unsigned c=q.p[i++];if(c=='\\'){
            if(i==end)return 0;c=q.p[i++];if(c=='\n')continue;if(c=='\r'){if(i<end&&q.p[i]=='\n')i++;continue;}
            if(c>='0'&&c<='7'){unsigned v=c-'0';for(unsigned k=0;k<2&&i<end&&q.p[i]>='0'&&q.p[i]<='7';k++)v=v*8+q.p[i++]-'0';c=v&255;}
            else if(c=='n')c=10;else if(c=='r')c=13;else if(c=='t')c=9;else if(c=='b')c=8;else if(c=='f')c=12;
        }else if(c=='\r'){if(i<end&&q.p[i]=='\n')i++;c=10;}if(w==cap)return 0;pal[w++]=(uint8_t)c;}
    }else return 0;*n=w;return 1;
}
/* Resolve image color space aliases and indirect objects. Bounded against cycles. */
static unsigned pdf_img_device(pdf_scan q,pdf_tok t){
    if(pdf_eq(q,t,"/DeviceGray"))return 1;if(pdf_eq(q,t,"/DeviceRGB"))return 3;if(pdf_eq(q,t,"/DeviceCMYK"))return 4;return 0;
}
static int pdf_img_space_resolve(pdf_scan *q,int *context){
    for(unsigned depth=0;depth<8;depth++){
        pdf_scan r=*q;unsigned id;pdf_tok t;
        if(pdf_ref(&r,&id)){if(!pdf_obj(id,q))return 0;continue;}
        r=*q;if(!pdf_next(&r,&t))return 0;
        if(pdf_img_device(r,t)||pdf_eq(r,t,"["))return 1;
        if(!pdf_have_image_colors||r.p[t.a]!='/'||t.b-t.a>=128)return 0;
        char key[128];for(unsigned i=0;i<t.b-t.a;i++)key[i]=(char)r.p[t.a+i];key[t.b-t.a]=0;
        if(pdf_dict(pdf_image_colors,key,q))return 0;*context=1;
    }return 0;
}
/* ICC fallback: only device alternates and default [0 1] ranges.
 * Do not claim profile-calibrated colors. No ICC execution or LUT parsing. */
static unsigned pdf_img_base_space(pdf_scan q,int *context,int *approx){
    pdf_tok t;unsigned id,n;pdf_scan o,r;
    if(!pdf_img_space_resolve(&q,context)||!pdf_next(&q,&t))return 0;
    unsigned dev=pdf_img_device(q,t);if(dev)return dev;
    if(!pdf_eq(q,t,"[")||!pdf_next(&q,&t)||!pdf_eq(q,t,"/ICCBased")||!pdf_ref(&q,&id)||!pdf_next(&q,&t)||!pdf_eq(q,t,"]")||!pdf_obj(id,&o)||!pdf_image_num(o,"/N",&n)||(n!=1&&n!=3&&n!=4))return 0;
    /* Require a real stream object, not an arbitrary dictionary. */
    r=o;if(!pdf_value(&r,0)||!pdf_next(&r,&t)||!pdf_eq(r,t,"stream"))return 0;
    int rc=pdf_dict(o,"/Alternate",&r);if(rc!=-1){if(rc||!pdf_img_space_resolve(&r,context)||!pdf_next(&r,&t)||pdf_img_device(r,t)!=n)return 0;}
    rc=pdf_dict(o,"/Range",&r);if(rc!=-1){if(rc||!pdf_next(&r,&t)||!pdf_eq(r,t,"["))return 0;
        for(unsigned i=0;i<n;i++){int a,b;if(!pdf_next(&r,&t)||!pdf_decimal(r,t,&a)||a!=0||!pdf_next(&r,&t)||!pdf_decimal(r,t,&b)||b!=1000)return 0;}
        if(!pdf_next(&r,&t)||!pdf_eq(r,t,"]"))return 0;}
    *approx=1;return n;
}
/* Indexed space can also use an indirect or ICC alternate base. */
static int pdf_image_indexed(pdf_scan q,unsigned *last,unsigned *pc,uint8_t *pal,int *context,int *approx){
    pdf_scan r;pdf_tok t;unsigned id,n;const uint8_t *data;
    if(!pdf_img_space_resolve(&q,context)||!pdf_next(&q,&t)||!pdf_eq(q,t,"[")||!pdf_next(&q,&t)||!pdf_eq(q,t,"/Indexed"))return 0;
    *pc=pdf_img_base_space(q,context,approx);if(!*pc||!pdf_value(&q,0))return 0;
    if(!pdf_getnum(&q,last)||*last>255)return 0;r=q;
    if(pdf_ref(&r,&id)){q=r;if(!pdf_stream_data(id,pdf_image_raw,sizeof pdf_image_raw,&data,&n)||n!=(*last+1)*(*pc))return 0;for(unsigned i=0;i<n;i++)pal[i]=data[i];}
    else if(!pdf_next(&q,&t)||!pdf_palette_bytes(q,t,pal,1024,&n)||n!=(*last+1)*(*pc))return 0;
    return pdf_next(&q,&t)&&pdf_eq(q,t,"]");
}
static unsigned pdf_image_sample(const uint8_t *p,unsigned row,unsigned x,unsigned y,unsigned c,unsigned channels,unsigned bits){
    unsigned b=(x*channels+c)*bits;if(bits==16){const uint8_t *q=p+y*row+b/8;return ((unsigned)q[0]<<8)|q[1];}return (p[y*row+b/8]>>(8-bits-b%8))&((1u<<bits)-1);
}
/* Image masks: bounded dimensions, 8-bit gray soft masks or packed 1-bit
 * explicit masks. Resample to base pixel centers; no arbitrary group masks. */
typedef struct {unsigned id,w,h,bits,invert,keyed,ranges[8];} pdf_mask_desc;
static int pdf_mask_object(unsigned id,unsigned bits,pdf_mask_desc *m){
    pdf_scan r,q;pdf_tok t;unsigned z,a,b;
    if(!id||!pdf_obj(id,&r)||!pdf_image_name(r,"/Subtype","/Image")||!pdf_image_num(r,"/Width",&m->w)||!pdf_image_num(r,"/Height",&m->h)||!m->w||!m->h||m->w>1024||m->h>1024)return 0;
    if(bits==8){if(!pdf_image_name(r,"/ColorSpace","/DeviceGray")||!pdf_image_num(r,"/BitsPerComponent",&z)||(z!=8&&z!=16))return 0;bits=z;
        if(pdf_dict(r,"/ImageMask",&q)!=-1&&!pdf_image_name(r,"/ImageMask","false"))return 0;
    }else{if(!pdf_image_name(r,"/ImageMask","true")||pdf_dict(r,"/ColorSpace",&q)!=-1)return 0;
        if(pdf_dict(r,"/BitsPerComponent",&q)!=-1&&(!pdf_image_num(r,"/BitsPerComponent",&z)||z!=1))return 0;}
    if(pdf_dict(r,"/Matte",&q)!=-1||pdf_dict(r,"/Mask",&q)!=-1||pdf_dict(r,"/SMask",&q)!=-1||pdf_dict(r,"/SMaskInData",&q)!=-1||pdf_dict(r,"/Alternates",&q)!=-1)return 0;
    int rc=pdf_dict(r,"/Decode",&q);m->invert=0;
    if(rc!=-1){if(rc||!pdf_next(&q,&t)||!pdf_eq(q,t,"[")||!pdf_getnum(&q,&a)||!pdf_getnum(&q,&b)||a>1||b>1||a==b||!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))return 0;m->invert=a;}
    m->id=id;m->bits=bits;return 1;
}
static int pdf_image_mask(pdf_scan o,unsigned channels,pdf_mask_desc *m){
    pdf_scan q,r;pdf_tok t;unsigned id;int rc=pdf_dict(o,"/SMask",&q);
    if(rc!=-1){if(rc)return 0;r=q;if(pdf_ref(&r,&id))return pdf_mask_object(id,8,m);if(!pdf_next(&q,&t)||!pdf_eq(q,t,"/None"))return 0;}
    /* A soft mask overrides an ordinary Mask entry. */
    rc=pdf_dict(o,"/Mask",&q);if(rc==-1)return 1;if(rc)return 0;r=q;
    if(pdf_ref(&r,&id))return pdf_mask_object(id,1,m);
    if(!pdf_next(&q,&t)||!pdf_eq(q,t,"["))return 0;
    for(unsigned i=0;i<channels*2;i++){if(!pdf_getnum(&q,&m->ranges[i])||m->ranges[i]>65535||(i%2&&m->ranges[i]<m->ranges[i-1]))return 0;}
    if(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))return 0;m->keyed=1;return 1;
}
static int pdf_mask_apply(const pdf_mask_desc *m,unsigned w,unsigned h,unsigned off){
    const uint8_t *p;unsigned n,stride=(m->w*m->bits+7)/8;
    if(!pdf_image_stream(m->id,m->w,m->h,1,m->bits,&p,&n)||n!=stride*m->h)return 0;
    for(unsigned y=0;y<h;y++){unsigned sy=(2*y+1)*m->h/(2*h);
        for(unsigned x=0;x<w;x++){unsigned sx=(2*x+1)*m->w/(2*w),v;
            if(m->bits==1){unsigned bit=(p[sy*stride+sx/8]>>(7-(sx%8)))&1;v=(bit==m->invert)?255:0;}
            else{v=pdf_image_sample(p,stride,sx,sy,0,1,m->bits);if(m->bits==16)v=(v+128)/257;if(m->invert)v=255-v;}
            pdf_image_opacity[off+y*w+x]=(uint8_t)v;
        }
    }return 1;
}
/* ImageMask XObject: paint zero samples with current nonstroking color;
 * inverse Decode paints ones. Never reuse colored pixels across draws. */
static int pdf_stencil_add(unsigned id,pdf_scan o,pdf_paint *g){
    pdf_mask_desc m={0};const uint8_t *p;unsigned n;
    if(g->fill_bad||!pdf_mask_object(id,1,&m))return 0;
    unsigned count=m.w*m.h,row=(m.w+7)/8,off=pdf_image_used;
    if(count>PDF_IMAGE_PIXELS-off||!pdf_image_stream(id,m.w,m.h,1,1,&p,&n)||n!=row*m.h)return 0;
    unsigned rgb=g->fill,vga=pdf_palette(((rgb>>16)&255)*1000/255,((rgb>>8)&255)*1000/255,(rgb&255)*1000/255);
    for(unsigned y=0;y<m.h;y++)for(unsigned x=0;x<m.w;x++){
        unsigned i=off+y*m.w+x,bit=(p[y*row+x/8]>>(7-x%8))&1;
        pdf_image_rgb[i]=rgb;pdf_image_pixels[i]=(uint8_t)vga;pdf_image_opacity[i]=bit==m.invert?255:0;
    }
    pdf_image_used+=count;
    pdf_images[pdf_image_count++]=(pdf_image){g->ct.e,g->ct.f,g->ct.a,g->ct.d,m.w,m.h,off,pdf_draw_order++,id,g->fill_alpha,1,g->blend,0};return 1;
}
static int pdf_image_add(pdf_scan s,pdf_tok name,pdf_paint *g){
    char key[128];pdf_scan q,o;unsigned id,w,h,bits,channels,n,off,last=0,pc=0,indexed=0;uint8_t pal[1024];const uint8_t *p;
    if(!g->ct.ok||g->clip_bad||!pdf_have_xobjects||pdf_image_count>=PDF_IMAGES||name.b<=name.a||name.b-name.a>=sizeof key||s.p[name.a]!='/')return 0;
    for(unsigned i=0;i<name.b-name.a;i++)key[i]=(char)s.p[name.a+i];key[name.b-name.a]=0;
    if(pdf_dict(pdf_xobjects,key,&q)||!pdf_ref(&q,&id)||!pdf_obj(id,&o)||!pdf_image_name(o,"/Subtype","/Image"))return 0;
    if(pdf_image_name(o,"/ImageMask","true"))return pdf_stencil_add(id,o,g);
    if(!pdf_image_num(o,"/Width",&w)||!pdf_image_num(o,"/Height",&h)||!pdf_image_num(o,"/BitsPerComponent",&bits)||!w||!h||w>1024||h>1024||(bits!=1&&bits!=2&&bits!=4&&bits!=8&&bits!=16))return 0;
    int context=0,approx=0;if(pdf_dict(o,"/ColorSpace",&q))return 0;
    channels=pdf_img_base_space(q,&context,&approx);if(!channels){if(!pdf_image_indexed(q,&last,&pc,pal,&context,&approx))return 0;indexed=1;channels=1;}
    if(indexed&&bits==16)return 0;
    /* Reject unsupported variants rather than rendering them opaque. */
    /* Support binary Decode endpoints independently per device component. */
    unsigned da[4]={0,0,0,0},db[4]={1,1,1,1};int dec=pdf_dict(o,"/Decode",&q);
    if(dec!=-1){pdf_tok t;if(dec||indexed||!pdf_next(&q,&t)||!pdf_eq(q,t,"["))return 0;
        for(unsigned j=0;j<channels;j++)if(!pdf_getnum(&q,&da[j])||!pdf_getnum(&q,&db[j])||da[j]>1||db[j]>1)return 0;
        if(!pdf_next(&q,&t)||!pdf_eq(q,t,"]"))return 0;
    }
    if(pdf_dict(o,"/Alternates",&q)!=-1||pdf_dict(o,"/SMaskInData",&q)!=-1)return 0;
    int mask=pdf_dict(o,"/ImageMask",&q);if(mask!=-1&&(mask||!pdf_image_name(o,"/ImageMask","false")))return 0;
    /* Reuse decoded palette indices for repeated references on the same page. */
    unsigned count=w*h,found=0;pdf_mask_desc md={0};off=0;
    if(!pdf_image_mask(o,channels,&md))return 0;
    if(md.keyed)for(unsigned j=0;j<2*channels;j++)if(md.ranges[j]>((1u<<bits)-1))return 0;
    for(unsigned i=0;i<pdf_image_count;i++)if(!context&&pdf_images[i].id==id){off=pdf_images[i].offset;found=1;break;}
    if(!found){
        unsigned row=(w*channels*bits+7)/8,max=(1u<<bits)-1;
        if(count>PDF_IMAGE_PIXELS-pdf_image_used||row*h>sizeof pdf_image_raw)return 0;
        if(pdf_jpeg_data(id,&p,&n)){if(indexed||channels==4||bits!=8||!pj_decode(p,n,w,h,channels,pdf_image_raw,sizeof pdf_image_raw))return 0;p=pdf_image_raw;}
        else if(pdf_jpx_data(id,&p,&n)){if(indexed||channels==4||bits!=8||dec!=-1||!jpx_render_payload(p,n,w,h,channels,pdf_image_raw,sizeof pdf_image_raw))return 0;p=pdf_image_raw;}
        else if(!pdf_image_stream(id,w,h,channels,bits,&p,&n)||n!=row*h)return 0;
        off=pdf_image_used;
        for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
            unsigned i=y*w+x,samples[4]={0},cv[4]={0};
            for(unsigned j=0;j<channels;j++){samples[j]=pdf_image_sample(p,row,x,y,j,channels,bits);cv[j]=(da[j]*(max-samples[j])+db[j]*samples[j])*255/max;}
            unsigned r=cv[0],v=channels==1?r:cv[1],b=channels==1?r:cv[2];
            /* DeviceCMYK display approximation; no ICC or press calibration. */
            if(channels==4){r=(255-r)*(255-cv[3])/255;v=(255-v)*(255-cv[3])/255;b=(255-b)*(255-cv[3])/255;}
            if(indexed){unsigned k=samples[0]>last?last:samples[0];r=pal[k*pc];v=pc>=3?pal[k*pc+1]:r;b=pc>=3?pal[k*pc+2]:r;if(pc==4){unsigned ink=255-pal[k*pc+3];r=(255-r)*ink/255;v=(255-v)*ink/255;b=(255-b)*ink/255;}}
            pdf_image_rgb[off+i]=(r<<16)|(v<<8)|b;pdf_image_pixels[off+i]=(uint8_t)((!indexed&&channels==1)?(r<40?0:r<134?8:r<211?7:15):pdf_palette(r*1000/255,v*1000/255,b*1000/255));
            if(md.keyed){unsigned hit=1;for(unsigned j=0;j<channels;j++)if(samples[j]<md.ranges[2*j]||samples[j]>md.ranges[2*j+1])hit=0;pdf_image_opacity[off+i]=hit?0:255;}
        }
        if(md.id&&!pdf_mask_apply(&md,w,h,off))return 0;
        pdf_image_used+=count;
    }
    pdf_images[pdf_image_count++]=(pdf_image){g->ct.e,g->ct.f,g->ct.a,g->ct.d,w,h,off,pdf_draw_order++,id,g->fill_alpha,!!(md.id||md.keyed),g->blend,0};if(approx)pdf_pos_warn=1;return 1;
}
