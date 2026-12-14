/* Conservative read-only repair of a single classic PDF revision.
 * Never look for object headers inside a string, comment or stream. */
static int pr_ref_raw(pdf_scan *s,unsigned *id,unsigned *gen){
    pdf_scan q=*s;if(!pdf_getnum(&q,id)||!*id||*id>=PDF_OBJS||!pdf_getnum(&q,gen)||*gen>65535||!pdf_xend(&q,"R"))return 0;*s=q;return 1;
}
static int pr_walk(unsigned id,unsigned depth){
    pdf_scan s,q,a;pdf_tok t;unsigned list,gen;
    if(depth>24||id>=PDF_OBJS||pdf_seen[id]||!pdf_obj(id,&s))return 0;
    pdf_seen[id]=1;
    if(pdf_xname(s,"/Type","/Page")){if(pdf_count>=PDF_PAGES)return 0;pdf_pages[pdf_count++]=id;return 1;}
    if(!pdf_xname(s,"/Type","/Pages")||pdf_dict(s,"/Kids",&q))return 0;
    a=q;if(pr_ref_raw(&a,&list,&gen)){if(pdf_gen[list]!=gen||!pdf_obj(list,&q))return 0;}
    if(!pdf_xend(&q,"["))return 0;
    for(unsigned k=0;k<PDF_OBJS;k++){
        a=q;if(!pdf_next(&a,&t))return 0;if(pdf_eq(a,t,"]"))return 1;
        if(!pr_ref_raw(&q,&list,&gen))return 0;
        if(!pdf_xtype[list]){pdf_recovery_missing++;continue;}
        if(pdf_gen[list]!=gen||!pr_walk(list,depth+1))return 0;
    }return 0;
}
static int pr_trailer(pdf_scan *s,unsigned *root,unsigned *gen){
    pdf_tok t;unsigned seen=0;
    if(!pdf_xend(s,"<<"))return 0;
    while(pdf_next(s,&t)){
        if(pdf_eq(*s,t,">>"))return seen==1;
        if(s->p[t.a]!='/')return 0;
        for(unsigned k=t.a;k<t.b;k++)if(s->p[k]=='#')return 0; /* reject escaped names in trailer */
        if(pdf_eq(*s,t,"/Encrypt")||pdf_eq(*s,t,"/Prev")||pdf_eq(*s,t,"/XRefStm"))return 0;
        if(pdf_eq(*s,t,"/Root")){if(seen++||!pr_ref_raw(s,root,gen))return 0;}
        else if(!pdf_value(s,0))return 0;
    }return 0;
}
static int pdf_repair_classic(const uint8_t *b,unsigned n){
    unsigned shift=pdf_header_shift(b,n),root=0,gen=0,count=0;pdf_tok t;pdf_scan q,v,a;
    pdf_error="PDF danado: recuperacion no segura o no compatible.";
    if(n>32u*1024u*1024u||n-shift<16||b[shift]!='%'||b[shift+1]!='P'||b[shift+2]!='D'||b[shift+3]!='F'||b[shift+4]!='-')return 0;
    pdf_data=b;pdf_size=n;pdf_count=pdf_pool_used=pdf_recovery_missing=0;
    for(unsigned i=0;i<PDF_OBJS;i++)pdf_off[i]=pdf_gen[i]=pdf_seen[i]=pdf_xtype[i]=pdf_objlen[i]=0;
    q=(pdf_scan){b,n,shift};int table=0;
    while(pdf_next(&q,&t)){
        if(pdf_eq(q,t,"trailer"))break;
        if(pdf_eq(q,t,"xref")){
            if(table)return 0;table=1;
            unsigned k;for(k=0;k<PDF_OBJS*8u;k++){
                a=q;if(!pdf_next(&a,&t))return 0;if(pdf_eq(a,t,"trailer"))break;
                unsigned num;if(!pdf_uint(a,t,&num)&&!pdf_eq(a,t,"n")&&!pdf_eq(a,t,"f"))return 0;q=a;
            }if(k==PDF_OBJS*8u)return 0;continue;
        }
        unsigned off=t.a,id,g,len;
        if(table||!pdf_uint(q,t,&id)||!id||id>=PDF_OBJS||pdf_xtype[id]||!pdf_getnum(&q,&g)||g>65535||!pdf_xend(&q,"obj"))return 0;
        v=q;
        if(!pdf_value(&q,0))return 0;
        if(pdf_xname(v,"/Type","/XRef")||pdf_xname(v,"/Type","/ObjStm")||pdf_xname(v,"/Filter","/Standard"))return 0;
        if(!pdf_next(&q,&t))return 0;
        if(pdf_eq(q,t,"stream")){
            if(pdf_dict(v,"/Length",&a)||!pdf_getnum(&a,&len))return 0;
            /* Refuse indirect lengths: scanning for endstream inside binary data is unsafe. */
            if(!pdf_next(&a,&t)||!(pdf_eq(a,t,">>")||a.p[t.a]=='/'))return 0;
            if(q.i<n&&b[q.i]=='\r'){q.i++;if(q.i<n&&b[q.i]=='\n')q.i++;}
            else if(q.i<n&&b[q.i]=='\n')q.i++;else return 0;
            if(len>n-q.i)return 0;q.i+=len;
            if(!pdf_xend(&q,"endstream")||!pdf_xend(&q,"endobj"))return 0;
        }else if(!pdf_eq(q,t,"endobj"))return 0;
        pdf_off[id]=off;pdf_gen[id]=g;pdf_xtype[id]=1;count++;
    }
    if(!count||!pr_trailer(&q,&root,&gen))return 0;
    /* A final trailer must be present; do not guess if encryption or revisions are unknown. */
    a=q;if(pdf_next(&a,&t)){unsigned ignored;if(!pdf_eq(a,t,"startxref")||!pdf_getnum(&a,&ignored))return 0;pdf_skip(&a);if(a.i!=n)return 0;}
    if(pdf_gen[root]!=gen||!pdf_obj(root,&v)||!pdf_xname(v,"/Type","/Catalog")||pdf_dict(v,"/Pages",&a)||!pdf_ref(&a,&pdf_root)||!pr_walk(pdf_root,0)||!pdf_count)return 0;
    pdf_recovered=1;pdf_error=0;return 1;
}
