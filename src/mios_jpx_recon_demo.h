/* DWT fixtures generated using forward lifting in Python; RGB packets from Pillow/OpenJPEG. */
static const int recon_even[]={-128,-54,44,15,0,0,96,-155,-30,72,70,-87,-16,-32,-64,69,73,-41,-47,60,80,-32,16,-27,0,0,48,-48,0,0,192,128,-32,80,-144,16,-64,-128,64,0,-267,21,53,-11,-128,0,0,-256};
static const int recon_even_expected[]={-128,-91,-54,-17,20,57,94,-125,-75,-38,-1,36,73,110,-109,-72,-22,15,52,89,126,-93,-56,-19,31,68,105,-114,-77,-40,-3,34,84,121,-98,-61,-24,13,50,87,-119,-82,-45,-8,29,66,103,-116};
static const int recon_odd[]={-128,-54,20,94,0,0,0,-96,-22,56,102,0,0,16,-64,10,124,-82,0,0,160,0,0,0,0,0,0,0,0,0,16,-96,0,0,64};
static const int recon_odd_expected[]={-128,-91,-54,-17,20,57,94,-112,-75,-38,-1,36,73,110,-96,-59,-22,15,52,89,126,-80,-43,-6,31,68,105,-114,-64,-27,10,47,84,121,-98};
static const int recon_multi[]={-4,2,47,37,44,0,32,-64,-96,27,22,-92,-14,-25,0,-96,-16,-16,145,-86,140,113,47,32,16,-96,-16,-13,-32,61,-34,226,64,0,32,-96,0,16,112,-144,32,0,64,-128,64,-128,-112,32,112,-192,0,64,64,-128,192,-96,-112,32,160,128,0,64,64};
static const int recon_multi_expected[]={-128,-91,-54,-17,20,57,94,-125,-88,-38,-1,36,73,110,-109,-72,-35,2,52,89,126,-93,-56,-19,18,55,92,-114,-77,-40,-3,34,71,108,-111,-74,-24,13,50,87,124,-95,-58,-21,16,66,103,-116,-79,-42,-5,32,69,106,-100,-63,-26,11,48,85,122,-97,-60};
static const int recon_line[]={-136,72,-40,-16,-112,0,0,128,0};
static const int recon_line_expected[]={-128,-78,-28,22,72,122,-84,-34,16};
static const uint8_t recon_rgb0[]={223,129,16,18,30,67,214,124,152,31,129,153,39,212,141,246,243,87,220,65,147,58,88,90,33,197,59,43,191,181,47,50,44,135,94,34,88,207,180,136,17,127,104,141,156,23,68,235,249,126,184,117,134,79,242,27,206,147,51,23,121,140,141,58,251,93,146,194,67,177,119,136,150,63,207,180,148,17,122,173,231,85,124,89,110,55,54,133,46,47,32,76,70,240,216,226,108,254,215,166,125,182,67,39,140,151,215,35,137,45,105,231,83,143};
static const uint8_t recon_rgb1[]={207,180,148,18,83,87,80,21,4,241,179,30,237,146,201,112,188,162,241,214,186,27,98,52,192,214,155,183,77,99,146,234,196,67,231,243,106,124,81,39,223,129,32,9,238,239,122,86,155,199,211,89,138,91,161,232,130,101,85,14,0,38,203,14,44,25,92,240,73,54,136,238,179,14,123,88,224,11,7,223,129,24,12,101,68,105,88,142,255,118,101,242,41,10,212,85,235,242,69,176,81,152,34,244,213,227,249,152,116,149,250,137,119,227,147,132,127};
static const uint8_t recon_rgb_expected[]={0,34,7,37,51,60,74,68,113,111,85,166,148,102,219,185,119,16,222,136,69,3,153,122,40,170,175,77,187,228,114,204,25,151,221,78,188,238,131,225,255,184,6,16,237,43,33,34,80,50,87,117,67,140,154,84,193,191,101,246,228,118,43,9,135,96,46,152,149,83,169,202,120,186,255,157,203,52,194,220,105,231,237,158,12,254,211,49,15,8,86,32,61,123,49,114,160,66,167,197,83,220,234,100,17};
static int jpx_recon_dwt_test(const int *in,const int *exp,unsigned w,unsigned h,unsigned levels){
    int a[1024];for(unsigned i=0;i<w*h;i++)a[i]=in[i];
    if(!jpx_inverse53_2d(a,w,h,levels))return 0;
    for(unsigned i=0;i<w*h;i++)if(a[i]!=exp[i])return 0;return 1;
}
static int jpx_recon_rgb_test(const uint8_t *p,unsigned n,unsigned mct){
    uint8_t a[105];if(!jpx_rgb_ll(p,n,7,5,mct,a))return 0;
    for(unsigned i=0;i<105;i++)if(a[i]!=recon_rgb_expected[i])return 0;return 1;
}
static int jpx_recon_selftest(void){
    int a=jpx_recon_dwt_test(recon_even,recon_even_expected,8,6,1);
    int b=jpx_recon_dwt_test(recon_odd,recon_odd_expected,7,5,1);
    int c=jpx_recon_dwt_test(recon_multi,recon_multi_expected,9,7,3);
    int d=jpx_recon_dwt_test(recon_line,recon_line_expected,1,9,2);
    int e=jpx_recon_rgb_test(recon_rgb0,sizeof recon_rgb0,0);
    int f=jpx_recon_rgb_test(recon_rgb1,sizeof recon_rgb1,1);
    int v[1]={0};uint8_t rgb[105];
    int g=!jpx_inverse53_2d(v,33,1,1)&&!jpx_inverse53_2d(v,1,1,1)&&!jpx_rgb_ll(recon_rgb1,sizeof recon_rgb1-1,7,5,1,rgb)&&!jpx_rgb_ll(recon_rgb1,sizeof recon_rgb1,7,5,2,rgb)&&jpx_sample8(-129)==0&&jpx_sample8(128)==255;
    vga_print(a?"[OK] DWT 2D: 8x6, 48 muestras\n":"[FAIL] DWT par\n");
    vga_print(b?"[OK] DWT 2D: 7x5, 35 muestras\n":"[FAIL] DWT impar\n");
    vga_print(c?"[OK] DWT 2D: 9x7, 3 niveles\n":"[FAIL] DWT multinivel\n");
    vga_print(d?"[OK] DWT: columna 1x9\n":"[FAIL] DWT columna\n");
    vga_print(e?"[OK] RGB directo: 105 canales exactos\n":"[FAIL] RGB directo\n");
    vga_print(f?"[OK] RGB RCT: 105 canales exactos\n":"[FAIL] RGB RCT\n");
    vga_print(g?"[OK] Limites, truncado y clipping\n":"[FAIL] Limites\n");
    vga_print("JPX: subbandas HL/LH/HH y render pendientes.\n");return a&&b&&c&&d&&e&&f&&g;
}
