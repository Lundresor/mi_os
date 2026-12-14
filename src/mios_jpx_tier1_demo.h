/* Fixtures encoded with Pillow/OpenJPEG; expected values are original samples. */
static const uint8_t t1_black[]={223,128,40,17,80,84,163,111};
static const uint8_t t1_black_expected[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t t1_neutral[]={128};
static const uint8_t t1_neutral_expected[]={128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128};
static const uint8_t t1_gradient[]={223,129,240,18,43,102,159,231,0,207,153,175,26,103,220,40,234,17,144,147,131,46,111,212,152,32,230,88,48,4,185,152,194,71,161,107,180,185,130,221,3,242,164,211,36,23,214,44,254,211,235,144,39,46,196,102,237,210,53,183,210,39,66,187,143};
static const uint8_t t1_gradient_expected[]={0,31,62,93,124,155,186,217,11,42,73,104,135,166,197,228,22,53,84,115,146,177,208,239,33,64,95,126,157,188,219,250,44,75,106,137,168,199,230,5,55,86,117,148,179,210,241,16,66,97,128,159,190,221,252,27,77,108,139,170,201,232,7,38};
static const uint8_t t1_odd[]={207,180,152,17,229,101,72,120,238,70,109,104,241,77,114,179,170,227,190,169,146,186,252,97,135,189,128,53,36,13,89,55,162,85,63,136,21,167,39,253,15};
static const uint8_t t1_odd_expected[]={20,93,166,239,56,129,202,69,142,215,32,105,178,251,118,191,8,81,154,227,44,167,240,57,130,203,20,93,216,33,106,179,252,69,142};
static const uint8_t t1_checker[]={223,129,200,17,128,73,235,201,29,91,244,80,18,31,72,198,51,213,106,33,230,210,38,247,31,214,117,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,85,83};
static const uint8_t t1_checker_expected[]={0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0,0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0,0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0,0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0};
static int jpx_t1_check(const uint8_t *p,unsigned n,unsigned w,unsigned h,const uint8_t *exp){
 jpx_packet q;int16_t v[256];if(!jpx_packet_one(p,n,&q)||q.header+q.length!=n||q.zero_planes>9)return 0;
 unsigned planes=q.included?9-q.zero_planes:0;
 if(!jpx_t1_ll(p+q.header,q.length,w,h,planes,q.passes,v))return 0;
 for(unsigned i=0;i<w*h;i++)if(v[i]+128!=exp[i])return 0;return 1;
}
static int jpx_t1_selftest(void){
 int a=jpx_t1_check(t1_black,sizeof t1_black,8,8,t1_black_expected);
 int b=jpx_t1_check(t1_neutral,sizeof t1_neutral,8,8,t1_neutral_expected);
 int c=jpx_t1_check(t1_gradient,sizeof t1_gradient,8,8,t1_gradient_expected);
 int d=jpx_t1_check(t1_odd,sizeof t1_odd,7,5,t1_odd_expected);
 int e=jpx_t1_check(t1_checker,sizeof t1_checker,8,8,t1_checker_expected);
 jpx_packet q;int16_t v[256];int f=!jpx_packet_one(t1_gradient,sizeof t1_gradient-1,&q)&&!jpx_t1_ll(t1_black,1,17,8,8,22,v)&&!jpx_t1_ll(t1_black,1,8,8,8,21,v);
 vga_print(a?"[OK] Negro: 64 pixeles exactos\n":"[FAIL] Negro\n");
 vga_print(b?"[OK] Gris neutro: 64 pixeles exactos\n":"[FAIL] Gris neutro\n");
 vga_print(c?"[OK] Gradiente: 64 pixeles exactos\n":"[FAIL] Gradiente\n");
 vga_print(d?"[OK] Imagen 7x5: 35 pixeles exactos\n":"[FAIL] Imagen 7x5\n");
 vga_print(e?"[OK] Damero: 64 pixeles exactos\n":"[FAIL] Damero\n");
 vga_print(f?"[OK] Limites y paquete truncado\n":"[FAIL] Limites\n");
 vga_print("JPX: Tier-1 LL limitado; DWT, RGB y render pendientes.\n");return a&&b&&c&&d&&e&&f;
}
