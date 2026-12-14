/* Samples generated with Pillow/OpenJPEG, lossless, two resolutions. */
static const uint8_t bands_grad[]={223,128,112,6,166,16,70,109,87,182,42,186,182,165,41,56,63,195,234,5,135,212,13,63,48,64,33,153,21,185,159,33,121,213,210,78,159,33,143,255,127};
static const uint8_t bands_grad_expected[]={0,29,58,87,116,145,174,203,13,42,71,100,129,158,187,216,26,55,84,113,142,171,200,229,39,68,97,126,155,184,213,242,52,81,110,139,168,197,226,255,65,94,123,152,181,210,239,12};
static const uint8_t bands_odd[]={207,180,52,7,175,189,32,228,51,183,87,119,8,204,43,95,207,192,38,62,208,88,252,1,0,11,125,93,88,155,45,78,241,231,10,234,41,47,95,10,106,50,151};
static const uint8_t bands_odd_expected[]={20,93,166,239,56,129,202,69,142,215,32,105,178,251,118,191,8,81,154,227,44,167,240,57,130,203,20,93,216,33,106,179,252,69,142};
static const uint8_t bands_checker[]={128,147,243,9,17,79,132,126,22,220,0,0,191};
static const uint8_t bands_checker_expected[]={0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0,0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0,0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0,0,255,0,255,0,255,0,255,255,0,255,0,255,0,255,0};
static const uint8_t bands_flat[]={128,128};
static const uint8_t bands_flat_expected[]={128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128};
static const uint8_t bands_horiz[]={128,207,192,16,20,0,92,175};
static const uint8_t bands_horiz_expected[]={0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255};
static const uint8_t bands_vert[]={128,167,224,8,20,0,92,175};
static const uint8_t bands_vert_expected[]={0,0,0,0,0,0,0,0,255,255,255,255,255,255,255,255,0,0,0,0,0,0,0,0,255,255,255,255,255,255,255,255,0,0,0,0,0,0,0,0,255,255,255,255,255,255,255,255,0,0,0,0,0,0,0,0,255,255,255,255,255,255,255,255};
static int jpx_bands_check(const uint8_t *p,unsigned n,unsigned w,unsigned h,const uint8_t *expected){
 uint8_t out[1024];if(!jpx_gray_onelevel(p,n,w,h,out))return 0;
 for(unsigned i=0;i<w*h;i++)if(out[i]!=expected[i])return 0;return 1;
}
static int jpx_bands_limits(void){uint8_t out[1024];
 for(unsigned i=0;i<sizeof bands_grad;i++)if(jpx_gray_onelevel(bands_grad,i,8,6,out))return 0;
 if(jpx_gray_onelevel(bands_grad,sizeof bands_grad,33,6,out)||jpx_gray_onelevel(bands_grad,sizeof bands_grad,8,1,out)||jpx_gray_onelevel(bands_grad,sizeof bands_grad,8,6,0))return 0;return 1;
}
static void jpx_bands_report(int ok,const char *s){vga_print(ok?"[OK] ":"[ERROR] ");vga_print(s);vga_print("\n");}
static void jpx_bands_selftest(void){
 jpx_bands_report(jpx_bands_check(bands_grad,sizeof bands_grad,8,6,bands_grad_expected),"Gradiente 8x6: 48 pixeles exactos");
 jpx_bands_report(jpx_bands_check(bands_odd,sizeof bands_odd,7,5,bands_odd_expected),"Imagen 7x5: 35 pixeles exactos");
 jpx_bands_report(jpx_bands_check(bands_checker,sizeof bands_checker,8,8,bands_checker_expected),"Damero HH: 64 pixeles exactos");
 jpx_bands_report(jpx_bands_check(bands_horiz,sizeof bands_horiz,8,8,bands_horiz_expected),"Detalle HL: 64 pixeles exactos");
 jpx_bands_report(jpx_bands_check(bands_vert,sizeof bands_vert,8,8,bands_vert_expected),"Detalle LH: 64 pixeles exactos");
 jpx_bands_report(jpx_bands_check(bands_flat,sizeof bands_flat,8,8,bands_flat_expected),"Paquetes vacios: 64 pixeles exactos");
 jpx_bands_report(jpx_bands_limits(),"Limites y truncado de paquetes");
 vga_print("JPX: un nivel gris; RGB DWT y render PDF pendientes.\n");
}
