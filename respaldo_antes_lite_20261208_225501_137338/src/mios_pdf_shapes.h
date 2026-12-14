/* Bounded PDF straight-path subset; coordinates in 1/1000 user units. */
#define PDF_SHAPES 1024u
#define PDF_SEGMENTS 256u
typedef struct {int x1,y1,x2,y2,width;unsigned color,fill,order,alpha,blend;} pdf_shape;
static pdf_shape pdf_shapes[PDF_SHAPES];
static unsigned pdf_shape_count,pdf_draw_order,pdf_text_color,pdf_text_alpha,pdf_text_blend;
typedef struct {pdf_axis ct;int width;unsigned stroke,fill;int clip_bad,stroke_bad,fill_bad;unsigned stroke_alpha,fill_alpha,blend;} pdf_paint;
typedef struct {int x1,y1,x2,y2;} pdf_seg;
typedef struct {pdf_seg seg[PDF_SEGMENTS];unsigned n;int x,y,sx,sy,have,bad,rect,clip;} pdf_path;
static unsigned pdf_palette(int r,int g,int b){
    static const unsigned char pal[16][3]={{0,0,0},{5,12,27},{8,34,26},{8,38,48},{47,12,14},{36,16,43},{52,35,9},{42,46,50},{18,22,28},{18,36,63},{18,58,35},{20,55,60},{63,26,20},{58,34,62},{63,55,25},{63,63,63}};
    unsigned best=0;int dist=2147483647;
    r=r<0?0:r>1000?1000:r;g=g<0?0:g>1000?1000:g;b=b<0?0:b>1000?1000:b;
    r=r*63/1000;g=g*63/1000;b=b*63/1000;
    for(unsigned i=0;i<16;i++){int a=r-pal[i][0],c=g-pal[i][1],d=b-pal[i][2],v=a*a+c*c+d*d;if(v<dist){dist=v;best=i;}}return best;
}
/* Store document colors as RGB; quantize only at the VGA output. */
static unsigned pdf_color(int r,int g,int b){
    r=r<0?0:r>1000?1000:r;g=g<0?0:g>1000?1000:g;b=b<0?0:b>1000?1000:b;
    return ((unsigned)(r*255/1000)<<16)|((unsigned)(g*255/1000)<<8)|(unsigned)(b*255/1000);
}
static void pdf_path_clear(pdf_path *p){p->n=0;p->have=p->bad=p->rect=p->clip=0;}
static void pdf_path_move(pdf_path*p,pdf_axis m,int x,int y){if(!m.ok){p->bad=1;return;}p->x=p->sx=pdf_pos_add(m.e,pdf_mul(m.a,x));p->y=p->sy=pdf_pos_add(m.f,pdf_mul(m.d,y));p->have=1;}
static void pdf_path_line_abs(pdf_path*p,int x,int y){if(!p->have||p->n==PDF_SEGMENTS){p->bad=1;return;}p->seg[p->n++]=(pdf_seg){p->x,p->y,x,y};p->x=x;p->y=y;}
static void pdf_path_line(pdf_path*p,pdf_axis m,int x,int y){if(!m.ok){p->bad=1;return;}pdf_path_line_abs(p,pdf_pos_add(m.e,pdf_mul(m.a,x)),pdf_pos_add(m.f,pdf_mul(m.d,y)));}
static void pdf_path_close(pdf_path*p){if(!p->have){p->bad=1;return;}if(p->x!=p->sx||p->y!=p->sy)pdf_path_line_abs(p,p->sx,p->sy);}
static void pdf_shape_add(pdf_seg s,int width,unsigned color,unsigned fill,unsigned alpha,unsigned blend){if(pdf_shape_count==PDF_SHAPES){pdf_pos_warn=1;return;}pdf_shapes[pdf_shape_count++]=(pdf_shape){s.x1,s.y1,s.x2,s.y2,width,color,fill,pdf_draw_order++,alpha,blend};}
static void pdf_path_paint(pdf_path*p,pdf_paint *g,int fill,int stroke,int close){
    if(close)pdf_path_close(p);
    if(p->clip){g->clip_bad=1;pdf_pos_warn=1;}
    if(p->bad||g->clip_bad){pdf_pos_warn=1;pdf_path_clear(p);return;}
    if(fill){if(p->rect&&p->n==4&&!g->fill_bad)pdf_shape_add((pdf_seg){p->seg[0].x1,p->seg[0].y1,p->seg[1].x2,p->seg[1].y2},0,g->fill,1,g->fill_alpha,g->blend);else if(p->n)pdf_pos_warn=1;}
    if(stroke){if((g->stroke_alpha<1000||g->blend)&&p->n>1)pdf_pos_warn=1; /* joins may composite twice */
        if(g->stroke_bad||!g->ct.ok)pdf_pos_warn=1;else {int width=pdf_mul(g->width,g->ct.a>g->ct.d?g->ct.a:g->ct.d);for(unsigned i=0;i<p->n;i++)pdf_shape_add(p->seg[i],width,g->stroke,0,g->stroke_alpha,g->blend);}}
    pdf_path_clear(p);
}
