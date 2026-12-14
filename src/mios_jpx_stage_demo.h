/* Pruebas del bloque 14.1.8.3-4, sobre las muestras reales del diagnostico. */
#include "mios_jpx_stage.h"
static int jpx_stage_selftest(void){
    mios_jpx_info i; jpx_coding a,b;const uint8_t *p;unsigned n;
    int opened=pdf_open(jpx_demo_pdf,sizeof jpx_demo_pdf);
    int ok1=opened&&jpx_pdf_stream(5,&i,&p,&n)&&jpx_coding_probe(p,n,&a)&&a.levels==4&&a.layers==1&&a.progression==0&&a.transform==1&&a.quant==0&&a.packet_bytes==85;
    int ok2=opened&&jpx_pdf_stream(6,&i,&p,&n)&&jpx_coding_probe(p,n,&b)&&b.levels==3&&b.layers==1&&b.progression==0&&b.transform==1&&b.quant==0&&b.packet_bytes==32;
    int ok3=ok2&&!jpx_coding_probe(p,n-1,&b);
    const int l1[]={-5,1,19},h1[]={12,1},e1[]={-11,5,-2,9,18};
    const int l2[]={-4,7},h2[]={-18,-12},e2[]={5,-9,14,2};int dst[5];
    int ok4=jpx_inverse53(l1,h1,5,dst);for(unsigned k=0;k<5;k++)if(dst[k]!=e1[k])ok4=0;
    int ok5=jpx_inverse53(l2,h2,4,dst);for(unsigned k=0;k<4;k++)if(dst[k]!=e2[k])ok5=0;
    int r,g,bl;int ok6=jpx_inverse_rct(-1,-10,20,&r,&g,&bl)&&r==17&&g==-3&&bl==-13;
    vga_print(ok1?"[OK] JP2: COD QCD SOT SOD EOC\n":"[FAIL] JP2 codestream\n");
    vga_print(ok2?"[OK] J2K ASCII85: COD QCD SOT SOD EOC\n":"[FAIL] J2K codestream\n");
    vga_print(ok3?"[OK] Codestream truncado rechazado\n":"[FAIL] Codestream truncado\n");
    vga_print(ok4?"[OK] Inversa 5/3: longitud impar\n":"[FAIL] Inversa 5/3 impar\n");
    vga_print(ok5?"[OK] Inversa 5/3: longitud par\n":"[FAIL] Inversa 5/3 par\n");
    vga_print(ok6?"[OK] Transformacion RGB reversible\n":"[FAIL] Transformacion RGB\n");
    vga_print("JPX: paquetes MQ y render pendientes.\n");return ok1&&ok2&&ok3&&ok4&&ok5&&ok6;
}
