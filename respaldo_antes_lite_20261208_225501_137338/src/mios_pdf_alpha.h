/* Constant opacity from page ExtGState dictionaries. Separable RGB blend subset.
 * Missing keys retain the current graphics state. Unsupported blend/masks
 * remain flagged as partial; do not claim that these are reproduced. */
static pdf_scan pdf_extstates;
static int pdf_have_extstates;
static void pdf_page_extstates(pdf_scan page){
    pdf_have_extstates=0;
    for(unsigned depth=0;depth<25;depth++){
        pdf_scan q,r;unsigned id;int rc=pdf_dict(page,"/Resources",&q);
        if(!rc){if(pdf_deref_dict(&q)&&!pdf_dict(q,"/ExtGState",&r)&&pdf_deref_dict(&r)){pdf_extstates=r;pdf_have_extstates=1;}return;}
        if(rc!=-1||pdf_dict(page,"/Parent",&q)||!pdf_ref(&q,&id)||!pdf_obj(id,&page))return;
    }
}
static int pdf_gs_alpha(pdf_scan state,const char *key,unsigned *a){
    pdf_scan q;pdf_tok t;int v,rc=pdf_dict(state,key,&q);if(rc==-1)return 1;
    if(rc||!pdf_next(&q,&t)||!pdf_decimal(q,t,&v)||v<0||v>1000)return 0;
    *a=(unsigned)v;return 1;
}
static int pdf_gs_normal(pdf_scan state,const char *key,const char *name){
    pdf_scan q;pdf_tok t;int rc=pdf_dict(state,key,&q);
    return rc==-1||(!rc&&pdf_next(&q,&t)&&pdf_eq(q,t,name));
}
/* PDF BM may be a name or a preference array. Choose first supported name. */
static int pdf_blend_name(pdf_scan s,pdf_tok t){
    static const char *names[]={"/Normal","/Multiply","/Screen","/Overlay","/Darken","/Lighten","/HardLight","/Difference","/Exclusion","/ColorDodge","/ColorBurn","/SoftLight","/Hue","/Saturation","/Color","/Luminosity"};
    if(pdf_eq(s,t,"/Compatible"))return 0;
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++)if(pdf_eq(s,t,names[i]))return (int)i;
    return -1;
}
static int pdf_gs_blend(pdf_scan state,unsigned *mode){
    pdf_scan q;pdf_tok t;int rc=pdf_dict(state,"/BM",&q);if(rc==-1)return 1;
    if(rc||!pdf_next(&q,&t))return 0;
    int m=pdf_blend_name(q,t);
    if(pdf_eq(q,t,"[")){int selected=-1,closed=0;while(pdf_next(&q,&t)){if(pdf_eq(q,t,"]")){closed=1;break;}if(q.p[t.a]!='/')return 0;m=pdf_blend_name(q,t);if(selected<0&&m>=0)selected=m;}if(!closed)return 0;m=selected;}
    if(m<0){*mode=0;return 0;}*mode=(unsigned)m;return 1;
}
static int pdf_gs_apply(pdf_scan s,pdf_tok name,pdf_paint *g){
    char key[128];pdf_scan q;unsigned a=g->fill_alpha,b=g->stroke_alpha;
    if(!pdf_have_extstates||name.b<=name.a||name.b-name.a>=sizeof key||s.p[name.a]!='/')return 0;
    for(unsigned i=0;i<name.b-name.a;i++)key[i]=(char)s.p[name.a+i];key[name.b-name.a]=0;
    if(pdf_dict(pdf_extstates,key,&q)||!pdf_deref_dict(&q)||!pdf_gs_alpha(q,"/ca",&a)||!pdf_gs_alpha(q,"/CA",&b))return 0;
    g->fill_alpha=a;g->stroke_alpha=b;
    /* These other parameters affect fidelity, and are not implemented. */
    int ok=pdf_gs_blend(q,&g->blend);
    ok=ok&&pdf_gs_normal(q,"/SMask","/None")&&pdf_gs_normal(q,"/AIS","false")&&pdf_gs_normal(q,"/TK","true")&&pdf_gs_normal(q,"/OP","false")&&pdf_gs_normal(q,"/op","false");
    pdf_scan z;
    const char *unsupported[]={"/LW","/LC","/LJ","/ML","/D","/Font","/TR","/TR2","/HT","/BG","/BG2","/UCR","/UCR2","/OPM"};
    for(unsigned i=0;i<sizeof unsupported/sizeof unsupported[0];i++)if(pdf_dict(q,unsupported[i],&z)!=-1)ok=0;
    return ok;
}
