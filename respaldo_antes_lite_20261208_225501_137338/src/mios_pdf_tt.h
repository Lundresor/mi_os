/* Bounded TrueType glyf and CFF1 Type2 subsets: CIDFontType2 / Identity-H, simple WinAnsi.
 * Simple outlines, translated composites, CFF curves and bounded subroutines.
 * No hint execution. Font bytes live in a separate per-page arena. */
#define PT_FONTS 8u
#define PT_POOL (2u*1024u*1024u)
#define PT_CODES 32768u
#define PT_POINTS 384u
#define PT_EDGES 3072u
static uint8_t pt_pool[PT_POOL];
typedef struct {const uint8_t *p;unsigned n,head,loca,locan,glyf,glyfn,units,glyphs,longloc,id;const uint8_t *map;unsigned mapn,simple,cff,cff_chars,cff_charset,cff_strings,cff_global,cff_local;uint16_t cff_gid[256];unsigned cid,fdarray,fdselect,t1;unsigned t1off[256],t1len[256];} pt_font;
static pt_font pt_fonts[PT_FONTS];
static unsigned pt_count,pt_used,pt_active,pt_code_count,pt_capture,pt_start;
static struct {unsigned short gid,advance;unsigned text;} pt_codes[PT_CODES];
static unsigned pt_u16(const uint8_t*p){return (unsigned)p[0]*256+p[1];}
static int pt_s16(const uint8_t*p){unsigned v=pt_u16(p);return v>=32768?(int)v-65536:(int)v;}
static unsigned pt_u32(const uint8_t*p){return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];}
static int pt_table(const uint8_t*p,unsigned n,unsigned tag,unsigned *off,unsigned *len){
    if(n<12)return 0;unsigned count=pt_u16(p+4);if(count>128||count>(n-12)/16)return 0;
    for(unsigned i=0;i<count;i++){const uint8_t*q=p+12+16*i;if(pt_u32(q)==tag){unsigned o=pt_u32(q+8),l=pt_u32(q+12);if(o>n||l>n-o)return 0;*off=o;*len=l;return 1;}}return 0;
}
/* Bounded CFF1 name-keyed Type2 interpreter. No hint execution or arbitrary PostScript. */
typedef struct {const uint8_t *p;unsigned n,count,os,base;} pc_index;
static unsigned pc_off(const uint8_t*p,unsigned n){unsigned v=0;while(n--)v=(v<<8)|*p++;return v;}
static int pc_idx(const uint8_t*p,unsigned n,unsigned *at,pc_index *x){
    unsigned a=*at;if(a>n||n-a<2)return 0;unsigned c=pt_u16(p+a);a+=2;*x=(pc_index){0};x->count=c;if(!c){*at=a;return 1;}
    if(a==n)return 0;unsigned os=p[a++];if(!os||os>4||c+1>(n-a)/os)return 0;unsigned base=a+(c+1)*os,prev=1;
    for(unsigned i=0;i<=c;i++){unsigned v=pc_off(p+a+i*os,os);if(!v||v<prev||v-1>n-base||(!i&&v!=1))return 0;prev=v;}
    *x=(pc_index){p+a,n-base,c,os,base};*at=base+prev-1;return 1;
}
static int pc_item(const uint8_t*p,pc_index x,unsigned i,const uint8_t**q,unsigned *n){if(i>=x.count)return 0;unsigned a=pc_off(x.p+i*x.os,x.os)-1,b=pc_off(x.p+(i+1)*x.os,x.os)-1;if(a>b||b>x.n)return 0;*q=p+x.base+a;*n=b-a;return 1;}
static int pc_num(const uint8_t*p,unsigned n,unsigned *i,unsigned b,int *v,int dict){
    if(b>=32&&b<=246){*v=(int)b-139;return 1;}if(b>=247&&b<=254){if(*i==n)return 0;int a=p[(*i)++];*v=b<=250?((int)b-247)*256+a+108:-((int)b-251)*256-a-108;return 1;}
    if(b==28){if(n-*i<2)return 0;*v=pt_s16(p+*i);*i+=2;return 1;}
    if((dict&&b==29)||(!dict&&b==255)){if(n-*i<4)return 0;unsigned z=pt_u32(p+*i);*i+=4;if(!dict){*v=pt_s16(p+*i-4);return 1;}if(z>0x7fffffff)return 0;*v=(int)z;return 1;}return 0;
}
typedef struct {unsigned cs,charset,priv,plen,sub,ros,fdarray,fdselect;int bad;} pc_dict;
static int pc_dictread(const uint8_t*p,unsigned n,pc_dict*d,int priv){int a[48];unsigned k=0;for(unsigned i=0;i<n;){unsigned b=p[i++];int v;
    if(b==30){int end=0;while(i<n&&!end){unsigned z=p[i++];end=(z>>4)==15||(z&15)==15;}if(!end||k==48)return 0;a[k++]=0;continue;}
    if(b>=32||b==28||b==29){if(k==48||!pc_num(p,n,&i,b,&v,1))return 0;a[k++]=v;continue;}
    if(b==12){if(i==n)return 0;b=256+p[i++];}
    if(!priv&&b==17){if(k!=1||a[0]<0)return 0;d->cs=a[0];}
    if(!priv&&b==15){if(k!=1||a[0]<0)return 0;d->charset=a[0];}
    if(!priv&&b==18){if(k!=2||a[0]<0||a[1]<0)return 0;d->plen=a[0];d->priv=a[1];}
    if(priv&&b==19){if(k!=1||a[0]<0)return 0;d->sub=a[0];}
    if(!priv&&b==286){if(k!=3)return 0;d->ros=1;}
    if(!priv&&(b==292||b==293)){if(k!=1||a[0]<=0)return 0;if(b==292)d->fdarray=a[0];else d->fdselect=a[0];}
    if(!priv&&(b==263||(b==262&&(k!=1||a[0]!=2))))d->bad=1; /* ROS / FDArray / FDSelect / CharstringType */
    k=0;}return k==0;}
/* CFF standard glyph name order, as defined by the format. */
static const char *const pc_names[]={
".notdef","space","exclam","quotedbl","numbersign","dollar","percent","ampersand","quoteright","parenleft","parenright","asterisk","plus","comma","hyphen","period","slash","zero","one","two","three","four","five","six","seven","eight","nine","colon","semicolon","less","equal","greater","question","at","A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z","bracketleft","backslash","bracketright","asciicircum","underscore","quoteleft","a","b","c","d","e","f","g","h","i","j","k","l","m","n","o","p","q","r","s","t","u","v","w","x","y","z","braceleft","bar","braceright","asciitilde","exclamdown","cent","sterling","fraction","yen","florin","section","currency","quotesingle","quotedblleft","guillemotleft","guilsinglleft","guilsinglright","fi","fl","endash","dagger","daggerdbl","periodcentered","paragraph","bullet","quotesinglbase","quotedblbase","quotedblright","guillemotright","ellipsis","perthousand","questiondown","grave","acute","circumflex","tilde","macron","breve","dotaccent","dieresis","ring","cedilla","hungarumlaut","ogonek","caron","emdash","AE","ordfeminine","Lslash","Oslash","OE","ordmasculine","ae","dotlessi","lslash","oslash","oe","germandbls","onesuperior","logicalnot","mu","trademark","Eth","onehalf","plusminus","Thorn","onequarter","divide","brokenbar","degree","thorn","threequarters","twosuperior","registered","minus","eth","multiply","threesuperior","copyright","Aacute","Acircumflex","Adieresis","Agrave","Aring","Atilde","Ccedilla","Eacute","Ecircumflex","Edieresis","Egrave","Iacute","Icircumflex","Idieresis","Igrave","Ntilde","Oacute","Ocircumflex","Odieresis","Ograve","Otilde","Scaron","Uacute","Ucircumflex","Udieresis","Ugrave","Yacute","Ydieresis","Zcaron","aacute","acircumflex","adieresis","agrave","aring","atilde","ccedilla","eacute","ecircumflex","edieresis","egrave","iacute","icircumflex","idieresis","igrave","ntilde","oacute","ocircumflex","odieresis","ograve","otilde","scaron","uacute","ucircumflex","udieresis","ugrave","yacute","ydieresis","zcaron","exclamsmall","Hungarumlautsmall","dollaroldstyle","dollarsuperior","ampersandsmall","Acutesmall","parenleftsuperior","parenrightsuperior","twodotenleader","onedotenleader","zerooldstyle","oneoldstyle","twooldstyle","threeoldstyle","fouroldstyle","fiveoldstyle","sixoldstyle","sevenoldstyle","eightoldstyle","nineoldstyle","commasuperior","threequartersemdash","periodsuperior","questionsmall","asuperior","bsuperior","centsuperior","dsuperior","esuperior","isuperior","lsuperior","msuperior","nsuperior","osuperior","rsuperior","ssuperior","tsuperior","ff","ffi","ffl","parenleftinferior","parenrightinferior","Circumflexsmall","hyphensuperior","Gravesmall","Asmall","Bsmall","Csmall","Dsmall","Esmall","Fsmall","Gsmall","Hsmall","Ismall","Jsmall","Ksmall","Lsmall","Msmall","Nsmall","Osmall","Psmall","Qsmall","Rsmall","Ssmall","Tsmall","Usmall","Vsmall","Wsmall","Xsmall","Ysmall","Zsmall","colonmonetary","onefitted","rupiah","Tildesmall","exclamdownsmall","centoldstyle","Lslashsmall","Scaronsmall","Zcaronsmall","Dieresissmall","Brevesmall","Caronsmall","Dotaccentsmall","Macronsmall","figuredash","hypheninferior","Ogoneksmall","Ringsmall","Cedillasmall","questiondownsmall","oneeighth","threeeighths","fiveeighths","seveneighths","onethird","twothirds","zerosuperior","foursuperior","fivesuperior","sixsuperior","sevensuperior","eightsuperior","ninesuperior","zeroinferior","oneinferior","twoinferior","threeinferior","fourinferior","fiveinferior","sixinferior","seveninferior","eightinferior","nineinferior","centinferior","dollarinferior","periodinferior","commainferior","Agravesmall","Aacutesmall","Acircumflexsmall","Atildesmall","Adieresissmall","Aringsmall","AEsmall","Ccedillasmall","Egravesmall","Eacutesmall","Ecircumflexsmall","Edieresissmall","Igravesmall","Iacutesmall","Icircumflexsmall","Idieresissmall","Ethsmall","Ntildesmall","Ogravesmall","Oacutesmall","Ocircumflexsmall","Otildesmall","Odieresissmall","OEsmall","Oslashsmall","Ugravesmall","Uacutesmall","Ucircumflexsmall","Udieresissmall","Yacutesmall","Thornsmall","Ydieresissmall","001.000","001.001","001.002","001.003","Black","Bold","Book","Light","Medium","Regular","Roman","Semibold"
};
static int pc_fd(const pt_font*f,unsigned gid,unsigned *local){
    unsigned at=f->fdarray;pc_index ix;const uint8_t*q;unsigned n,fd=256;
    if(!pc_idx(f->p,f->n,&at,&ix)||!ix.count||ix.count>256||gid>=f->glyphs)return 0;
    at=f->fdselect;if(!at||at>=f->n)return 0;unsigned fmt=f->p[at++];
    if(fmt==0){if(f->glyphs>f->n-at)return 0;fd=f->p[at+gid];}
    else if(fmt==3){if(f->n-at<2)return 0;unsigned count=pt_u16(f->p+at);at+=2;if(!count||f->n-at<2||count>(f->n-at-2)/3)return 0;
        unsigned prev=0;for(unsigned j=0;j<count;j++){unsigned first=pt_u16(f->p+at+3*j),end=pt_u16(f->p+at+3*j+3),v=f->p[at+3*j+2];if(first!=prev||end<=first||end>f->glyphs||v>=ix.count)return 0;if(gid>=first&&gid<end)fd=v;prev=end;}if(prev!=f->glyphs)return 0;
    }else return 0;
    if(!pc_item(f->p,ix,fd,&q,&n))return 0;pc_dict d={0};if(!pc_dictread(q,n,&d,0)||d.bad)return 0;*local=0;
    if(d.plen){if(d.priv>f->n||d.plen>f->n-d.priv)return 0;pc_dict t={0};if(!pc_dictread(f->p+d.priv,d.plen,&t,1))return 0;if(t.sub){if(t.sub>f->n-d.priv)return 0;at=d.priv+t.sub;pc_index sub;if(!pc_idx(f->p,f->n,&at,&sub))return 0;*local=d.priv+t.sub;}}
    return 1;
}
static int pc_setup(pt_font*f,const uint8_t*p,unsigned n){
    if(n<4||p[0]!=1||p[2]<4||p[2]>n)return 0;unsigned at=p[2],z;pc_index names,top,strings,global,chars,local={0};const uint8_t*q;
    if(!pc_idx(p,n,&at,&names)||names.count!=1||!pc_idx(p,n,&at,&top)||top.count!=1||!pc_idx(p,n,&at,&strings)||!pc_idx(p,n,&at,&global)||!pc_item(p,top,0,&q,&z))return 0;
    pc_dict d={0};if(!pc_dictread(q,z,&d,0)||d.bad||!d.cs||d.cs>=n)return 0;at=d.cs;if(!pc_idx(p,n,&at,&chars)||!chars.count||chars.count>4096)return 0;
    if(d.plen){if(d.priv>n||d.plen>n-d.priv)return 0;pc_dict t={0};if(!pc_dictread(p+d.priv,d.plen,&t,1))return 0;if(t.sub){if(t.sub>n-d.priv)return 0;at=d.priv+t.sub;if(!pc_idx(p,n,&at,&local))return 0;}}
    if(d.charset==1||d.charset==2||(!d.charset&&chars.count>229)||(d.ros&&(!d.charset||!d.fdarray||!d.fdselect))||(!d.ros&&(d.fdarray||d.fdselect)))return 0; /* expert predefined sets not supported */
    if(d.charset){at=d.charset;if(at>=n)return 0;unsigned fmt=p[at++],remain=chars.count-1;while(remain){if(n-at<2)return 0;at+=2;unsigned c=1;if(fmt==1){if(at==n)return 0;c+=p[at++];}else if(fmt==2){if(n-at<2)return 0;c+=pt_u16(p+at);at+=2;}else if(fmt!=0)return 0;if(c>remain)return 0;remain-=c;}}
    *f=(pt_font){0};f->p=p;f->n=n;f->units=1000;f->glyphs=chars.count;f->cff=1;f->cff_chars=d.cs;f->cff_charset=d.charset;f->cid=d.ros;f->fdarray=d.fdarray;f->fdselect=d.fdselect;
    at=p[2];pc_idx(p,n,&at,&names);pc_idx(p,n,&at,&top);f->cff_strings=at;pc_idx(p,n,&at,&strings);f->cff_global=at;
    if(local.count){pc_dict t={0};pc_dictread(p+d.priv,d.plen,&t,1);f->cff_local=d.priv+t.sub;}if(f->cid){unsigned loc;if(!pc_fd(f,0,&loc))return 0;}return 1;
}
static unsigned pc_sid(const pt_font*f,unsigned gid){if(!gid)return 0;if(!f->cff_charset)return gid<229?gid:0;const uint8_t*p=f->p;unsigned at=f->cff_charset,fmt=p[at++],g=1;while(g<=gid){unsigned sid=pt_u16(p+at);at+=2;unsigned c=1;if(fmt==1)c+=p[at++];else if(fmt==2){c+=pt_u16(p+at);at+=2;}if(gid-g<c)return sid+gid-g;g+=c;}return 0;}
static unsigned pc_cid_gid(const pt_font*f,unsigned cid){if(!cid)return 0;unsigned at=f->cff_charset,fmt=f->p[at++],g=1;while(g<f->glyphs){unsigned first=pt_u16(f->p+at);at+=2;unsigned c=1;if(fmt==1)c+=f->p[at++];else if(fmt==2){c+=pt_u16(f->p+at);at+=2;}if(cid>=first&&cid-first<c)return g+cid-first;g+=c;}return 0;}
static void pc_map_winansi(pt_font*f){
    pc_index strings;unsigned at=f->cff_strings;if(!pc_idx(f->p,f->n,&at,&strings))return;
    for(unsigned g=1;g<f->glyphs;g++){unsigned sid=pc_sid(f,g),n=0;const uint8_t*q;if(sid<sizeof(pc_names)/sizeof(pc_names[0])){q=(const uint8_t*)pc_names[sid];while(q[n])n++;}else if(!pc_item(f->p,strings,sid-391,&q,&n))continue;if(!n||n>95)continue;
        for(unsigned c=0;c<256;c++){if(!pdf_enc_WinAnsiEncoding[c]||f->cff_gid[c])continue;const char*name=pdf_gnames[pdf_enc_WinAnsiEncoding[c]-1].name;unsigned i=0;while(i<n&&name[i]&&q[i]==(uint8_t)name[i])i++;if(i==n&&!name[i])f->cff_gid[c]=g;}
    }
}

static int pt_parse(pt_font *f,const uint8_t*p,unsigned n){
    unsigned co,cn;if(n>=4&&p[0]==1&&p[1]==0)return pc_setup(f,p,n);
    if(n>=12&&pt_u32(p)==0x4f54544fu){if(!pt_table(p,n,0x43464620u,&co,&cn))return 0;return pc_setup(f,p+co,cn);}
    unsigned head,hn,loca,ln,glyf,gn,maxp,mn;if(n<12||pt_u32(p)!=0x00010000u||!pt_table(p,n,0x68656164,&head,&hn)||hn<54||!pt_table(p,n,0x6c6f6361,&loca,&ln)||!pt_table(p,n,0x676c7966,&glyf,&gn)||!pt_table(p,n,0x6d617870,&maxp,&mn)||mn<6)return 0;
    unsigned u=pt_u16(p+head+18),ng=pt_u16(p+maxp+4),lf=pt_u16(p+head+50);if(u<16||u>16384||!ng||lf>1||(ng+1)>(ln/(lf?4:2)))return 0;
    *f=(pt_font){p,n,head,loca,ln,glyf,gn,u,ng,lf,0};return 1;
}
static void pt_reset(void){pt_count=pt_used=pt_active=pt_code_count=pt_capture=pt_start=0;}
static int pt_name(pdf_scan s,const char*k,const char*v){pdf_scan q;pdf_tok t;return !pdf_dict(s,k,&q)&&pdf_next(&q,&t)&&pdf_eq(q,t,v);}
/* Unicode cmap formats 4 and 12, only Unicode platform encodings. */
static unsigned pt_cmap_lookup(const pt_font*f,unsigned u){
    unsigned o,n;if(!pt_table(f->p,f->n,0x636d6170,&o,&n)||n<4)return 0;
    const uint8_t*p=f->p+o;unsigned count=pt_u16(p+2);if(count>128||count>(n-4)/8)return 0;
    for(unsigned pass=0;pass<2;pass++)for(unsigned i=0;i<count;i++){
        const uint8_t*r=p+4+8*i;unsigned platform=pt_u16(r),enc=pt_u16(r+2),off=pt_u32(r+4);
        if(!(platform==0||(platform==3&&(enc==1||enc==10)))||off>n||n-off<4)continue;
        const uint8_t*t=p+off;unsigned fmt=pt_u16(t),len=0,gid=0;
        if(!pass&&fmt==12&&n-off>=16){len=pt_u32(t+4);if(len<16||len>n-off)continue;unsigned ng=pt_u32(t+12);if(ng>(len-16)/12)continue;
            unsigned lo=0,hi=ng;while(lo<hi){unsigned mid=lo+(hi-lo)/2;const uint8_t*q=t+16+12*mid;unsigned a=pt_u32(q),b=pt_u32(q+4),g=pt_u32(q+8);if(a>b)break;if(u<a)hi=mid;else if(u>b)lo=mid+1;else{if(g<f->glyphs&&u-a<f->glyphs-g)gid=g+u-a;break;}}
        }else if(pass&&fmt==4&&u<=65535){len=pt_u16(t+2);if(len<16||len>n-off)continue;unsigned seg=pt_u16(t+6);if(!seg||(seg&1))continue;seg/=2;if(seg>(len-16)/8)continue;
            for(unsigned j=0;j<seg;j++){unsigned end=pt_u16(t+14+2*j),start=pt_u16(t+16+2*seg+2*j);if(u>end)continue;if(u<start)break;
                unsigned delta=pt_u16(t+16+4*seg+2*j),at=16+6*seg+2*j,ro=pt_u16(t+at);
                if(!ro)gid=(u+delta)&65535;else if(ro<=len-at&&2*(u-start)<=len-at-ro&&len-at-ro-2*(u-start)>=2){gid=pt_u16(t+at+ro+2*(u-start));if(gid)gid=(gid+delta)&65535;}break;}
        }if(gid&&gid<f->glyphs)return gid;
    }return 0;
}
/* PDF FontFile Type1 binary eexec subset: parse only bounded literal glyph records;
 * never execute PostScript. Standard 1000 units/em, WinAnsi, no OtherSubrs. */
static int t1_ws(unsigned c){return c==0||c==9||c==10||c==12||c==13||c==32;}
static void t1_skip(const uint8_t*p,unsigned n,unsigned*i){while(*i<n){if(t1_ws(p[*i])){++*i;continue;}if(p[*i]=='%'){while(*i<n&&p[*i]!=10&&p[*i]!=13)++*i;continue;}break;}}
static int t1_token(const uint8_t*p,unsigned n,unsigned*i,unsigned*a,unsigned*b){t1_skip(p,n,i);if(*i==n)return 0;*a=*i;while(*i<n&&!t1_ws(p[*i]))++*i;*b=*i;return *b>*a;}
static int t1_eq(const uint8_t*p,unsigned a,unsigned b,const char*s){unsigned j=0;while(a<b&&s[j]&&p[a]==(uint8_t)s[j]){a++;j++;}return a==b&&!s[j];}
static int t1_uint(const uint8_t*p,unsigned a,unsigned b,unsigned*v){unsigned x=0;if(a==b)return 0;while(a<b){unsigned c=p[a++];if(c<'0'||c>'9'||x>1000000)return 0;x=x*10+c-'0';}*v=x;return 1;}
static void t1_decrypt(uint8_t*p,unsigned n,unsigned r){for(unsigned i=0;i<n;i++){unsigned c=p[i];p[i]=(uint8_t)(c^(r>>8));r=((c+r)*52845u+22719u)&65535u;}}
static unsigned t1_find(const uint8_t*p,unsigned n,const char*s){unsigned len=0;while(s[len])len++;if(len>n)return n;for(unsigned i=0;i<=n-len;i++){if(i&&!t1_ws(p[i-1]))continue;unsigned j=0;while(j<len&&p[i+j]==(uint8_t)s[j])j++;if(j==len&&(i+j==n||t1_ws(p[i+j])))return i+j;}return n;}
static int t1_setup(pt_font*f,uint8_t*p,unsigned n,unsigned l1,unsigned l2){
    if(l1>n||l2>n-l1||l2<5||l1<10||p[0]!='%'||p[1]!='!'||t1_find(p,l1,"eexec")==l1)return 0;
    uint8_t*q=p+l1;t1_decrypt(q,l2,55665);q+=4;l2-=4;
    unsigned at=t1_find(q,l2,"/CharStrings");if(at==l2)return 0;unsigned end=at,a,b,num,iv=4;
    unsigned z=t1_find(q,end,"/lenIV");if(z<end){if(!t1_token(q,end,&z,&a,&b))return 0;if(t1_eq(q,a,b,"-1"))iv=255;else if(!t1_uint(q,a,b,&iv)||iv>16)return 0;}
    if(!t1_token(q,l2,&at,&a,&b)||!t1_uint(q,a,b,&num)||!num||num>4096)return 0;
    if(!t1_token(q,l2,&at,&a,&b)||!t1_eq(q,a,b,"dict"))return 0;
    if(!t1_token(q,l2,&at,&a,&b))return 0;if(t1_eq(q,a,b,"dup")){if(!t1_token(q,l2,&at,&a,&b))return 0;}if(!t1_eq(q,a,b,"begin"))return 0;
    *f=(pt_font){0};f->p=p;f->n=n;f->units=1000;f->glyphs=256;f->t1=1;unsigned mapped=0;
    for(unsigned g=0;g<num;g++){unsigned na,nb,len;
        if(!t1_token(q,l2,&at,&na,&nb))return 0;if(t1_eq(q,na,nb,"end"))break;if(q[na]!='/'||nb-na<2||nb-na>128)return 0;
        if(!t1_token(q,l2,&at,&a,&b)||!t1_uint(q,a,b,&len)||!len||len>16384||!t1_token(q,l2,&at,&a,&b)||!(t1_eq(q,a,b,"RD")||t1_eq(q,a,b,"-|")))return 0;
        if(at==l2||!t1_ws(q[at]))return 0;at++;if(len>l2-at||(iv!=255&&len<=iv))return 0;
        if(iv!=255)t1_decrypt(q+at,len,4330);unsigned skip=iv==255?0:iv;
        for(unsigned c=1;c<256;c++)if(pdf_enc_WinAnsiEncoding[c]&&t1_eq(q,na+1,nb,pdf_gnames[pdf_enc_WinAnsiEncoding[c]-1].name)){
            if(f->t1len[c])return 0;f->t1off[c]=(unsigned)(q+at+skip-p);f->t1len[c]=len-skip;f->cff_gid[c]=c;mapped++;}
        at+=len;if(!t1_token(q,l2,&at,&a,&b)||!(t1_eq(q,a,b,"ND")||t1_eq(q,a,b,"|-")||t1_eq(q,a,b,"def")))return 0;
    }return mapped>0;
}
static void pt_select(pdf_scan f,unsigned id){
    pt_active=0;if(!id)return;
    unsigned type1=pt_name(f,"/Subtype","/Type1");
    unsigned simple=(type1||pt_name(f,"/Subtype","/TrueType"))&&pt_name(f,"/Encoding","/WinAnsiEncoding");
    if(!simple&&(!pt_name(f,"/Subtype","/Type0")||!pt_name(f,"/Encoding","/Identity-H")))return;
    for(unsigned i=0;i<pt_count;i++)if(pt_fonts[i].id==id){pt_active=i+1;return;}
    pdf_scan q,d=f,desc;pdf_tok t;unsigned ref,n;const uint8_t *p;
    if(pt_count==PT_FONTS)return;
    if(!simple&&(pdf_dict(f,"/DescendantFonts",&q)||!pdf_next(&q,&t)||!pdf_eq(q,t,"[")||!pdf_ref(&q,&ref)||!pdf_next(&q,&t)||!pdf_eq(q,t,"]")||!pdf_obj(ref,&d)||(!pt_name(d,"/Subtype","/CIDFontType2")&&!pt_name(d,"/Subtype","/CIDFontType0"))))return;
    unsigned cid0=!simple&&pt_name(d,"/Subtype","/CIDFontType0");
    unsigned mapref=0;if(!simple&&!cid0){int map=pdf_dict(d,"/CIDToGIDMap",&q);if(map!=-1&&(map||(!pt_name(d,"/CIDToGIDMap","/Identity")&&!pdf_ref(&q,&mapref))))return;}
    if(pdf_dict(d,"/FontDescriptor",&desc)||!pdf_deref_dict(&desc))return;
    if(simple){unsigned flags;if(pdf_dict(desc,"/Flags",&q)||!pdf_getnum(&q,&flags)||!(flags&32)||(flags&4))return;}
    unsigned t1l1=0,t1l2=0,classic=0;
    if(type1&&!pdf_dict(desc,"/FontFile",&q)){if(!pdf_ref(&q,&ref)||!pdf_obj(ref,&q))return;pdf_scan z;if(pdf_dict(q,"/Length1",&z)||!pdf_getnum(&z,&t1l1)||pdf_dict(q,"/Length2",&z)||!pdf_getnum(&z,&t1l2))return;classic=1;}
    int ff=pdf_dict(desc,"/FontFile2",&q);if(!classic){
    if(ff){if(ff!=-1||pdf_dict(desc,"/FontFile3",&q)||!pdf_ref(&q,&ref)||!pdf_obj(ref,&q)||!(pt_name(q,"/Subtype","/OpenType")||(type1&&pt_name(q,"/Subtype","/Type1C"))||(cid0&&pt_name(q,"/Subtype","/CIDFontType0C"))))return;}
    else if(!pdf_ref(&q,&ref))return;}
    if(!pdf_stream_data(ref,pt_pool+pt_used,PT_POOL-pt_used,&p,&n)||n>PT_POOL-pt_used)return;
    pt_font a;if(p!=pt_pool+pt_used)for(unsigned i=0;i<n;i++)pt_pool[pt_used+i]=p[i];
    if(classic){if(!t1_setup(&a,pt_pool+pt_used,n,t1l1,t1l2))return;}else if(!pt_parse(&a,pt_pool+pt_used,n))return;
    unsigned used=n;a.simple=simple;if(a.cff){if(a.cid){if(!cid0)return;}else{if(!simple||!type1)return;pc_map_winansi(&a);}}else if((type1&&!a.t1)||cid0)return;
    if(mapref){unsigned mn;const uint8_t*mp;if(!pdf_stream_data(mapref,pt_pool+pt_used+used,PT_POOL-pt_used-used,&mp,&mn)||!mn||(mn&1)||mn>131072||mn>PT_POOL-pt_used-used)return;
        a.map=pt_pool+pt_used+used;a.mapn=mn;if(mp!=a.map)for(unsigned i=0;i<mn;i++)pt_pool[pt_used+used+i]=mp[i];used+=mn;}
    a.id=id;pt_fonts[pt_count++]=a;pt_used+=used;pt_active=pt_count;
}
static void pt_note(unsigned code,unsigned text){
    if(!pt_capture||!pt_active)return;
    const pt_font*f=&pt_fonts[pt_active-1];unsigned gid=code;
    if(f->simple){if(code>=256||!pdf_enc_WinAnsiEncoding[code]){pt_capture=0;return;}
        const uint32_t*u=pdf_gnames[pdf_enc_WinAnsiEncoding[code]-1].u;if(!(gid=(f->cff||f->t1)?f->cff_gid[code]:u[1]?0:pt_cmap_lookup(f,u[0]))){pt_capture=0;return;}}
    else if(f->cid){if(!(gid=pc_cid_gid(f,code))&&code){pt_capture=0;return;}}
    else if(f->map){if(code>=f->mapn/2){pt_capture=0;return;}gid=pt_u16(f->map+2*code);}
    if(pt_code_count==PT_CODES||gid>=f->glyphs){pt_capture=0;return;}
    unsigned w=pdf_widths[code];if(w==65535)w=pdf_width_default;
    if(w==65535||w>10000){pt_capture=0;return;}
    pt_codes[pt_code_count].gid=(unsigned short)gid;pt_codes[pt_code_count].advance=(unsigned short)w;pt_codes[pt_code_count++].text=text;
}
typedef struct {int x,y;unsigned on;} pt_point;
typedef struct {int x,y,u,v;} pt_edge;
static pt_point pt_points[PT_POINTS];static pt_edge pt_edges[PT_EDGES];static unsigned pt_ne,pt_keep_horizontal;
static int pt_edge_add(pt_point a,pt_point b){if(a.y==b.y&&!pt_keep_horizontal)return 1;if(pt_ne==PT_EDGES)return 0;pt_edges[pt_ne++]=(pt_edge){a.x,a.y,b.x,b.y};return 1;}
static pt_point pt_mid(pt_point a,pt_point b){return (pt_point){(a.x+b.x)/2,(a.y+b.y)/2,1};}
static int pt_curve(pt_point a,pt_point c,pt_point b){pt_point p=a;for(int i=1;i<=8;i++){int j=8-i;pt_point q={(j*j*a.x+2*j*i*c.x+i*i*b.x)/64,(j*j*a.y+2*j*i*c.y+i*i*b.y)/64,1};if(!pt_edge_add(p,q))return 0;p=q;}return 1;}
static unsigned pt_loc(const pt_font*f,unsigned id){const uint8_t*p=f->p+f->loca+id*(f->longloc?4:2);return f->longloc?pt_u32(p):2*pt_u16(p);}
/* Coordinates transformed to quarter pixels relative to baseline, with strict limits. */
static int pt_outline_rec(const pt_font*f,unsigned id,int emx,int emy,unsigned depth,unsigned *budget){
    if(depth>=8||!*budget||id>=f->glyphs)return 0;--*budget;
    unsigned a=pt_loc(f,id),b=pt_loc(f,id+1);if(a>b||b>f->glyfn)return 0;if(a==b)return 1;if(b-a<10)return 0;
    const uint8_t*p=f->p+f->glyf+a;unsigned n=b-a,i=10;int nc=pt_s16(p);
    if(nc==-1){unsigned flags,parts=0,instr=0;do{
        if(n-i<4||++parts>32)return 0;flags=pt_u16(p+i);unsigned child=pt_u16(p+i+2);i+=4;
        /* XY offsets, F2Dot14 matrix. Point matching remains unsupported. */
        if(!(flags&2)||((flags&2048)&&(flags&4096)))return 0;
        int dx,dy;if(flags&1){if(n-i<4)return 0;dx=pt_s16(p+i);dy=pt_s16(p+i+2);i+=4;}
        else{if(n-i<2)return 0;dx=p[i];dy=p[i+1];i+=2;if(dx>=128)dx-=256;if(dy>=128)dy-=256;}
        if(dx<-(int)f->units*4||dx>(int)f->units*4||dy<-(int)f->units*4||dy>(int)f->units*4)return 0;
        int xx=16384,xy=0,yx=0,yy=16384;unsigned trans=flags&(8|64|128);
        if(trans==8){if(n-i<2)return 0;xx=yy=pt_s16(p+i);i+=2;}
        else if(trans==64){if(n-i<4)return 0;xx=pt_s16(p+i);yy=pt_s16(p+i+2);i+=4;}
        else if(trans==128){if(n-i<8)return 0;xx=pt_s16(p+i);yx=pt_s16(p+i+2);xy=pt_s16(p+i+4);yy=pt_s16(p+i+6);i+=8;}else if(trans)return 0;
        if(flags&2048){int x=dx,y=dy;dx=xx*x/16384+xy*y/16384;dy=yx*x/16384+yy*y/16384;}
        if(dx<-(int)f->units*4||dx>(int)f->units*4||dy<-(int)f->units*4||dy>(int)f->units*4)return 0;
        dx=dx*emx*4/(int)f->units;dy=-dy*emy*4/(int)f->units;
        unsigned start=pt_ne,keep=pt_keep_horizontal;pt_keep_horizontal=keep||trans;
        int ok=pt_outline_rec(f,child,emx,emy,depth+1,budget);pt_keep_horizontal=keep;if(!ok)return 0;
        for(unsigned j=start;j<pt_ne;j++){pt_edge*e=&pt_edges[j];if(trans){int x=e->x,y=e->y,u=e->u,v=e->v;
            e->x=xx*x/16384-(xy*y/16384)*emx/emy;e->y=yy*y/16384-(yx*x/16384)*emy/emx;
            e->u=xx*u/16384-(xy*v/16384)*emx/emy;e->v=yy*v/16384-(yx*u/16384)*emy/emx;}
            e->x+=dx;e->u+=dx;e->y+=dy;e->v+=dy;
            if(e->x < -8192||e->x>8192||e->u < -8192||e->u>8192||e->y < -8192||e->y>8192||e->v < -8192||e->v>8192)return 0;}
        instr|=flags&256;
    }while(flags&32);if(instr){if(n-i<2||pt_u16(p+i)>n-i-2)return 0;}return 1;}
    if(nc==0)return 1;if(nc<0||nc>64||(unsigned)nc>(n-i)/2)return 0;
    unsigned ends[64],np=0;for(int k=0;k<nc;k++){unsigned e=pt_u16(p+i);i+=2;if(e>=PT_POINTS||(k&&e<np))return 0;ends[k]=e;np=e+1;}
    if(n-i<2)return 0;unsigned instr=pt_u16(p+i);i+=2;if(instr>n-i)return 0;i+=instr;
    uint8_t flags[PT_POINTS];for(unsigned k=0;k<np;){if(i==n)return 0;unsigned flag=p[i++],rep=1;if(flag&8){if(i==n)return 0;rep+=p[i++];}if(rep>np-k)return 0;while(rep--)flags[k++]=flag;}
    for(unsigned axis=0;axis<2;axis++){int v=0;unsigned sh=axis?4:2,same=axis?32:16;for(unsigned k=0;k<np;k++){int d=0;if(flags[k]&sh){if(i==n)return 0;d=p[i++];if(!(flags[k]&same))d=-d;}else if(!(flags[k]&same)){if(n-i<2)return 0;d=pt_s16(p+i);i+=2;}v+=d;if(v<-(int)f->units*4||v>(int)f->units*4)return 0;int z=v*(axis?emy:emx)*4/(int)f->units;if(axis)pt_points[k].y=-z;else pt_points[k].x=z;pt_points[k].on=flags[k]&1;}}
    unsigned first=0;for(int k=0;k<nc;k++){unsigned last=ends[k],count=last-first+1;pt_point a=pt_points[first],b=pt_points[last],start=a,prev,ctrl={0};unsigned j=first,steps=count;int off=0;
        if(a.on){j++;steps--;}else if(b.on){start=b;steps--;}else start=pt_mid(a,b);prev=start;
        for(unsigned z=0;z<steps;z++){pt_point q=pt_points[j++];if(q.on){if(off){if(!pt_curve(prev,ctrl,q))return 0;off=0;}else if(!pt_edge_add(prev,q))return 0;prev=q;}else{if(off){pt_point mid=pt_mid(ctrl,q);if(!pt_curve(prev,ctrl,mid))return 0;prev=mid;}ctrl=q;off=1;}}
        if(off){if(!pt_curve(prev,ctrl,start))return 0;}else if(!pt_edge_add(prev,start))return 0;first=last+1;
    }return 1;
}

/* Operands and coordinates bounded to avoid arithmetic overflow; fractional Type2
 * operands are rejected rather than silently shifting contours. */
typedef struct {int a[48];unsigned k,stems,width,open,budget;int x,y,sx,sy,ex,ey;} pc_state;
static int pc_point(pc_state*s,int x,int y,pt_point*q){if(x< -4000||x>4000||y< -4000||y>4000)return 0;*q=(pt_point){x*s->ex*4/1000,-y*s->ey*4/1000,1};return 1;}
static int pc_close(pc_state*s){pt_point a,b;if(!s->open)return 1;s->open=0;return pc_point(s,s->x,s->y,&a)&&pc_point(s,s->sx,s->sy,&b)&&pt_edge_add(a,b);}
static int pc_move(pc_state*s,int x,int y){if(!pc_close(s))return 0;s->x+=x;s->y+=y;pt_point p;if(!pc_point(s,s->x,s->y,&p))return 0;s->sx=s->x;s->sy=s->y;s->open=1;return 1;}
static int pc_line(pc_state*s,int x,int y){pt_point a,b;if(!s->open||!pc_point(s,s->x,s->y,&a))return 0;s->x+=x;s->y+=y;return pc_point(s,s->x,s->y,&b)&&pt_edge_add(a,b);}
static int pc_curve(pc_state*s,int x,int y,int u,int v,int w,int z){pt_point a,b,c,d;if(!s->open||!pc_point(s,s->x,s->y,&a)||!pc_point(s,s->x+x,s->y+y,&b)||!pc_point(s,s->x+x+u,s->y+y+v,&c))return 0;s->x+=x+u+w;s->y+=y+v+z;if(!pc_point(s,s->x,s->y,&d))return 0;
    pt_point prev=a;for(int i=1;i<=8;i++){int j=8-i;pt_point q={(j*j*j*a.x+3*j*j*i*b.x+3*j*i*i*c.x+i*i*i*d.x)/512,(j*j*j*a.y+3*j*j*i*b.y+3*j*i*i*c.y+i*i*i*d.y)/512,1};if(!pt_edge_add(prev,q))return 0;prev=q;}return 1;}
static int pc_exec(const pt_font*f,const uint8_t*p,unsigned n,pc_state*s,unsigned depth){
    if(depth>=8)return 0;for(unsigned i=0;i<n;){if(!s->budget)return 0;--s->budget;unsigned b=p[i++],k=s->k;int *a=s->a,v;
        if(b>=32||b==28){if(b==255&&(n-i<4||p[i+2]||p[i+3]))return 0;if(k==48||!pc_num(p,n,&i,b,&v,0)||v< -16000||v>16000)return 0;a[s->k++]=v;continue;}
        if(b==10||b==29){if(!k)return 0;int index=a[--s->k];unsigned at=b==10?f->cff_local:f->cff_global;pc_index sub;const uint8_t*q;unsigned len;if(!at||!pc_idx(f->p,f->n,&at,&sub)||sub.count>4096)return 0;index+=sub.count<1240?107:1131;if(index<0||!pc_item(f->p,sub,index,&q,&len)||pc_exec(f,q,len,s,depth+1)!=2)return 0;continue;}
        if(b==11)return depth?2:0;
        if(b==1||b==3||b==18||b==23||b==19||b==20){if(!s->width){if(k&1){a++;k--;}s->width=1;}if(k&1||s->stems+k/2>96)return 0;s->stems+=k/2;if(b==19||b==20){unsigned z=(s->stems+7)/8;if(z>n-i)return 0;i+=z;}s->k=0;continue;}
        if(b==4||b==21||b==22){unsigned need=b==21?2:1;if(!s->width){if(k==need+1){a++;k--;}s->width=1;}if(k!=need||!pc_move(s,b==4?0:a[0],b==21?a[1]:b==4?a[0]:0))return 0;}
        else if(b==5){if(k<2||k%2)return 0;for(unsigned j=0;j<k;j+=2)if(!pc_line(s,a[j],a[j+1]))return 0;}
        else if(b==6||b==7){if(!k)return 0;unsigned hor=b==6;for(unsigned j=0;j<k;j++,hor=!hor)if(!pc_line(s,hor?a[j]:0,hor?0:a[j]))return 0;}
        else if(b==8){if(k<6||k%6)return 0;for(unsigned j=0;j<k;j+=6)if(!pc_curve(s,a[j],a[j+1],a[j+2],a[j+3],a[j+4],a[j+5]))return 0;}
        else if(b==24){if(k<8||(k-2)%6)return 0;for(unsigned j=0;j<k-2;j+=6)if(!pc_curve(s,a[j],a[j+1],a[j+2],a[j+3],a[j+4],a[j+5]))return 0;if(!pc_line(s,a[k-2],a[k-1]))return 0;}
        else if(b==25){if(k<8||(k-6)%2)return 0;unsigned j=0;for(;j<k-6;j+=2)if(!pc_line(s,a[j],a[j+1]))return 0;if(!pc_curve(s,a[j],a[j+1],a[j+2],a[j+3],a[j+4],a[j+5]))return 0;}
        else if(b==26||b==27){if(k<4||(k%4>1))return 0;unsigned j=k%4;int extra=j?a[0]:0;for(;j<k;j+=4){if(b==26){if(!pc_curve(s,extra,a[j],a[j+1],a[j+2],0,a[j+3]))return 0;}else if(!pc_curve(s,a[j],extra,a[j+1],a[j+2],a[j+3],0))return 0;extra=0;}}
        else if(b==30||b==31){if(k<4||k%4>1)return 0;unsigned hor=b==31,j=0;while(k-j>=4){int extra=k-j==5?a[j+4]:0;if(hor){if(!pc_curve(s,a[j],0,a[j+1],a[j+2],extra,a[j+3]))return 0;}else if(!pc_curve(s,0,a[j],a[j+1],a[j+2],a[j+3],extra))return 0;j+=4;hor=!hor;}}
        else if(b==14){if(depth||k>1||(s->width&&k))return 0;return pc_close(s)?1:0;}
        else return 0; /* flex, arithmetic, seac and unsupported operators fall back */
        s->k=0;
    }return 0;
}
static int pc_outline(const pt_font*f,unsigned gid,int ex,int ey){pc_index chars;unsigned at=f->cff_chars,n;const uint8_t*p;pc_state s={0};s.ex=ex;s.ey=ey;s.budget=20000;if(!pc_idx(f->p,f->n,&at,&chars)||!pc_item(f->p,chars,gid,&p,&n))return 0;if(f->cid){pt_font a=*f;if(!pc_fd(f,gid,&a.cff_local))return 0;return pc_exec(&a,p,n,&s,0)==1;}return pc_exec(f,p,n,&s,0)==1;}

static int t1_outline(const pt_font*f,unsigned gid,int ex,int ey){
    if(gid>=256||!f->t1len[gid]||f->t1off[gid]>f->n||f->t1len[gid]>f->n-f->t1off[gid])return 0;
    const uint8_t*p=f->p+f->t1off[gid];unsigned n=f->t1len[gid];pc_state s={0};s.ex=ex;s.ey=ey;int a[48];unsigned k=0,started=0;
    for(unsigned i=0;i<n;){unsigned b=p[i++];int v;if(b>=32){if(k==48)return 0;if(b==255){if(n-i<4)return 0;unsigned z=pt_u32(p+i);i+=4;if(z>16000&&z<0xffffc180u)return 0;v=z>0x7fffffffu?-(int)(0u-z):(int)z;}else if(!pc_num(p,n,&i,b,&v,0))return 0;if(v< -16000||v>16000)return 0;a[k++]=v;continue;}
        if(b==13){if(k!=2||started)return 0;s.x=a[0];s.y=0;started=1;}
        else if(b==1||b==3){if(k!=2)return 0;}
        else if(b==4||b==21||b==22){if(!started||k!=(b==21?2u:1u)||!pc_move(&s,b==4?0:a[0],b==21?a[1]:b==4?a[0]:0))return 0;}
        else if(b==5){if(k!=2||!pc_line(&s,a[0],a[1]))return 0;}
        else if(b==6||b==7){if(k!=1||!pc_line(&s,b==6?a[0]:0,b==7?a[0]:0))return 0;}
        else if(b==8){if(k!=6||!pc_curve(&s,a[0],a[1],a[2],a[3],a[4],a[5]))return 0;}
        else if(b==30||b==31){if(k!=4)return 0;if(b==30){if(!pc_curve(&s,0,a[0],a[1],a[2],a[3],0))return 0;}else if(!pc_curve(&s,a[0],0,a[1],a[2],0,a[3]))return 0;}
        else if(b==9){if(k||!pc_close(&s))return 0;}
        else if(b==14){return started&&!k&&pc_close(&s);}
        else if(b==12){if(i==n)return 0;unsigned op=p[i++];if(op==12){if(k<2||!a[k-1]||a[k-2]%a[k-1])return 0;a[k-2]/=a[k-1];k--;continue;}if(op==0){if(k)return 0;}else if(op==1||op==2){if(k!=6)return 0;}else return 0;}
        else return 0; /* subr, seac, flex, other PostScript operators fall back */
        k=0;
    }return 0;
}
static int pt_outline(const pt_font*f,unsigned id,int emx,int emy){
    pt_ne=pt_keep_horizontal=0;unsigned budget=128;if(emx<1||emy<1||emx>512||emy>512)return 0;
    if(!(f->t1?t1_outline(f,id,emx,emy):f->cff?pc_outline(f,id,emx,emy):pt_outline_rec(f,id,emx,emy,0,&budget))){pt_ne=0;return 0;}unsigned k=0;for(unsigned j=0;j<pt_ne;j++)if(pt_edges[j].y!=pt_edges[j].v)pt_edges[k++]=pt_edges[j];pt_ne=k;return 1;
}
