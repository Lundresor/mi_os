/* Positioned PDF renderer: VGA fallback or BGA 1024x768 RGB. */
static int pp_rgb_mode;
static int pp_smooth=1;
static int pp_contrast=1;
static const unsigned pp_ui_palette[16]={0x000000,0x192f65,0x208868,0x2098c0,0xbc3038,0x9040ac,0xd08c24,0xa8b8c8,0x484f5c,0x4792fc,0x49eb8d,0x50dcf0,0xfc6850,0xe888f8,0xfcdf64,0xffffff};
static unsigned pp_width(void){return pp_rgb_mode?VBE_W:HD_W;}
static unsigned pp_height(void){return pp_rgb_mode?VBE_H:HD_H;}
static unsigned pp_ui(unsigned c){return pp_rgb_mode?pp_ui_palette[c&15]:c;}
static unsigned pp_doc(unsigned c){return pp_rgb_mode?c:pdf_palette(((c>>16)&255)*1000/255,((c>>8)&255)*1000/255,(c&255)*1000/255);}
static void pp_pixel(int x,int y,unsigned c){if(pp_rgb_mode)vbe_pixel(x,y,c);else hd_pixel(x,y,c);}
static void pp_rect(int x,int y,int w,int h,unsigned c){if(pp_rgb_mode)vbe_rect(x,y,w,h,c);else hd_rect(x,y,w,h,c);}
/* Coverage compositing onto the already drawn RGB page. */
static unsigned pp_mix(unsigned bg,unsigned fg,unsigned a,unsigned den){
    unsigned out=0;for(unsigned shift=0;shift<=16;shift+=8){
        unsigned b=(bg>>shift)&255u,f=(fg>>shift)&255u;
        out|=((b*(den-a)+f*a+den/2)/den)<<shift;
    }return out;
}
static unsigned pp_alpha=1000,pp_blend_mode=0;
/* Fixed point SoftLight: no FPU or 64-bit division needed in the kernel. */
static unsigned pp_blend_sqrt(unsigned n){
    unsigned lo=0,hi=4096;while(lo<hi){unsigned mid=(lo+hi+1)/2;if(mid*mid<=n)lo=mid;else hi=mid-1;}return lo;
}
static unsigned pp_softlight(unsigned b,unsigned f){
    const int q=4096;int x=(b*q+127)/255,y=(f*q+127)/255,z;
    if(y<=q/2)z=x-((q-2*y)*((x*(q-x)+q/2)/q)+q/2)/q;
    else{int d=x<=q/4?(((16*x-12*q)*x/q+4*q)*x+q/2)/q:(int)pp_blend_sqrt((unsigned)(x*q));z=x+(2*y-q)*(d-x)/q;}
    if(z<0)z=0;if(z>q)z=q;return (unsigned)((z*255+q/2)/q);
}
/* PDF nonseparable modes in RGB, using signed Q6 components. */
typedef struct {int v[3];} pp_bc;
static pp_bc pp_bc_unpack(unsigned c){return (pp_bc){{(int)((c>>16)&255)*64,(int)((c>>8)&255)*64,(int)(c&255)*64}};}
static int pp_bc_min(pp_bc c){int v=c.v[0];for(int i=1;i<3;i++)if(c.v[i]<v)v=c.v[i];return v;}
static int pp_bc_max(pp_bc c){int v=c.v[0];for(int i=1;i<3;i++)if(c.v[i]>v)v=c.v[i];return v;}
static int pp_bc_lum(pp_bc c){return (30*c.v[0]+59*c.v[1]+11*c.v[2]+50)/100;}
static int pp_bc_sat(pp_bc c){return pp_bc_max(c)-pp_bc_min(c);}
static pp_bc pp_bc_setsat(pp_bc c,int s){int n=pp_bc_min(c),d=pp_bc_max(c)-n;for(int i=0;i<3;i++)c.v[i]=d?((c.v[i]-n)*s+d/2)/d:0;return c;}
static pp_bc pp_bc_setlum(pp_bc c,int l){
    const int max=255*64;int delta=l-pp_bc_lum(c);for(int i=0;i<3;i++)c.v[i]+=delta;
    int n=pp_bc_min(c),x=pp_bc_max(c);
    if(n<0){int d=l-n;for(int i=0;i<3;i++)c.v[i]=d?l+(c.v[i]-l)*l/d:l;}
    if(x>max){int d=x-l;for(int i=0;i<3;i++)c.v[i]=d?l+(c.v[i]-l)*(max-l)/d:l;}
    return c;
}
static unsigned pp_bc_pack(pp_bc c){unsigned v=0;for(int i=0;i<3;i++){int x=c.v[i];if(x<0)x=0;if(x>255*64)x=255*64;v=(v<<8)|(unsigned)((x+32)/64);}return v;}
static unsigned pp_blend_nonsep(unsigned bg,unsigned fg,unsigned m){
    pp_bc b=pp_bc_unpack(bg),f=pp_bc_unpack(fg),r;
    switch(m){
    case 12:r=pp_bc_setlum(pp_bc_setsat(f,pp_bc_sat(b)),pp_bc_lum(b));break;
    case 13:r=pp_bc_setlum(pp_bc_setsat(b,pp_bc_sat(f)),pp_bc_lum(b));break;
    case 14:r=pp_bc_setlum(f,pp_bc_lum(b));break;
    case 15:r=pp_bc_setlum(b,pp_bc_lum(f));break;
    default:return fg;
    }return pp_bc_pack(r);
}
static unsigned pp_blend_chan(unsigned b,unsigned f,unsigned m){
    switch(m){
    case 1:return (b*f+127)/255;
    case 2:return 255-((255-b)*(255-f)+127)/255;
    case 3:return b<128?(2*b*f+127)/255:255-(2*(255-b)*(255-f)+127)/255;
    case 4:return b<f?b:f;
    case 5:return b>f?b:f;
    case 6:return f<128?(2*b*f+127)/255:255-(2*(255-b)*(255-f)+127)/255;
    case 7:return b>f?b-f:f-b;
    case 8:return (255*(b+f)-2*b*f+127)/255;
    case 9:if(!b)return 0;if(f==255)return 255;return b>=255-f?255:(b*255+(255-f)/2)/(255-f);
    case 10:if(b==255)return 255;if(!f)return 0;return 255-b>=f?0:255-((255-b)*255+f/2)/f;
    case 11:return pp_softlight(b,f);
    default:return f;
    }
}
static unsigned pp_blend_rgb(unsigned bg,unsigned fg){
    if(!pp_blend_mode)return fg;
    if(pp_blend_mode>=12)return pp_blend_nonsep(bg,fg,pp_blend_mode);
    unsigned out=0;for(unsigned s=0;s<=16;s+=8)out|=pp_blend_chan((bg>>s)&255,(fg>>s)&255,pp_blend_mode)<<s;return out;
}
static unsigned pp_composite(unsigned bg,unsigned fg,unsigned a,unsigned den){return pp_mix(bg,pp_blend_rgb(bg,fg),a,den);}

static void pp_ink_pixel(int x,int y,unsigned color){
    if(!pp_alpha)return;
    if(!pp_rgb_mode){pp_pixel(x,y,color);return;}
    if((unsigned)x>=VBE_W||(unsigned)y>=VBE_H)return;
    if(pp_alpha>=1000&&!pp_blend_mode){vbe_pixel(x,y,color);return;}
    vbe_pixel(x,y,pp_composite(vbe_frame[(unsigned)y*VBE_W+(unsigned)x],color,pp_alpha,1000));
}
static void pp_ink_rect(int x,int y,int w,int h,unsigned c){
    if(!pp_alpha)return;
    if(!pp_rgb_mode||(pp_alpha>=1000&&!pp_blend_mode)){pp_rect(x,y,w,h,c);return;}
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++)pp_ink_pixel(i,j,c);
}
static void pp_coverage(int x,int y,unsigned color,unsigned a){
    if(!a||!pp_alpha||(unsigned)x>=VBE_W||(unsigned)y>=VBE_H)return;
    if(a>=16){pp_ink_pixel(x,y,color);return;}
    unsigned old=vbe_frame[(unsigned)y*VBE_W+(unsigned)x];
    vbe_pixel(x,y,pp_composite(old,color,a*pp_alpha,16000));
}
static void pp_text(int x,int y,const char*s,unsigned max,unsigned c){
    if(!pp_rgb_mode){hd_text(x,y,s,max,c);return;}
    unsigned height=(gfx_old.crt[9]&31)+1;
    for(unsigned i=0;i<max&&s[i];i++){
        const uint8_t *g=gfx_plane[2]+gfx_fontbase+(unsigned char)s[i]*32u;
        for(unsigned r=0;r<16;r++)for(unsigned b=0;b<8;b++)if(g[r*height/16]&(128u>>b))vbe_pixel(x+(int)(i*8+b),y+(int)r,c);
    }
}

static unsigned pp_weight(unsigned c){return c==' '?250:c=='i'||c=='l'||c=='I'||c=='!'||c=='.'||c==','?250:c=='m'||c=='w'||c=='M'||c=='W'?800:c>='A'&&c<='Z'?650:500;}
/* Compute scaled coordinates without a 64-bit division runtime or overflow.
 * size is bounded by the page parser; pixels <= 4600. */
static int pp_coord(int v,int origin,int size,int pixels){
    int d=v-origin, q=d/size, r=d%size;
    unsigned a=(unsigned)(r<0?-r:r), rem=0, frac=0;
    for(unsigned bit=4096;bit;bit>>=1){rem=rem*2+((pixels&bit)?a:0);frac=frac*2+rem/(unsigned)size;rem%=(unsigned)size;}
    return q*pixels+(r<0?-(int)frac:(int)frac);
}
static void pp_glyph(int x,int y,int w,int h,unsigned ch,int left,int top,int right,int bottom,unsigned color){
    if(ch<32||ch==127||ch==' '||w<=0||h<=0)return;
    int a=x>left?x:left,b=y>top?y:top,c=x+w<right?x+w:right,d=y+h<bottom?y+h:bottom;
    if(a>=c||b>=d)return;
    const uint8_t *g=gfx_plane[2]+gfx_fontbase+ch*32u;unsigned gh=(gfx_old.crt[9]&31)+1;
    if(pp_rgb_mode&&pp_smooth){
        for(int j=b;j<d;j++){
            unsigned rows[4];for(unsigned k=0;k<4;k++)rows[k]=g[((unsigned)(j-y)*8+2*k+1)*gh/((unsigned)h*8)];
            for(int i=a;i<c;i++){
                unsigned coverage=0;
                for(unsigned k=0;k<4;k++){
                    unsigned col=((unsigned)(i-x)*8+2*k+1)*8/((unsigned)w*8),mask=128u>>col;
                    for(unsigned q=0;q<4;q++)coverage+=(rows[q]&mask)!=0;
                }
                pp_coverage(i,j,color,coverage);
            }
        }return;
    }
    for(int j=b;j<d;j++){unsigned r0=(unsigned)(j-y)*gh/(unsigned)h,r1=(unsigned)(j-y+1)*gh/(unsigned)h;uint8_t bits=0;if(r1<=r0)r1=r0+1;if(r1>gh)r1=gh;for(unsigned r=r0;r<r1;r++)bits|=g[r];for(int i=a;i<c;i++){unsigned c0=(unsigned)(i-x)*8u/(unsigned)w,c1=(unsigned)(i-x+1)*8u/(unsigned)w;if(c1<=c0)c1=c0+1;if(c1>8)c1=8;unsigned mask=0;for(unsigned k=c0;k<c1;k++)mask|=128u>>k;if(bits&mask)pp_ink_pixel(i,j,color);}}
}
/* The view clips to the document viewport, not the full VGA screen. */
#define PP_L 8
#define PP_R ((int)pp_width()-8)
#define PP_T 56
#define PP_B ((int)pp_height()-58)
#define PP_VW (PP_R-PP_L)
#define PP_VH (PP_B-PP_T)
static const unsigned pp_zooms[]={100,150,200,300,400,500};
#define PP_LEVELS (sizeof pp_zooms/sizeof pp_zooms[0])
typedef struct {unsigned level;int sx,sy;} pp_view;
static int pp_min(int a,int b){return a<b?a:b;}
static int pp_max(int a,int b){return a>b?a:b;}
static int pp_clamp(int a,int b){return pp_min(pp_max(a,0),pp_max(b,0));}
static int pp_size(unsigned level,int *w,int *h){
    if(!pdf_box_ok)return 0;
    int pw=pdf_box[2]-pdf_box[0],ph=pdf_box[3]-pdf_box[1];
    if(pw<1000||ph<1000||pw>20000000||ph>20000000||level>=PP_LEVELS)return 0;
    *w=pp_rgb_mode?944:560;*h=pp_rgb_mode?634:346;
    if((pw/100)*(*h)>(ph/100)*(*w))*h=pp_coord(ph,0,pw,*w);
    else *w=pp_coord(pw,0,ph,*h);
    if(*w<1||*h<1)return 0;
    *w=*w*(int)pp_zooms[level]/100;*h=*h*(int)pp_zooms[level]/100;
    return 1;
}
static void pp_bound(pp_view *v){int w,h;if(!pp_size(v->level,&w,&h)){v->sx=v->sy=0;return;}v->sx=pp_clamp(v->sx,w-PP_VW);v->sy=pp_clamp(v->sy,h-PP_VH);}
static void pp_zoom(pp_view *v,int delta){
    unsigned old=v->level;int next=(int)old+delta;
    if(next<0||next>=(int)PP_LEVELS)return;
    /* Keep the top-left document region visible as the page is enlarged. */
    v->level=(unsigned)next;
    v->sx=v->sx*(int)pp_zooms[v->level]/(int)pp_zooms[old];
    v->sy=v->sy*(int)pp_zooms[v->level]/(int)pp_zooms[old];pp_bound(v);
}
static void pp_cliprect(int x,int y,int w,int h,unsigned c){
    int l=pp_max(x,PP_L),t=pp_max(y,PP_T),r=pp_min(x+w,PP_R),b=pp_min(y+h,PP_B);
    if(l<r&&t<b)pp_rect(l,t,r-l,b-t,c);
}
/* Clip straight segments before rasterization; all arithmetic bounded. */
static unsigned pp_out(int x,int y,int l,int t,int r,int b){return (x<l?1u:x>r?2u:0u)|(y<t?4u:y>b?8u:0u);}
static int pp_lineclip(int *x,int *y,int *u,int *v,int l,int t,int r,int b){
    if(l>r||t>b)return 0;
    for(unsigned i=0;i<8;i++){unsigned a=pp_out(*x,*y,l,t,r,b),c=pp_out(*u,*v,l,t,r,b);if(!(a|c))return 1;if(a&c)return 0;
        if(!a){int k=*x;*x=*u;*u=k;k=*y;*y=*v;*v=k;a=c;}
        int dx=*u-*x,dy=*v-*y,nx=*x,ny=*y;
        if(a&4){if(!dy)return 0;nx+=dx*(t-*y)/dy;ny=t;}
        else if(a&8){if(!dy)return 0;nx+=dx*(b-*y)/dy;ny=b;}
        else if(a&1){if(!dx)return 0;ny+=dy*(l-*x)/dx;nx=l;}
        else if(a&2){if(!dx)return 0;ny+=dy*(r-*x)/dx;nx=r;}
        *x=nx;*y=ny;
    }return 0;
}
static void pp_shape_draw(pdf_shape *s,int x,int y,int w,int h,int pw,int ph,int l,int t,int r,int b){
    int a=x+pp_coord(s->x1,pdf_box[0],pw,w),c=x+pp_coord(s->x2,pdf_box[0],pw,w);
    int d=y+pp_coord(pdf_box[3],s->y1,ph,h),e=y+pp_coord(pdf_box[3],s->y2,ph,h);
    if(s->fill){int L=pp_max(l,pp_min(a,c)),R=pp_min(r,pp_max(a,c)),T=pp_max(t,pp_min(d,e)),B=pp_min(b,pp_max(d,e));if(L<R&&T<B)pp_ink_rect(L,T,R-L,B-T,s->color);return;}
    if(pdf_abs(a)>30000||pdf_abs(c)>30000||pdf_abs(d)>30000||pdf_abs(e)>30000){pdf_pos_warn=1;return;}
    int width=pp_coord(s->width,0,pw,w);if(width<1)width=1;if(width>16){width=16;pdf_pos_warn=1;}
    int pad=width/2;
    if(!pp_lineclip(&a,&d,&c,&e,l-pad,t-pad,r-1+pad,b-1+pad))return;
    int dx=pdf_abs(c-a),dy=-pdf_abs(e-d),sx=a<c?1:-1,sy=d<e?1:-1,err=dx+dy;
    static int lo[VBE_H],hi[VBE_H];
    int translucent=pp_rgb_mode&&(pp_alpha<1000||pp_blend_mode);
    if(translucent)for(int yy=t;yy<b;yy++){lo[yy]=r;hi[yy]=l;}
    for(;;){int L=pp_max(l,a-pad),T=pp_max(t,d-pad),R=pp_min(r,a-pad+width),B=pp_min(b,d-pad+width);
        if(L<R&&T<B){if(translucent){for(int yy=T;yy<B;yy++){lo[yy]=pp_min(lo[yy],L);hi[yy]=pp_max(hi[yy],R);}}else pp_ink_rect(L,T,R-L,B-T,s->color);}
        if(a==c&&d==e)break;int twice=err*2;if(twice>=dy){err+=dy;a+=sx;}if(twice<=dx){err+=dx;d+=sy;}}
    if(translucent)for(int yy=t;yy<b;yy++)if(lo[yy]<hi[yy])pp_ink_rect(lo[yy],yy,hi[yy]-lo[yy],1,s->color);
}
/* Pixel-center bilinear sampling, 8-bit fractional weights. At edges,
 * replicate the closest source pixel. All products fit 32-bit at PDF limits. */
typedef struct {unsigned a,b,f;} pp_sample;
static pp_sample pp_axis(unsigned offset,unsigned span,unsigned size){
    unsigned n=(offset*2u+1u)*size,den=span*2u;
    unsigned whole=n/den,frac=(n%den)*256u/den;
    unsigned q=whole*256u+frac;
    if(q<=128u)return (pp_sample){0,0,0};
    q-=128u;unsigned a=q>>8;
    if(a>=size-1u)return (pp_sample){size-1u,size-1u,0};
    return (pp_sample){a,a+1u,q&255u};
}
static unsigned pp_bilinear(const uint32_t *pixels,unsigned stride,pp_sample x,pp_sample y){
    unsigned a=pixels[y.a*stride+x.a],b=pixels[y.a*stride+x.b];
    unsigned c=pixels[y.b*stride+x.a],d=pixels[y.b*stride+x.b];
    unsigned out=0;
    for(unsigned sh=0;sh<=16;sh+=8){
        unsigned top=((a>>sh)&255u)*(256u-x.f)+((b>>sh)&255u)*x.f;
        unsigned bot=((c>>sh)&255u)*(256u-x.f)+((d>>sh)&255u)*x.f;
        out|=((top*(256u-y.f)+bot*y.f+32768u)>>16)<<sh;
    }return out;
}
static pp_sample pp_image_x[VBE_W];
/* Interpolate premultiplied samples by first compositing each onto the
 * destination pixel. This avoids color fringes from fully invisible samples. */
static unsigned pp_mask_sample(unsigned bg,unsigned fg,unsigned a){return pp_composite(bg,fg,a*pp_alpha,255000u);}
static unsigned pp_mask_bilinear(unsigned bg,const uint32_t *pixels,const uint8_t *opacity,unsigned stride,pp_sample x,pp_sample y){
    unsigned ix[4]={y.a*stride+x.a,y.a*stride+x.b,y.b*stride+x.a,y.b*stride+x.b};uint32_t c[4];
    if(pp_blend_mode){
        /* Interpolate premultiplied source before nonlinear blending. */
        unsigned weights[4]={(256-x.f)*(256-y.f),x.f*(256-y.f),(256-x.f)*y.f,x.f*y.f};
        unsigned a=0,sum[3]={0,0,0};for(unsigned j=0;j<4;j++){unsigned w=weights[j]*opacity[ix[j]];a+=w;for(unsigned k=0;k<3;k++)sum[k]+=w*((pixels[ix[j]]>>(8*k))&255);}
        if(!a)return bg;unsigned fg=0;for(unsigned k=0;k<3;k++)fg|=((sum[k]+a/2)/a)<<(8*k);
        return pp_mask_sample(bg,fg,(a+32768)>>16);
    }
    for(unsigned j=0;j<4;j++)c[j]=pp_mask_sample(bg,pixels[ix[j]],opacity[ix[j]]);
    return pp_bilinear(c,2,(pp_sample){0,1,x.f},(pp_sample){0,1,y.f});
}
/* Nearest-neighbor image rasterization with clipping; no repeated decoding. */
static void pp_image_draw(pdf_image *im,int x,int y,int w,int h,int pw,int ph,int l,int t,int r,int b){
    int a=x+pp_coord(im->x,pdf_box[0],pw,w),c=x+pp_coord(pdf_pos_add(im->x,im->w),pdf_box[0],pw,w);
    int d=y+pp_coord(pdf_box[3],pdf_pos_add(im->y,im->h),ph,h),e=y+pp_coord(pdf_box[3],im->y,ph,h);
    int iw=c-a,ih=e-d;if(iw<=0||ih<=0||iw>200000||ih>200000){pdf_pos_warn=1;return;}
    int L=pp_max(l,a),R=pp_min(r,c),T=pp_max(t,d),B=pp_min(b,e);
    if(L>=R||T>=B)return;
    if(im->masked){
        if(!im->width||!im->height||im->width>1024u||im->height>1024u||im->offset>pdf_image_used||im->width*im->height>pdf_image_used-im->offset){pdf_pos_warn=1;return;}
        const uint8_t *mask=pdf_image_opacity+im->offset;const uint32_t *rgb=pdf_image_rgb+im->offset;
        if(pp_rgb_mode){L=pp_max(L,0);R=pp_min(R,VBE_W);T=pp_max(T,0);B=pp_min(B,VBE_H);
            if(pp_smooth)for(int i=L;i<R;i++)pp_image_x[i]=pp_axis((unsigned)(i-a),(unsigned)iw,im->width);
            for(int j=T;j<B;j++){
                unsigned row=(unsigned)(j-d)*im->height/(unsigned)ih;pp_sample sy=pp_axis((unsigned)(j-d),(unsigned)ih,im->height);
                for(int i=L;i<R;i++){unsigned bg=vbe_frame[(unsigned)j*VBE_W+(unsigned)i],col=(unsigned)(i-a)*im->width/(unsigned)iw,idx=row*im->width+col;
                    unsigned color=pp_smooth?pp_mask_bilinear(bg,rgb,mask,im->width,pp_image_x[i],sy):pp_mask_sample(bg,rgb[idx],mask[idx]);vbe_pixel(i,j,color);}
            }
        }else{pdf_pos_warn=1;for(int j=T;j<B;j++)for(int i=L;i<R;i++){unsigned idx=((unsigned)(j-d)*im->height/(unsigned)ih)*im->width+(unsigned)(i-a)*im->width/(unsigned)iw;if(mask[idx]>=128)pp_pixel(i,j,pdf_image_pixels[im->offset+idx]);}}
        return;
    }
    if(pp_rgb_mode&&pp_smooth){
        if(!im->width||!im->height||im->width>1024u||im->height>1024u||im->offset>pdf_image_used||im->width*im->height>pdf_image_used-im->offset){pdf_pos_warn=1;return;}
        L=pp_max(L,0);R=pp_min(R,VBE_W);T=pp_max(T,0);B=pp_min(B,VBE_H);
        for(int i=L;i<R;i++)pp_image_x[i]=pp_axis((unsigned)(i-a),(unsigned)iw,im->width);
        const uint32_t *pixels=pdf_image_rgb+im->offset;
        for(int j=T;j<B;j++){
            pp_sample sy=pp_axis((unsigned)(j-d),(unsigned)ih,im->height);
            for(int i=L;i<R;i++)pp_ink_pixel(i,j,pp_bilinear(pixels,im->width,pp_image_x[i],sy));
        }return;
    }
    for(int j=T;j<B;j++){
        unsigned row=(unsigned)(j-d)*im->height/(unsigned)ih;
        const uint8_t *p=pdf_image_pixels+im->offset+row*im->width;
        const uint32_t *rgb=pdf_image_rgb+im->offset+row*im->width;
        for(int i=L;i<R;){unsigned col=(unsigned)(i-a)*im->width/(unsigned)iw;unsigned color=pp_rgb_mode?rgb[col]:p[col];int end=i+1;
            while(end<R){unsigned col2=(unsigned)(end-a)*im->width/(unsigned)iw;if((pp_rgb_mode?rgb[col2]:p[col2])!=color)break;end++;}
            pp_ink_rect(i,j,end-i,1,color);i=end;
        }
    }
}
/* Rasterize a simple embedded outline with the nonzero winding rule.
 * Quarter-pixel positions; clip all writes to the visible document. */
static int pt_hits[PT_EDGES],pt_dirs[PT_EDGES];
static unsigned pt_rendered,pt_fallback;
static uint8_t pp_aa_row[VBE_W];
/* Use four subrows at eighth-pixel centers and quarter-pixel horizontal
 * coverage. Disjoint nonzero winding spans cannot double-count a sample. */
static void pt_aa_scan(int cy,int x,int l,int r){
    unsigned n=0;
    for(unsigned i=0;i<pt_ne;i++){
        pt_edge e=pt_edges[i];int dir=1;
        if(e.y>e.v){int z=e.x;e.x=e.u;e.u=z;z=e.y;e.y=e.v;e.v=z;dir=-1;}
        if(cy<2*e.y||cy>=2*e.v)continue;
        int hit=e.x+(e.u-e.x)*(cy-2*e.y)/(2*(e.v-e.y));unsigned j=n;
        while(j&&pt_hits[j-1]>hit){pt_hits[j]=pt_hits[j-1];pt_dirs[j]=pt_dirs[j-1];--j;}
        pt_hits[j]=hit;pt_dirs[j]=dir;++n;
    }
    int winding=0,prev=0;
    for(unsigned i=0;i<n;i++){
        int hit=pt_hits[i];
        if(winding&&hit>prev){
            int a=pp_max(l,x+prev/4-1),c=pp_min(r,x+hit/4+2);
            for(int xx=a;xx<c;xx++){
                int q=(xx-x)*4,k=pp_min(q+4,hit)-pp_max(q,prev);
                if(k>0)pp_aa_row[xx]+=(uint8_t)k;
            }
        }
        winding+=pt_dirs[i];prev=hit;
    }
}

static int pt_draw_glyph(const pt_font*f,unsigned gid,int x,int base,int ex,int ey,int l,int t,int r,int b,unsigned color){
    if(!pt_outline(f,gid,ex,ey))return 0;if(!pt_ne)return 1;
    int lo=32767,hi=-32767;for(unsigned i=0;i<pt_ne;i++){lo=pp_min(lo,pp_min(pt_edges[i].y,pt_edges[i].v));hi=pp_max(hi,pp_max(pt_edges[i].y,pt_edges[i].v));}
    int top=pp_max(t,base+lo/4-1),bot=pp_min(b,base+hi/4+2);
    /* Bound rendering work for pathological outlines. */
    if(bot>top&&(unsigned)(bot-top)*pt_ne>600000u)return 0;
    if(pp_rgb_mode&&pp_smooth&&bot>top&&(unsigned)(bot-top)*pt_ne<=150000u){
        l=pp_max(l,0);r=pp_min(r,VBE_W);top=pp_max(top,0);bot=pp_min(bot,VBE_H);
        if(l>=r||top>=bot)return 1;
        int minx=32767,maxx=-32767;
        for(unsigned i=0;i<pt_ne;i++){minx=pp_min(minx,pp_min(pt_edges[i].x,pt_edges[i].u));maxx=pp_max(maxx,pp_max(pt_edges[i].x,pt_edges[i].u));}
        l=pp_max(l,x+minx/4-1);r=pp_min(r,x+maxx/4+2);if(l>=r)return 1;
        for(int yy=top;yy<bot;yy++){
            for(int xx=l;xx<r;xx++)pp_aa_row[xx]=0;
            for(int q=0;q<4;q++)pt_aa_scan((yy-base)*8+2*q+1,x,l,r);
            for(int xx=l;xx<r;xx++)pp_coverage(xx,yy,color,pp_aa_row[xx]);
        }return 1;
    }
    for(int yy=top;yy<bot;yy++){int cy=(yy-base)*4+2;unsigned n=0;
        for(unsigned i=0;i<pt_ne;i++){pt_edge e=pt_edges[i];int dir=1;if(e.y>e.v){int z=e.x;e.x=e.u;e.u=z;z=e.y;e.y=e.v;e.v=z;dir=-1;}
            if(cy<e.y||cy>=e.v)continue;int hit=e.x+(e.u-e.x)*(cy-e.y)/(e.v-e.y);unsigned j=n;
            while(j&&pt_hits[j-1]>hit){pt_hits[j]=pt_hits[j-1];pt_dirs[j]=pt_dirs[j-1];--j;}pt_hits[j]=hit;pt_dirs[j]=dir;++n;
        }
        int winding=0,prev=0;for(unsigned i=0;i<n;i++){int hit=pt_hits[i];if(winding){int a=pp_max(l,x+prev/4-1),c=pp_min(r,x+hit/4+2);for(int xx=a;xx<c;xx++){int cx=(xx-x)*4+2;if(cx>=prev&&cx<hit)pp_ink_pixel(xx,yy,color);}}winding+=pt_dirs[i];prev=hit;}
    }return 1;
}
static int pp_original_run(pdf_run*p,int xx,int base,int ww,int hh,int ex,int l,int t,int r,int b){
    if(!p->font||p->font>pt_count||!p->code_n||p->code_start>pt_code_count||p->code_n>pt_code_count-p->code_start||ww>4095||ex<1||hh<1||ex>512||hh>512)return 0;
    const pt_font*f=&pt_fonts[p->font-1];unsigned sum=0;
    for(unsigned i=0;i<p->code_n;i++)sum+=pt_codes[p->code_start+i].advance;
    if(!sum||sum>1000000)return 0;
    unsigned advance=0;for(unsigned i=0;i<p->code_n;i++){unsigned k=p->code_start+i;int at=xx+pp_coord((int)advance,0,(int)sum,ww);advance+=pt_codes[k].advance;int end=xx+pp_coord((int)advance,0,(int)sum,ww);if(at>=r+4*ex||end<l-4*ex)continue;
        if(pt_draw_glyph(f,pt_codes[k].gid,at,base,ex,hh,l,t,r,b,p->color)){pt_rendered++;continue;}
        pt_fallback++;unsigned a=pt_codes[k].text,z=i+1<p->code_n?pt_codes[k+1].text:p->start+p->n;if(a<p->start||z>p->start+p->n||z<=a)continue;
        int cw=(end-at)/(int)(z-a);if(cw<1)cw=1;for(unsigned j=a;j<z;j++){pp_glyph(at,base-hh*4/5,cw,hh,(uint8_t)pdf_text[j],l,t,r,b,p->color);at+=cw;}
    }return 1;
}
/* Reading-only contrast: sample the already painted page beneath a text run.
 * Relative luminance scaled by 10000, using an sRGB lookup table. */
static const uint16_t pp_luma_lut[256]={
0,3,6,9,12,15,18,21,24,27,30,33,37,40,44,48,
52,56,60,65,70,75,80,86,91,97,103,110,116,123,130,137,
144,152,160,168,176,185,194,203,212,222,232,242,252,262,273,284,
296,307,319,331,343,356,369,382,395,409,423,437,452,467,482,497,
513,529,545,561,578,595,612,630,648,666,685,704,723,742,762,782,
802,823,844,865,887,908,931,953,976,999,1022,1046,1070,1095,1119,1144,
1170,1195,1221,1248,1274,1301,1329,1356,1384,1413,1441,1470,1500,1529,1559,1590,
1620,1651,1683,1714,1746,1779,1812,1845,1878,1912,1946,1981,2016,2051,2086,2122,
2159,2195,2232,2270,2307,2346,2384,2423,2462,2502,2542,2582,2623,2664,2705,2747,
2789,2831,2874,2918,2961,3005,3050,3095,3140,3185,3231,3278,3325,3372,3419,3467,
3515,3564,3613,3663,3712,3763,3813,3864,3916,3968,4020,4072,4125,4179,4233,4287,
4342,4397,4452,4508,4564,4621,4678,4735,4793,4851,4910,4969,5029,5089,5149,5210,
5271,5333,5395,5457,5520,5583,5647,5711,5776,5841,5906,5972,6038,6105,6172,6240,
6308,6376,6445,6514,6584,6654,6724,6795,6867,6939,7011,7084,7157,7231,7305,7379,
7454,7529,7605,7682,7758,7835,7913,7991,8070,8148,8228,8308,8388,8469,8550,8632,
8714,8796,8879,8963,9047,9131,9216,9301,9387,9473,9560,9647,9734,9823,9911,10000};
static unsigned pp_contrast_ink(unsigned original,unsigned bg){
    if(!pp_rgb_mode||!pp_contrast)return original;
    unsigned lum=(2126u*pp_luma_lut[(bg>>16)&255]+7152u*pp_luma_lut[(bg>>8)&255]+722u*pp_luma_lut[bg&255])/10000u;
    return lum>=1791u?0x000000u:0xffffffu;
}
/* Isolated group surface, straight RGB and 8-bit alpha. Reused per group. */
static uint32_t pp_group_surface[PDF_GROUP_DEPTH][VBE_W*VBE_H];
static uint32_t pp_group_over(uint32_t dst,unsigned fg,unsigned alpha,unsigned mode){
    unsigned a=(alpha*255+500)/1000,b=dst>>24;
    if(!a)return dst;if(!b)return (a<<24)|fg;
    if(mode){unsigned save=pp_blend_mode;pp_blend_mode=mode;unsigned mixed=pp_blend_rgb(dst&0xffffff,fg);pp_blend_mode=save;fg=pp_mix(fg,mixed,b,255);}
    if(a==255)return (a<<24)|fg;
    unsigned wb=b*(255-a),wf=a*255,den=wb+wf,out=((den+127)/255)<<24;
    for(unsigned sh=0;sh<24;sh+=8)out|=((((dst>>sh)&255)*wb+((fg>>sh)&255)*wf+den/2)/den)<<sh;
    return out;
}
/* Images on transparent group surfaces: interpolate premultiplied RGB/alpha. */
static void pp_group_image(pdf_image *im,uint32_t *surface,int x,int y,int w,int h,int pw,int ph,int l,int t,int r,int b){
    if(!im->alpha)return;
    if(!im->width||!im->height||im->width>1024u||im->height>1024u||im->offset>pdf_image_used||im->width*im->height>pdf_image_used-im->offset){pdf_pos_warn=1;return;}
    int a=x+pp_coord(im->x,pdf_box[0],pw,w),c=x+pp_coord(pdf_pos_add(im->x,im->w),pdf_box[0],pw,w);
    int d=y+pp_coord(pdf_box[3],pdf_pos_add(im->y,im->h),ph,h),e=y+pp_coord(pdf_box[3],im->y,ph,h);
    int iw=c-a,ih=e-d;if(iw<=0||ih<=0||iw>200000||ih>200000){pdf_pos_warn=1;return;}
    int L=pp_max(l,a),R=pp_min(r,c),T=pp_max(t,d),B=pp_min(b,e);if(L>=R||T>=B)return;
    const uint32_t *rgb=pdf_image_rgb+im->offset;const uint8_t *mask=pdf_image_opacity+im->offset;
    if(pp_smooth)for(int i=L;i<R;i++)pp_image_x[i]=pp_axis((unsigned)(i-a),(unsigned)iw,im->width);
    for(int j=T;j<B;j++){
        unsigned row=(unsigned)(j-d)*im->height/(unsigned)ih;pp_sample sy=pp_axis((unsigned)(j-d),(unsigned)ih,im->height);
        for(int i=L;i<R;i++){
            unsigned idx=row*im->width+(unsigned)(i-a)*im->width/(unsigned)iw,color=rgb[idx],alpha=im->masked?mask[idx]:255;
            if(pp_smooth){pp_sample sx=pp_image_x[i];
                if(!im->masked)color=pp_bilinear(rgb,im->width,sx,sy);
                else {unsigned ix[4]={sy.a*im->width+sx.a,sy.a*im->width+sx.b,sy.b*im->width+sx.a,sy.b*im->width+sx.b};
                    unsigned weights[4]={(256-sx.f)*(256-sy.f),sx.f*(256-sy.f),(256-sx.f)*sy.f,sx.f*sy.f};
                    unsigned sum=0,cs[3]={0,0,0};for(unsigned k=0;k<4;k++){unsigned z=weights[k]*mask[ix[k]];sum+=z;for(unsigned sh=0;sh<3;sh++)cs[sh]+=z*((rgb[ix[k]]>>(8*sh))&255);}
                    if(!sum)continue;color=0;for(unsigned sh=0;sh<3;sh++)color|=((cs[sh]+sum/2)/sum)<<(8*sh);alpha=(sum+32768)>>16;
                }
            }
            unsigned k=(unsigned)j*VBE_W+(unsigned)i;surface[k]=pp_group_over(surface[k],color,(alpha*im->alpha+127)/255,im->blend);
        }
    }
}
/* Reading mode evaluates the visible page after all currently active group
 * layers are composited. Later painted objects may still cover the text. */
static unsigned pp_group_active[PDF_GROUP_DEPTH];
static unsigned pp_group_project(unsigned level,unsigned pos,uint32_t pixel){
    for(unsigned i=level+1;i>0;i--){unsigned k=i-1;pdf_group *g=&pdf_groups[pp_group_active[k]];
        unsigned a=(pixel>>24)*g->alpha;
        if(k)pixel=pp_group_over(pp_group_surface[k-1][pos],pixel&0xffffff,(a+127)/255,g->blend);
        else {unsigned save=pp_blend_mode;pp_blend_mode=g->blend;unsigned out=pp_composite(vbe_frame[pos],pixel&0xffffff,a,255000);pp_blend_mode=save;return out;}
    }return vbe_frame[pos];
}
static unsigned pp_group_luma(unsigned c){return (2126u*pp_luma_lut[(c>>16)&255]+7152u*pp_luma_lut[(c>>8)&255]+722u*pp_luma_lut[c&255])/10000u+500;}
static unsigned pp_group_ink(unsigned level,unsigned pos,uint32_t bg){
    unsigned b=pp_group_luma(pp_group_project(level,pos,bg));
    unsigned d=pp_group_luma(pp_group_project(level,pos,0xff000000u));
    unsigned w=pp_group_luma(pp_group_project(level,pos,0xffffffffu));
    unsigned dn=d>b?d:b,dd=d>b?b:d,wn=w>b?w:b,wd=w>b?b:w;
    return dn*wd>=wn*dd?0:0xffffff;
}
/* Draw simple group text into the transparent surface, not the page.
 * VGA glyph outlines are approximate, standard Helvetica advances retained. */
static void pp_group_text(unsigned gi,unsigned j,uint32_t *surface,int x,int y,int w,int h,int pw,int ph,int l,int t,int r,int b){
    int ux=pdf_group_rects[gi][j].x1,uy=pdf_group_rects[gi][j].y1;
    int emx=pdf_group_rects[gi][j].text_emx,emy=pdf_group_rects[gi][j].text_emy;
    int hh=pp_max(1,pp_coord(emy,0,ph,h)),base=y+pp_coord(pdf_box[3],uy,ph,h);
    if(hh>200000)return;int top=base-hh*4/5;
    unsigned color=pdf_group_rects[gi][j].color,alpha=pdf_group_rects[gi][j].alpha;
    if(!alpha)return;
    for(unsigned k=0;k<pdf_group_rects[gi][j].text_n;k++){
        unsigned ch=pdf_group_rects[gi][j].text[k];int next=pdf_pos_add(ux,pdf_mul(emx,(int)pdf_group_width(ch)));
        int xx=x+pp_coord(ux,pdf_box[0],pw,w),end=x+pp_coord(next,pdf_box[0],pw,w),cw=end-xx;ux=next;
        if(ch==' '||cw<=0||cw>200000)continue;
        int L=pp_max(l,xx),R=pp_min(r,end),T=pp_max(t,top),B=pp_min(b,top+hh);if(L>=R||T>=B)continue;
        const uint8_t *glyph=gfx_plane[2]+gfx_fontbase+ch*32u;unsigned gh=(gfx_old.crt[9]&31)+1;
        unsigned ink=color,mode=pdf_group_rects[gi][j].blend,draw_alpha=alpha;
        unsigned pos=(unsigned)((T+B-1)/2)*VBE_W+(unsigned)((L+R-1)/2);
        if(pp_contrast){ink=pp_group_ink(pdf_groups[gi].level,pos,surface[pos]);mode=0;draw_alpha=1000;}
        for(int yy=T;yy<B;yy++)for(int i=L;i<R;i++){
            unsigned coverage=0;
            if(pp_smooth){for(unsigned sy=0;sy<4;sy++){unsigned row=((unsigned)(yy-top)*8+2*sy+1)*gh/((unsigned)hh*8);for(unsigned sx=0;sx<4;sx++){unsigned col=((unsigned)(i-xx)*8+2*sx+1)*8/((unsigned)cw*8);coverage+=(glyph[row]&(128u>>col))!=0;}}}
            else {unsigned row=(unsigned)(yy-top)*gh/(unsigned)hh,col=(unsigned)(i-xx)*8/(unsigned)cw;coverage=(glyph[row]&(128u>>col))?16:0;}
            if(coverage){unsigned pos=(unsigned)yy*VBE_W+(unsigned)i;surface[pos]=pp_group_over(surface[pos],ink,(draw_alpha*coverage+8)/16,mode);}
        }
    }
}
static void pp_group_draw(unsigned gi,int x,int y,int w,int h,int pw,int ph,int l,int t,int r,int b){
    pdf_group *g=&pdf_groups[gi];if(!g->alpha||!g->n)return;
    if(!pp_rgb_mode){pdf_pos_warn=1;return;}
    unsigned level=g->level;if(level>=PDF_GROUP_DEPTH){pdf_pos_warn=1;return;}
    pp_group_active[level]=gi;uint32_t *surface=pp_group_surface[level];
    int L=pp_max(l,x+pp_coord(g->x1,pdf_box[0],pw,w)),R=pp_min(r,x+pp_coord(g->x2,pdf_box[0],pw,w));
    int T=pp_max(t,y+pp_coord(pdf_box[3],g->y2,ph,h)),B=pp_min(b,y+pp_coord(pdf_box[3],g->y1,ph,h));
    if(L>=R||T>=B)return;
    for(int yy=T;yy<B;yy++)for(int xx=L;xx<R;xx++)surface[(unsigned)yy*VBE_W+xx]=0;
    for(unsigned i=0;i<g->n;i++){
        unsigned child=pdf_group_rects[gi][i].child;
        if(child){if(child-1<pdf_group_count&&pdf_groups[child-1].level==level+1)pp_group_draw(child-1,x,y,w,h,pw,ph,L,T,R,B);else pdf_pos_warn=1;continue;}
        unsigned image=pdf_group_rects[gi][i].image;if(image){if(image-1<pdf_image_count&&pdf_images[image-1].group==gi+1)pp_group_image(&pdf_images[image-1],surface,x,y,w,h,pw,ph,L,T,R,B);else pdf_pos_warn=1;continue;}
        if(pdf_group_rects[gi][i].text_n){pp_group_text(gi,i,surface,x,y,w,h,pw,ph,L,T,R,B);continue;}
        int x1=x+pp_coord(pdf_group_rects[gi][i].x1,pdf_box[0],pw,w),x2=x+pp_coord(pdf_group_rects[gi][i].x2,pdf_box[0],pw,w);
        int y1=y+pp_coord(pdf_box[3],pdf_group_rects[gi][i].y1,ph,h),y2=y+pp_coord(pdf_box[3],pdf_group_rects[gi][i].y2,ph,h);
        int a=pp_max(L,pp_min(x1,x2)),c=pp_min(R,pp_max(x1,x2)),d=pp_max(T,pp_min(y1,y2)),e=pp_min(B,pp_max(y1,y2));
        unsigned alpha=pdf_group_rects[gi][i].alpha,color=pdf_group_rects[gi][i].color;
        for(int yy=d;yy<e;yy++)for(int xx=a;xx<c;xx++){unsigned k=(unsigned)yy*VBE_W+xx;surface[k]=pp_group_over(surface[k],color,alpha,pdf_group_rects[gi][i].blend);}
    }
    pp_blend_mode=g->blend;
    for(int yy=T;yy<B;yy++)for(int xx=L;xx<R;xx++){
        unsigned k=(unsigned)yy*VBE_W+xx,p=surface[k],a=(p>>24)*g->alpha;
        if(a){if(level){uint32_t *parent=pp_group_surface[level-1];parent[k]=pp_group_over(parent[k],p&0xffffff,(a+127)/255,g->blend);}else vbe_pixel(xx,yy,pp_composite(vbe_frame[k],p&0xffffff,a,255000));}
    }
}
static void pp_draw(const char *path,unsigned pg,unsigned count,pp_view *v){
    int sw=(int)pp_width(),sh=(int)pp_height(),footer=sh-32,status=sh-56;unsigned white=pp_ui(15),navy=pp_ui(1),gray=pp_ui(8),black=pp_ui(0);
    pp_rect(0,0,sw,sh,gray);pp_rect(0,0,sw,32,navy);pp_rect(0,footer,sw,32,navy);
    pp_text(16,8,pp_rgb_mode?(pp_smooth?"MiOS | ARGOS PDF - 1024 x 768 RGB | Suave ON":"MiOS | ARGOS PDF - 1024 x 768 RGB | Suave OFF"):"MiOS | ARGOS PDF - texto, figuras e imagenes",(unsigned)(sw/8-4),white);
    pp_text(16,footer,"+/- o F6/F7: zoom | Flechas: mover | PgUp/PgDn: pagina",76,white);
    pp_text(16,footer+16,pp_rgb_mode?"0: ajustar | Inicio/Fin | S: suavizado | C: contraste | F8/Esc: volver":"0: ajustar | Inicio: origen | Fin: final | F5/Esc/F10: volver",76,white);
    if(pp_rgb_mode)pp_text(sw-200,8,pp_contrast?"Contraste ALTO":"Contraste ORIGINAL",24,white);
    char a[12],npg[12],z[12];pdf_ui_num(a,pg+1);pdf_ui_num(npg,count);pdf_ui_num(z,pp_zooms[v->level]);
    pp_text(12,36,"Pag.",4,white);pp_text(52,36,a,4,white);pp_text(88,36,"/",1,white);pp_text(100,36,npg,4,white);pp_text(144,36,path,(unsigned)((sw-272)/8),white);
    pp_text(sw-120,36,"Zoom",4,white);pp_text(sw-80,36,z,3,white);pp_text(sw-56,36,"%",1,white);
    pp_text(12,status+4,"Fuentes TrueType CID compatibles; otras: VGA aproximada.",76,white);
    pt_rendered=pt_fallback=0;
    int w,h;if(!pp_size(v->level,&w,&h)){pp_text(24,90,"Caja de pagina o rotacion no compatible. Usa F4.",73,white);return;}
    pp_bound(v);int pw=pdf_box[2]-pdf_box[0],ph=pdf_box[3]-pdf_box[1];
    int x=PP_L+pp_max(0,(PP_VW-w)/2)-v->sx,y=PP_T+pp_max(0,(PP_VH-h)/2)-v->sy;
    pp_cliprect(x+3,y+3,w,h,black);pp_cliprect(x,y,w,h,white);
    int l=pp_max(x,PP_L),t=pp_max(y,PP_T),r=pp_min(x+w,PP_R),b=pp_min(y+h,PP_B);
    for(unsigned j=0,k=0,m=0,g=0;j<pdf_run_count||k<pdf_shape_count||m<pdf_image_count||g<pdf_group_count;){
        if(m<pdf_image_count&&pdf_images[m].group){m++;continue;}
        if(g<pdf_group_count&&pdf_groups[g].level){g++;continue;}
        if(g<pdf_group_count&&(j==pdf_run_count||pdf_groups[g].order<pdf_runs[j].order)&&(k==pdf_shape_count||pdf_groups[g].order<pdf_shapes[k].order)&&(m==pdf_image_count||pdf_groups[g].order<pdf_images[m].order)){pp_group_draw(g++,x,y,w,h,pw,ph,l,t,r,b);continue;}
        if(m<pdf_image_count&&(j==pdf_run_count||pdf_images[m].order<pdf_runs[j].order)&&(k==pdf_shape_count||pdf_images[m].order<pdf_shapes[k].order)){pdf_image *im=&pdf_images[m++];pp_alpha=im->alpha;pp_blend_mode=im->blend;if(pp_alpha){if(!pp_rgb_mode&&(pp_alpha<1000||pp_blend_mode))pdf_pos_warn=1;pp_image_draw(im,x,y,w,h,pw,ph,l,t,r,b);}continue;}
        if(k<pdf_shape_count&&(j==pdf_run_count||pdf_shapes[k].order<pdf_runs[j].order)){pdf_shape shape=pdf_shapes[k++];shape.color=pp_doc(shape.color);pp_alpha=shape.alpha;pp_blend_mode=shape.blend;if(pp_alpha){if(!pp_rgb_mode&&(pp_alpha<1000||pp_blend_mode))pdf_pos_warn=1;pp_shape_draw(&shape,x,y,w,h,pw,ph,l,t,r,b);}continue;}
        pdf_run run=pdf_runs[j++];run.color=pp_doc(run.color);pdf_run *p=&run;pp_alpha=p->alpha;pp_blend_mode=p->blend;if(!pp_alpha)continue;if(!pp_rgb_mode&&(pp_alpha<1000||pp_blend_mode))pdf_pos_warn=1;if(p->start>=pdf_len||p->n>pdf_len-p->start)continue;
        int xx=x+pp_coord(p->x,pdf_box[0],pw,w),base=y+pp_coord(pdf_box[3],p->y,ph,h);
        int ww=pp_coord(p->w,0,pw,w),hh=pp_coord(p->h,0,ph,h);
        if(ww<1)ww=1;if(hh<1)hh=1;
        if(ww>200000||hh>200000||xx>=r||xx+ww<=l||base-hh*4/5>=b||base+hh/5+1<=t)continue;
        if(pp_rgb_mode&&pp_contrast&&l<r&&t<b){
            int samplex=pp_max(l,pp_min(r-1,xx+ww/2));
            int sampley=pp_max(t,pp_min(b-1,base-hh/2));
            p->color=pp_contrast_ink(p->color,vbe_frame[(unsigned)sampley*VBE_W+(unsigned)samplex]);
            pp_alpha=1000;pp_blend_mode=0; /* Reading mode intentionally makes visible text opaque. */
        }
        if(pp_original_run(p,xx,base,ww,hh,pp_coord(p->emx,0,pw,w),l,t,r,b))continue;
        pt_fallback++;unsigned total=0;for(unsigned i=0;i<p->n;i++)total+=pp_weight((uint8_t)pdf_text[p->start+i]);
        if(!total)continue;
        unsigned rem=0;int at=xx;
        for(unsigned i=0;i<p->n&&at<r;i++){unsigned ch=(uint8_t)pdf_text[p->start+i];unsigned u=rem+(unsigned)ww*pp_weight(ch);int cw=(int)(u/total);rem=u%total;
            if(cw>0&&at+cw>l)pp_glyph(at,base-hh*4/5,cw,hh,ch,l,t,r,b,p->color);at+=cw;
        }
    }
    pp_alpha=1000;pp_blend_mode=0;
    if(!pdf_run_count&&!pdf_shape_count&&!pdf_image_count&&!pdf_group_count&&r-l>=8&&b-t>=16)pp_text(l,t,"Sin texto posicionado.",(unsigned)((r-l)/8),black);
    if(pt_rendered){pp_rect(0,status,sw,24,gray);pp_text(12,status+4,pt_fallback?"Contornos originales parciales | Otros glifos: VGA aproximada.":"Contornos originales compatibles (TrueType/CFF), sin hinting.",76,white);}
    if(pdf_warn||pdf_pos_warn){pp_rect(0,status,sw,24,gray);pp_text(12,status+4,"Vista aproximada | Contenido parcial: elementos no interpretados.",76,pp_ui(14));}
}
/* Return 1 on a view change; no reparsing when panning or zooming. */
static int pp_key(pp_view *v,unsigned *pg,unsigned count,int k){
    if(pp_rgb_mode&&(k=='c'||k=='C')){pp_contrast=!pp_contrast;return 1;}
    if(pp_rgb_mode&&(k=='s'||k=='S')){pp_smooth=!pp_smooth;return 1;}
    if(k=='+'||k=='='||k==305)pp_zoom(v,1);
    else if(k=='-'||k==306)pp_zoom(v,-1);
    else if(k=='0'){v->level=0;v->sx=v->sy=0;}
    else if(k==260){v->sx=v->sy=0;}
    else if(k==261){int w,h;if(pp_size(v->level,&w,&h)){v->sx=pp_max(0,w-PP_VW);v->sy=pp_max(0,h-PP_VH);}}
    else if(k==258)v->sx-=32;else if(k==259)v->sx+=32;
    else if(k==256)v->sy-=32;else if(k==257)v->sy+=32;
    else if(k==310||k==311){
        if(k==310&&*pg>0)--*pg;else if(k==311&&*pg+1<count)++*pg;else return 0;
        v->sx=v->sy=0;if(!pdf_page(*pg))pdf_warn=1;
    }else return 0;
    pp_bound(v);return 1;
}
static int gfx_pdf_position(const char *path,unsigned *pg,unsigned count){
    if(!hd_enter())return 0;
    pp_view v={0,0,0};pp_draw(path,*pg,count,&v);hd_present();gfx_unblank(1);
    for(;;){int k=ex_key();if(k==27||k==304||k==309)break;
        if(pp_key(&v,pg,count,k)){pp_draw(path,*pg,count,&v);hd_present();}
    }gfx_leave();return 1;
}

static int gfx_pdf_rgb(const char *path,unsigned *pg,unsigned count){
    if(!vbe_enter())return 0;
    pp_rgb_mode=1;pp_smooth=1;pp_contrast=1;pp_view v={0,0,0};pp_draw(path,*pg,count,&v);vbe_present();gfx_pas(1);gfx_reg(0x3c4,1,gfx_get(0x3c4,1)&~0x20u);
    for(;;){int k=ex_key();if(k==27||k==307||k==309)break;
        if(pp_key(&v,pg,count,k)){pp_draw(path,*pg,count,&v);vbe_present();}
    }pp_rgb_mode=0;vbe_leave();return 1;
}
