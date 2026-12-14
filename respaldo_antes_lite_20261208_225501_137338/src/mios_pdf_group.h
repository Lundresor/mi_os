/* Isolated RGB transparency-group subset: nested axis-aligned filled rectangles, images and simple Helvetica text,
 * constant alpha, RGB internal blend. Reject unsupported forms atomically. */
#define PDF_GROUPS 8u
#define PDF_GROUP_RECTS 64u
#define PDF_GROUP_DEPTH 3u
static struct {int x1,y1,x2,y2;unsigned color,alpha,blend,child,image,text_n;int text_emx,text_emy;uint8_t text[128];} pdf_group_rects[PDF_GROUPS][PDF_GROUP_RECTS];
typedef struct {int x1,y1,x2,y2;unsigned order,alpha,blend,n,level;} pdf_group;
static pdf_group pdf_groups[PDF_GROUPS];
static unsigned pdf_group_count;
static uint8_t pdf_group_buf[PDF_GROUP_DEPTH][65536];
static unsigned pdf_group_path[PDF_GROUP_DEPTH];
static int pdf_group_bool(pdf_scan s,const char *key,int def,int want){pdf_scan q;pdf_tok t;int rc=pdf_dict(s,key,&q);return rc==-1?def==want:!rc&&pdf_next(&q,&t)&&pdf_eq(q,t,want?"true":"false");}
/* Strict ASCII text subset. Standard Helvetica with explicit WinAnsi encoding,
 * no custom widths or embedded font. Other fonts remain unsupported here. */
static int pdf_group_font(pdf_scan s,pdf_tok name,pdf_scan fonts){
    char key[96];pdf_scan f,q;unsigned len=name.b-name.a;
    if(!len||len>=sizeof key||s.p[name.a]!='/')return 0;
    for(unsigned i=0;i<len;i++)key[i]=(char)s.p[name.a+i];key[len]=0;
    return !pdf_dict(fonts,key,&f)&&pdf_deref_dict(&f)&&pdf_image_name(f,"/Subtype","/Type1")&&pdf_image_name(f,"/BaseFont","/Helvetica")&&pdf_image_name(f,"/Encoding","/WinAnsiEncoding")&&pdf_dict(f,"/Widths",&q)==-1&&pdf_dict(f,"/FontDescriptor",&q)==-1&&pdf_dict(f,"/ToUnicode",&q)==-1;
}
static int pdf_group_ascii(pdf_scan s,pdf_tok t,uint8_t *out,unsigned *n){
    unsigned i=t.a+1,end=t.b-1,w=0;int hex=s.p[t.a]=='<',hi=-1;
    if(t.b<=t.a+1||(!hex&&s.p[t.a]!='('))return 0;
    if(hex&&s.p[t.a+1]=='<')return 0;
    while(i<end){unsigned c=s.p[i++];
        if(hex){if(pdf_ws(c))continue;int h=pdf_hex(c);if(h<0)return 0;if(hi<0){hi=h;continue;}c=(unsigned)(hi*16+h);hi=-1;}
        else if(c=='\\'){if(i==end)return 0;c=s.p[i++];if(c=='\n')continue;if(c=='\r'){if(i<end&&s.p[i]=='\n')i++;continue;}if(c>='0'&&c<='7'){unsigned v=c-'0';for(unsigned j=0;j<2&&i<end&&s.p[i]>='0'&&s.p[i]<='7';j++)v=v*8+s.p[i++]-'0';c=v&255;}else if(c!='('&&c!=')'&&c!='\\')return 0;}
        if(c<32||c>126||w==128)return 0;out[w++]=(uint8_t)c;
    }
    if(hi>=0){unsigned c=(unsigned)hi*16;if(c<32||c>126||w==128)return 0;out[w++]=(uint8_t)c;}
    *n=w;return 1;
}
/* Standard Helvetica advances in thousandths of an em (ASCII/WinAnsi). */
static unsigned pdf_group_width(unsigned c){
    static const uint16_t width[]={278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584};return c>=32&&c<=126?width[c-32]:0;
}
static int pdf_group_parse(pdf_scan s,pdf_tok name,pdf_paint *outer,pdf_scan xobjects,unsigned level){
    char key[128];pdf_scan q,o,gr,res,ext;unsigned id,n;const uint8_t *p;pdf_tok t;
    if(!outer->ct.ok||outer->clip_bad||outer->fill_bad||level>=PDF_GROUP_DEPTH||pdf_group_count>=PDF_GROUPS||name.b<=name.a||name.b-name.a>=sizeof key||s.p[name.a]!='/')return 0;
    for(unsigned i=0;i<name.b-name.a;i++)key[i]=(char)s.p[name.a+i];key[name.b-name.a]=0;
    if(pdf_dict(xobjects,key,&q)||!pdf_ref(&q,&id)||!pdf_obj(id,&o)||!pdf_image_name(o,"/Subtype","/Form"))return 0;
    for(unsigned i=0;i<level;i++)if(pdf_group_path[i]==id)return 0;pdf_group_path[level]=id;
    if(pdf_dict(o,"/Group",&gr)||!pdf_deref_dict(&gr)||!pdf_image_name(gr,"/S","/Transparency")||!pdf_group_bool(gr,"/I",0,1)||!pdf_group_bool(gr,"/K",0,0)||!pdf_image_name(gr,"/CS","/DeviceRGB"))return 0;
    int box[4];if(pdf_box_read(o,"/BBox",box))return 0;
    pdf_paint g=*outer;g.fill_alpha=g.stroke_alpha=1000;g.blend=0;
    int rc=pdf_dict(o,"/Matrix",&q);if(rc!=-1){pdf_tok h[6];pdf_axis m;if(rc||!pdf_array(&q))return 0;for(unsigned i=0;i<6;i++)if(!pdf_next(&q,&h[i]))return 0;if(!pdf_next(&q,&t)||!pdf_eq(q,t,"]")||!pdf_matrix(q,h,&m))return 0;g.ct=pdf_compose(g.ct,m);if(!g.ct.ok)return 0;}
    unsigned gi=pdf_group_count;pdf_group a={pdf_pos_add(g.ct.e,pdf_mul(g.ct.a,box[0])),pdf_pos_add(g.ct.f,pdf_mul(g.ct.d,box[1])),pdf_pos_add(g.ct.e,pdf_mul(g.ct.a,box[2])),pdf_pos_add(g.ct.f,pdf_mul(g.ct.d,box[3])),pdf_draw_order,outer->fill_alpha,outer->blend,0,level};
    if(a.x2<=a.x1||a.y2<=a.y1)return 0;
    if(pdf_dict(o,"/Resources",&res)||!pdf_deref_dict(&res))return 0;
    pdf_scan childx;int haschild=!pdf_dict(res,"/XObject",&childx)&&pdf_deref_dict(&childx);
    pdf_scan childcolors={0};int hascolors=!pdf_dict(res,"/ColorSpace",&childcolors)&&pdf_deref_dict(&childcolors);
    int hasext=!pdf_dict(res,"/ExtGState",&ext)&&pdf_deref_dict(&ext);
    pdf_scan fonts;int hasfonts=!pdf_dict(res,"/Font",&fonts)&&pdf_deref_dict(&fonts);
    if(!pdf_stream_data(id,pdf_group_buf[level],sizeof pdf_group_buf[level],&p,&n)||n>sizeof pdf_group_buf[level])return 0;
    pdf_group_count++; /* reserve parent before children; caller rolls back on failure */
    pdf_scan c={p,n,0};pdf_tok h[6];unsigned nh=0,depth=0,steps=0;pdf_paint stack[16];int pending=0,rect[4],in=0,em=0,leading=0;pdf_axis tm=pdf_identity(),lm=pdf_identity();
    while(pdf_next(&c,&t)){
        if(++steps>4096)return 0;
        int v[6];
        if(pdf_decimal(c,t,&v[0])||c.p[t.a]=='/'||(in&&(c.p[t.a]=='('||c.p[t.a]=='<'))){if(nh==6)return 0;h[nh++]=t;continue;}
        if(pdf_eq(c,t,"BT")&&nh==0&&!pending&&!in){in=1;em=0;leading=0;tm=lm=pdf_identity();}
        else if(in&&pdf_eq(c,t,"ET")&&nh==0){in=0;}
        else if(in&&pdf_eq(c,t,"Tf")&&nh==2&&hasfonts){if(!pdf_group_font(c,h[0],fonts)||!pdf_decimal(c,h[1],&em)||em<=0||em>1000000)return 0;}
        else if(in&&pdf_eq(c,t,"Tm")&&nh==6){if(!pdf_matrix(c,h,&tm))return 0;lm=tm;}
        else if(in&&pdf_eq(c,t,"TL")&&nh==1){if(!pdf_decimal(c,h[0],&leading))return 0;}
        else if(in&&pdf_eq(c,t,"T*")&&nh==0){lm.f=pdf_pos_add(lm.f,pdf_mul(lm.d,-leading));tm=lm;}
        else if(in&&(pdf_eq(c,t,"Td")||pdf_eq(c,t,"TD"))&&nh==2){if(!pdf_decimal(c,h[0],&v[0])||!pdf_decimal(c,h[1],&v[1]))return 0;if(pdf_eq(c,t,"TD"))leading=-v[1];lm.e=pdf_pos_add(lm.e,pdf_mul(lm.a,v[0]));lm.f=pdf_pos_add(lm.f,pdf_mul(lm.d,v[1]));tm=lm;}
        else if(in&&pdf_eq(c,t,"Tj")&&nh==1&&em){
            if(a.n==PDF_GROUP_RECTS)return 0;unsigned j=a.n++,len;
            if(!pdf_group_ascii(c,h[0],pdf_group_rects[gi][j].text,&len))return 0;
            if(!len){a.n--;nh=0;continue;}
            pdf_axis m=pdf_compose(g.ct,tm);if(!m.ok)return 0;
            int ex=pdf_mul(m.a,em),ey=pdf_mul(m.d,em);if(ex<=0||ey<=0)return 0;
            pdf_group_rects[gi][j].x1=m.e;pdf_group_rects[gi][j].y1=m.f;
            pdf_group_rects[gi][j].text_emx=ex;pdf_group_rects[gi][j].text_emy=ey;
            pdf_group_rects[gi][j].color=g.fill;pdf_group_rects[gi][j].alpha=g.fill_alpha;pdf_group_rects[gi][j].blend=g.blend;
            pdf_group_rects[gi][j].child=pdf_group_rects[gi][j].image=pdf_group_rects[gi][j].text_n=0;pdf_group_rects[gi][j].text_n=len;
            int advance=0;for(unsigned k=0;k<len;k++)advance=pdf_pos_add(advance,pdf_mul(em,(int)pdf_group_width(pdf_group_rects[gi][j].text[k])));
            tm.e=pdf_pos_add(tm.e,pdf_mul(tm.a,advance));
        }
        else if(in&&!(pdf_eq(c,t,"rg")||pdf_eq(c,t,"g")||pdf_eq(c,t,"gs")))return 0;
        else if(pdf_eq(c,t,"q")&&nh==0&&!pending){if(depth==16)return 0;stack[depth++]=g;}
        else if(pdf_eq(c,t,"Q")&&nh==0&&!pending){if(!depth)return 0;g=stack[--depth];}
        else if(pdf_eq(c,t,"cm")&&nh==6&&!pending){pdf_axis m;if(!pdf_matrix(c,h,&m))return 0;g.ct=pdf_compose(g.ct,m);if(!g.ct.ok)return 0;}
        else if((pdf_eq(c,t,"rg")&&nh==3)||(pdf_eq(c,t,"g")&&nh==1)){for(unsigned i=0;i<nh;i++)if(!pdf_decimal(c,h[i],&v[i])||v[i]<0||v[i]>1000)return 0;g.fill=nh==1?pdf_color(v[0],v[0],v[0]):pdf_color(v[0],v[1],v[2]);}
        else if(pdf_eq(c,t,"gs")&&nh==1&&hasext){pdf_scan old=pdf_extstates;int have=pdf_have_extstates;pdf_extstates=ext;pdf_have_extstates=1;int ok=pdf_gs_apply(c,h[0],&g);pdf_extstates=old;pdf_have_extstates=have;if(!ok)return 0;}
        else if(pdf_eq(c,t,"Do")&&nh==1&&!pending&&haschild){if(a.n==PDF_GROUP_RECTS)return 0;unsigned j=a.n++,image=pdf_image_count,child=pdf_group_count;
            pdf_scan saved=pdf_xobjects;unsigned have=pdf_have_xobjects,order=pdf_draw_order;pdf_xobjects=childx;pdf_have_xobjects=1;
            pdf_scan savedcolors=pdf_image_colors;unsigned hc=pdf_have_image_colors;pdf_image_colors=childcolors;pdf_have_image_colors=hascolors;
            int ok=pdf_image_add(c,h[0],&g);pdf_image_colors=savedcolors;pdf_have_image_colors=hc;pdf_xobjects=saved;pdf_have_xobjects=have;pdf_draw_order=order;
            pdf_group_rects[gi][j].child=pdf_group_rects[gi][j].image=pdf_group_rects[gi][j].text_n=0;
            if(ok){pdf_images[image].group=gi+1;pdf_group_rects[gi][j].image=image+1;}
            else {if(!pdf_group_parse(c,h[0],&g,childx,level+1))return 0;pdf_group_rects[gi][j].child=child+1;}}
        else if(pdf_eq(c,t,"re")&&nh==4&&!pending){for(unsigned i=0;i<4;i++)if(!pdf_decimal(c,h[i],&v[i]))return 0;rect[0]=pdf_pos_add(g.ct.e,pdf_mul(g.ct.a,v[0]));rect[1]=pdf_pos_add(g.ct.f,pdf_mul(g.ct.d,v[1]));rect[2]=pdf_pos_add(g.ct.e,pdf_mul(g.ct.a,pdf_pos_add(v[0],v[2])));rect[3]=pdf_pos_add(g.ct.f,pdf_mul(g.ct.d,pdf_pos_add(v[1],v[3])));pending=1;}
        else if((pdf_eq(c,t,"f")||pdf_eq(c,t,"F")||pdf_eq(c,t,"f*"))&&nh==0&&pending){if(a.n==PDF_GROUP_RECTS)return 0;unsigned j=a.n++;pdf_group_rects[gi][j].x1=rect[0];pdf_group_rects[gi][j].y1=rect[1];pdf_group_rects[gi][j].x2=rect[2];pdf_group_rects[gi][j].y2=rect[3];pdf_group_rects[gi][j].color=g.fill;pdf_group_rects[gi][j].alpha=g.fill_alpha;pdf_group_rects[gi][j].blend=g.blend;pdf_group_rects[gi][j].child=pdf_group_rects[gi][j].image=pdf_group_rects[gi][j].text_n=0;pending=0;}
        else return 0;
        nh=0;
    }
    if(c.i!=n||depth||pending||nh||in)return 0;
    pdf_groups[gi]=a;return 1;
}

/* Append text only after the complete group has been accepted. */
static void pdf_group_extract(unsigned gi){
    for(unsigned i=0;i<pdf_groups[gi].n;i++){
        unsigned child=pdf_group_rects[gi][i].child,n=pdf_group_rects[gi][i].text_n;
        if(child)pdf_group_extract(child-1);
        if(n){pdf_break();for(unsigned j=0;j<n;j++)pdf_put(pdf_group_rects[gi][i].text[j]);pdf_break();}
    }
}
static int pdf_group_form(pdf_scan s,pdf_tok name,pdf_paint *outer){
    if(!pdf_have_xobjects)return 0;
    unsigned before=pdf_group_count,images=pdf_image_count,used=pdf_image_used,order=pdf_draw_order;
    if(!pdf_group_parse(s,name,outer,pdf_xobjects,0)){pdf_group_count=before;pdf_image_count=images;pdf_image_used=used;pdf_draw_order=order;return 0;}
    pdf_group_extract(before);pdf_draw_order++;return 1;
}
