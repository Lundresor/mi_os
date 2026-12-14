/* Bounded PDF 1.5+ xref and object streams. No repair by scanning arbitrary data. */
static unsigned pdf_ost_ids[PDF_OBJS],pdf_ost_offsets[PDF_OBJS];
static int pdf_xnum(pdf_scan s,const char *k,unsigned *v){pdf_scan q;return !pdf_dict(s,k,&q)&&pdf_getnum(&q,v);}
static int pdf_xname(pdf_scan s,const char *k,const char *name){pdf_scan q;pdf_tok t;return !pdf_dict(s,k,&q)&&pdf_next(&q,&t)&&pdf_eq(q,t,name);}
static int pdf_xend(pdf_scan *s,const char *name){pdf_tok t;return pdf_next(s,&t)&&pdf_eq(*s,t,name);}
static int pdf_xfield(const uint8_t *p,unsigned w,unsigned *out){unsigned v=0;for(unsigned j=0;j<w;j++){if(v>0xffffffu)return 0;v=(v<<8)|p[j];}*out=v;return 1;}
static int pdf_xentry(unsigned id,unsigned typ,unsigned a,unsigned g){
    if(id>=PDF_OBJS||typ>2)return 0;
    if(pdf_xtype[id])return 1; /* newest section takes precedence */
    if(!typ){pdf_xtype[id]=3;return 1;}
    if(!id||!a)return 0;
    if(typ==1){if(a>=pdf_size||g>65535)return 0;pdf_off[id]=a;pdf_gen[id]=g;}
    else{if(a>=PDF_OBJS||g>=PDF_OBJS||a==id)return 0;pdf_off[id]=a;pdf_gen[id]=0;pdf_objindex[id]=g;}
    pdf_xtype[id]=typ;return 1;
}
static unsigned pdf_paeth(unsigned a,unsigned b,unsigned c){int p=(int)a+(int)b-(int)c,pa=p-(int)a,pb=p-(int)b,pc=p-(int)c;if(pa<0)pa=-pa;if(pb<0)pb=-pb;if(pc<0)pc=-pc;return pa<=pb&&pa<=pc?a:pb<=pc?b:c;}
/* xref streams: direct length, no encryption, raw or Flate; PNG and TIFF predictors. */
static int pdf_xdecode(pdf_scan s,unsigned row,const uint8_t **out,unsigned *n){
    pdf_scan q,r;pdf_tok t;unsigned len,pred=1,col=1,colors=1,bits=8;int fl=0;
    if(!pdf_xnum(s,"/Length",&len)||len>PDF_STREAM)return 0;
    int f[2]={0,0};unsigned nf=0;
    int fr=pdf_dict(s,"/Filter",&q);
    if(!fr){if(!pdf_next(&q,&t))return 0;
        if(pdf_eq(q,t,"[")){for(;;){if(!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"]"))break;if(nf==2||!(f[nf]=pdf_filter(q,t)))return 0;nf++;}if(!nf)return 0;}
        else{if(!(f[0]=pdf_filter(q,t)))return 0;nf=1;}
    }else if(fr!=-1)return 0;
    if(nf==2&&(f[0]==1||f[1]!=1))return 0;
    fl=nf&&f[nf-1]==1;
    int dp=pdf_dict(s,"/DecodeParms",&q);
    if(!dp){r=q;if(!pdf_next(&r,&t))return 0;int arr=pdf_eq(r,t,"[");
        if(arr){q=r;if(nf==2&&!pdf_xend(&q,"null"))return 0;r=q;if(!nf||!pdf_next(&r,&t))return 0;}
        else if(nf==2)return 0;
        if(!pdf_eq(r,t,"null")){if(!fl||!pdf_eq(r,t,"<<"))return 0;
            const char *keys[]={"/Predictor","/Columns","/Colors","/BitsPerComponent"};unsigned *vals[]={&pred,&col,&colors,&bits};
            for(unsigned i=0;i<4;i++){pdf_scan z;int k=pdf_dict(q,keys[i],&z);if(k!=-1&&(k||!pdf_getnum(&z,vals[i])))return 0;}
            if(!pdf_value(&q,0))return 0;
        }else q=r;
        if(arr&&!pdf_xend(&q,"]"))return 0;
    }else if(dp!=-1)return 0;
    if(!pdf_value(&s,0)||!pdf_xend(&s,"stream"))return 0;
    if(s.i<s.n&&s.p[s.i]=='\r'){s.i++;if(s.i>=s.n||s.p[s.i++]!='\n')return 0;}else if(s.i<s.n&&s.p[s.i]=='\n')s.i++;else return 0;
    if(len>s.n-s.i)return 0;q=s;q.i+=len;if(!pdf_xend(&q,"endstream")||!pdf_xend(&q,"endobj"))return 0;
    const uint8_t *p=s.p+s.i;unsigned z=len;
    for(unsigned j=0;j<nf;j++){unsigned outlen;uint8_t *dst=j+1<nf?pdf_filter_scratch:pdf_buf;
        if(f[j]==1){if(!pdf_inflate(p,z,dst,PDF_STREAM,&outlen))return 0;}
        else if(!pdf_ascii_decode(p,z,dst,PDF_STREAM,&outlen,f[j]))return 0;
        p=dst;z=outlen;
    }
    if(pred==1){*out=p;*n=z;return 1;}
    /* TIFF horizontal differencing, one 8-bit sample per column. */
    if(pred==2){if(!fl||!row||col!=row||colors!=1||bits!=8||z%row)return 0;
        for(unsigned i=0;i<z;i+=row)for(unsigned j=1;j<row;j++)pdf_buf[i+j]=(uint8_t)(pdf_buf[i+j]+pdf_buf[i+j-1]);
        *out=pdf_buf;*n=z;return 1;}

    if(!fl||pred<10||pred>15||col!=row||!row||colors!=1||bits!=8||z%(row+1))return 0;
    unsigned w=0;for(unsigned i=0;i<z;){unsigned mode=pdf_buf[i++];if(mode>4)return 0;for(unsigned j=0;j<row;j++){unsigned a=j?pdf_buf[w-1]:0,b=w>=row?pdf_buf[w-row]:0,c=j&&w>=row?pdf_buf[w-row-1]:0,v=pdf_buf[i++];if(mode==1)v+=a;else if(mode==2)v+=b;else if(mode==3)v+=(a+b)/2;else if(mode==4)v+=pdf_paeth(a,b,c);pdf_buf[w++]=(uint8_t)v;}}
    *out=pdf_buf;*n=w;return 1;
}
static int pdf_xstream(pdf_scan s){
    pdf_scan q,r;pdf_tok t;unsigned w[3],size,row,n,used=0;const uint8_t *p;
    if(!pdf_xname(s,"/Type","/XRef")||!pdf_xnum(s,"/Size",&size)||!size||size>PDF_OBJS||pdf_dict(s,"/W",&q)||!pdf_xend(&q,"["))return 0;
    for(unsigned i=0;i<3;i++)if(!pdf_getnum(&q,&w[i])||w[i]>8)return 0;
    if(!pdf_xend(&q,"]"))return 0;row=w[0]+w[1]+w[2];if(!row||!pdf_xdecode(s,row,&p,&n))return 0;
    int idx=pdf_dict(s,"/Index",&r);unsigned last=0;if(idx!=-1&&(idx||!pdf_xend(&r,"[")))return 0;
    for(;;){unsigned first=0,count=size;if(idx!=-1){q=r;if(!pdf_next(&q,&t))return 0;if(pdf_eq(q,t,"]"))break;if(!pdf_getnum(&r,&first)||!pdf_getnum(&r,&count))return 0;}
        if(first<last||first>=size||count>size-first||count>(n-used)/row)return 0;last=first+count;
        for(unsigned i=0;i<count;i++){unsigned v[3]={1,0,0};for(unsigned j=0;j<3;j++){if(w[j]&&!pdf_xfield(p+used,w[j],&v[j]))return 0;used+=w[j];}if(!pdf_xentry(first+i,v[0],v[1],v[2]))return 0;}
        if(idx==-1)break;
    }return used==n;
}
static int pdf_xclassic(pdf_scan *s,int apply){pdf_tok t;for(;;){if(!pdf_next(s,&t))return 0;if(pdf_eq(*s,t,"trailer"))return 1;unsigned first,count;if(!pdf_uint(*s,t,&first)||!pdf_getnum(s,&count)||first>=PDF_OBJS||count>PDF_OBJS-first)return 0;for(unsigned i=0;i<count;i++){unsigned off,g;if(!pdf_getnum(s,&off)||!pdf_getnum(s,&g)||!pdf_next(s,&t))return 0;unsigned ty=pdf_eq(*s,t,"n")?1:pdf_eq(*s,t,"f")?0:3;if(ty>1||(apply&&!pdf_xentry(first+i,ty,off,g)))return 0;}}}
static int pdf_xobjects_load(void){
    pdf_pool_used=0;
    for(unsigned id=1;id<PDF_OBJS;id++){if(pdf_xtype[id]!=2||pdf_objlen[id])continue;unsigned c=pdf_off[id],n,first,count;pdf_scan s;const uint8_t *p;
        if(pdf_xtype[c]!=1||!pdf_obj(c,&s)||!pdf_xname(s,"/Type","/ObjStm")||!pdf_xnum(s,"/N",&count)||!count||count>=PDF_OBJS||!pdf_xnum(s,"/First",&first)||!pdf_stream_data(c,pdf_buf,PDF_STREAM,&p,&n)||first>n||n>PDF_OBJPOOL-pdf_pool_used)return 0;
        pdf_scan h={p,first,0};for(unsigned i=0;i<count;i++){unsigned a,b;if(!pdf_getnum(&h,&a)||!pdf_getnum(&h,&b)||!a||a>=PDF_OBJS||b>=n-first||(i&&b<=pdf_ost_offsets[i-1]))return 0;pdf_ost_ids[i]=a;pdf_ost_offsets[i]=b;}pdf_skip(&h);if(h.i!=first)return 0;
        for(unsigned i=0;i<count;i++){unsigned a=pdf_ost_ids[i],start=first+pdf_ost_offsets[i],end=i+1<count?first+pdf_ost_offsets[i+1]:n;if(pdf_xtype[a]!=2||pdf_off[a]!=c)continue;if(pdf_objindex[a]!=i||pdf_objlen[a]||end<=start)return 0;
            pdf_scan v={p+start,end-start,0};if(!pdf_value(&v,0))return 0;pdf_skip(&v);if(v.i!=v.n)return 0;pdf_objstart[a]=pdf_pool_used+start;pdf_objlen[a]=end-start;}
        if(!pdf_objlen[id])return 0;for(unsigned i=0;i<n;i++)pdf_objpool[pdf_pool_used+i]=p[i];pdf_pool_used+=n;
    }return 1;
}
/* Only recognize explicit xref markers, never scan arbitrary object data. */
static int pdf_xmarker(const uint8_t *b,unsigned n,unsigned off){
    if(off>=n)return 0;pdf_scan s={b,n,off};pdf_tok t;unsigned id,g;
    if(!pdf_next(&s,&t))return 0;if(pdf_eq(s,t,"xref"))return 1;
    return pdf_uint(s,t,&id)&&id&&id<PDF_OBJS&&pdf_getnum(&s,&g)&&g<=65535&&pdf_xend(&s,"obj")&&pdf_xname(s,"/Type","/XRef");
}
static unsigned pdf_header_shift(const uint8_t *b,unsigned n){
    unsigned i=0;int bom=0;
    while(i<1024&&i<n){if(pdf_ws(b[i])){i++;continue;}
        if(!bom&&n-i>=3&&b[i]==0xef&&b[i+1]==0xbb&&b[i+2]==0xbf){bom=1;i+=3;continue;}break;}
    return i;
}
static int pdf_open_strict(const uint8_t *b,unsigned n,const char *pass){
    pdf_sec_clear();pdf_recovered=pdf_recovery_missing=0;
    pdf_error="PDF no compatible o danado (referencias xref).";pdf_data=b;pdf_size=n;pdf_count=0;pdf_pool_used=0;
    for(unsigned i=0;i<PDF_OBJS;i++)pdf_off[i]=pdf_gen[i]=pdf_seen[i]=pdf_xtype[i]=pdf_objlen[i]=0;
    unsigned shift=pdf_header_shift(b,n);
    if(shift>1024||n-shift<16||b[shift]!='%'||b[shift+1]!='P'||b[shift+2]!='D'||b[shift+3]!='F'||b[shift+4]!='-')return 0;
    unsigned x=0,found=0,root=0,rootgen=0,visited[32],nv=0;pdf_scan enc={0};
    for(unsigned i=n-9;i>0&&n-i<65536;i--){const char *m="startxref";unsigned j=0;while(j<9&&b[i+j]==(uint8_t)m[j])j++;if(j==9){pdf_scan p={b,n,i+9};if(!pdf_getnum(&p,&x)||x>=n)return 0;found=1;break;}}if(!found)return 0;
    if(shift&&!pdf_xmarker(b,n,x)){
        if(x>=n-shift||!pdf_xmarker(b+shift,n-shift,x))return 0;
        b+=shift;n-=shift;pdf_data=b;pdf_size=n;
    }
    for(;;){if(nv==32||x>=n)return 0;for(unsigned i=0;i<nv;i++)if(visited[i]==x)return 0;visited[nv++]=x;pdf_scan s={b,n,x},q;pdf_tok t;if(!pdf_next(&s,&t))return 0;
        if(pdf_eq(s,t,"xref")){
            pdf_scan classic=s; /* locate trailer without committing entries */
            if(!pdf_xclassic(&s,0))return 0;
            int hybrid=pdf_dict(s,"/XRefStm",&q);
            if(hybrid!=-1){
                unsigned h,id,g;pdf_tok ht;
                pdf_error="PDF no compatible (xref hibrida invalida).";
                if(hybrid||!pdf_getnum(&q,&h)||!h||h>=n||nv==32)return 0;
                for(unsigned i=0;i<nv;i++)if(visited[i]==h)return 0;visited[nv++]=h;
                pdf_scan hs={b,n,h},hq;
                if(!pdf_next(&hs,&ht)||!pdf_uint(hs,ht,&id)||!id||id>=PDF_OBJS||!pdf_getnum(&hs,&g)||g>65535||!pdf_xend(&hs,"obj"))return 0;
                if(pdf_dict(hs,"/Encrypt",&hq)!=-1){pdf_error="PDF cifrado no compatible.";return 0;}
                if(pdf_dict(hs,"/XRefStm",&hq)!=-1||!pdf_xstream(hs))return 0;
                /* Supplement wins over the classic entries in this revision.
                   Already loaded newer revisions still win. Follow Prev only in the classic trailer. */
            }
            if(!pdf_xclassic(&classic,1))return 0;
        }else{unsigned id,g;if(!pdf_uint(s,t,&id)||!id||id>=PDF_OBJS||!pdf_getnum(&s,&g)||g>65535||!pdf_xend(&s,"obj")||!pdf_xstream(s))return 0;
            if(pdf_dict(s,"/XRefStm",&q)!=-1)return 0;
        }
        int er=pdf_dict(s,"/Encrypt",&q);if(er!=-1){
            pdf_sec_status=2;pdf_error="PDF cifrado: solo xref clasica sin revisiones.";
            pdf_scan first={b,n,x};pdf_tok marker;
            if(er||nv!=1||!pdf_next(&first,&marker)||!pdf_eq(first,marker,"xref")||pdf_dict(s,"/Prev",&q)!=-1||pdf_dict(s,"/XRefStm",&q)!=-1)return 0;enc=s;
        }
        int rr=pdf_dict(s,"/Root",&q);if(rr!=-1){unsigned a,g;if(rr||!pdf_getnum(&q,&a)||!a||a>=PDF_OBJS||!pdf_getnum(&q,&g)||g>65535||!pdf_xend(&q,"R"))return 0;if(!root){root=a;rootgen=g;}}
        int pr=pdf_dict(s,"/Prev",&q);if(pr==-1)break;if(pr||!pdf_getnum(&q,&x)||!x)return 0;
    }
    if(enc.p&&!pdf_sec_unlock(enc,pass))return 0;
    pdf_error="PDF no compatible (objetos comprimidos o limite alcanzado).";if(!pdf_xobjects_load())return 0;
    pdf_error="PDF no compatible o danado (arbol de paginas).";pdf_scan s,q;if(!root||pdf_gen[root]!=rootgen||!pdf_obj(root,&s)||pdf_dict(s,"/Pages",&q)||!pdf_ref(&q,&pdf_root)||!pdf_walk(pdf_root,0)||!pdf_count)return 0;pdf_error=0;return 1;
}

#include "mios_pdf_recovery.h"
static int pdf_open_pass(const uint8_t *b,unsigned n,const char *pass){
    int ok=pdf_open_strict(b,n,pass);if(pdf_sec_status||pass)return ok;
    if(ok){int bad=0;pdf_scan q;for(unsigned id=1;id<PDF_OBJS;id++)if(pdf_xtype[id]==1&&!pdf_obj(id,&q)){bad=1;break;}if(!bad)return 1;}
    if(pdf_repair_classic(b,n))return 1;
    if(ok)return pdf_open_strict(b,n,pass);
    pdf_count=0;return 0;
}
static int pdf_open(const uint8_t *b,unsigned n){return pdf_open_pass(b,n,0);}
