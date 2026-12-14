#ifndef MIOS_JPX_IRREV_DEMO_H
#define MIOS_JPX_IRREV_DEMO_H
#include "mios_jpx_irrev.h"
/* Vectors generated independently with a double precision forward transform. */
static const int32_t jpi_even[]={-6419059,-3694488,837748,3526750,278528,0,89890,-12074564};
static const int32_t jpi_even_ref[]={-6881280,-5570560,-3866624,-1769472,720896,3604480,6881280,-3276800};
static const int32_t jpi_odd[]={-6419059,-3694488,556919,5812918,278528,0,-868352};
static const int32_t jpi_odd_ref[]={-6881280,-5570560,-3866624,-1769472,720896,3604480,6881280};
static const int32_t jpi_multi[]={-1104440,84892,5387,-1282325,380605,-4918669,-5148583,3478220,-1611255,1698302,-2826834,-412562,-660583,-2914055,2363750,2258740,2026789,6069897,2102093,-1265261,637018,1102420,-8344965,1329818,457402,-3939068,5390325,1128379,-2474639,3630133,-4489834,-3868923,3261563,8756718,4571496,6831971,5880391,-288662,-1894150,1759386,1875323,-11628067,-11419807,8008159,8756723,1802497,-4908570,-8596338,-3440141,-6927624,-5067533,-2787074,4818603,-10188618,867284,523788,-4241217,579341,-2445321,7819841,3575027,12195705,-625937};
static const int32_t jpi_multi_ref[]={-6881280,-5570560,-3866624,-1769472,720896,3604480,6881280,-3276800,786432,5242880,-3735552,1507328,-6684672,-655360,5767168,-1245184,5963776,-262144,-6094848,2293760,-2752512,6422528,2162688,-1703936,-5177344,5570560,2883584,589824,-1310720,-2818048,-3932160,-4653056,-4980736,-4915200,-4456448,-3604480,-2359296,-720896,1310720,3735552,6553600,-4063232,-458752,3538944,-5898240,-1114112,4063232,-4194304,1769472,-5701632,1048576,-5636096,1900544,-3997696,4325376,-786432,-5505024,3997696,65536,-3473408,-6619136,4456448,2097152};
static const int32_t jpi_column[]={-6222508,1282918,494560,-917752,5259564,278528,0,-466397,-7512611};
static const int32_t jpi_column_ref[]={-6881280,-5570560,-3866624,-1769472,720896,3604480,6881280,-3276800,786432};
static const uint8_t jpi_real_qcd[]={66,95,82,80,5,80,5,80,71,87,211,87,211,87,98};
static const uint8_t jpi_real_exp[]={11,10,10,10,10,10,10};
static const uint16_t jpi_real_mant[]={1874,5,5,71,2003,2003,1890};
static int jpi_test_dwt(const int32_t *a,const int32_t *ref,unsigned w,unsigned h,unsigned levels){
 int32_t work[128];unsigned n=w*h;if(n>128)return 0;
 for(unsigned i=0;i<n;i++)work[i]=a[i];if(!jpi_inverse97_2d(work,w,h,levels))return 0;
 for(unsigned i=0;i<n;i++){int64_t d=(int64_t)work[i]-ref[i];if(d>3277||d<-3277)return 0;}return 1;
}
static int jpi_test_qcd(void){jpi_quant q;
 if(!jpi_quant_read(jpi_real_qcd,sizeof jpi_real_qcd,2,&q)||q.style!=2||q.n!=7||q.guard!=2)return 0;
 for(unsigned i=0;i<7;i++)if(q.exp[i]!=jpi_real_exp[i]||q.mant[i]!=jpi_real_mant[i])return 0;
 const uint8_t derived[]={0x41,0x50,0x00};if(!jpi_quant_read(derived,3,3,&q)||q.style!=1||q.n!=10)return 0;
 for(unsigned i=0;i<10;i++)if(q.exp[i]!=(i?10-(i-1)/3:10)||q.mant[i])return 0;
 return 1;
}
static int jpi_test_dequant(void){int32_t step,v;
 if(!jpi_step(8,0,8,1024,&step)||step!=98304)return 0;
 if(!jpi_dequant(3,step,&v)||v!=344064||!jpi_dequant(-3,step,&v)||v!=-344064||!jpi_dequant(0,step,&v)||v)return 0;
 if(!jpi_step(8,2,10,0,&step)||step!=65536||!jpi_step(8,1,10,0,&step)||step!=32768)return 0;
 return 1;
}
static int jpi_test_ict(void){uint8_t out[3];
 if(!jpi_ict(0,0,0,out)||out[0]!=128||out[1]!=128||out[2]!=128)return 0;
 if(!jpi_ict(20*65536,-30*65536,40*65536,out)||out[0]!=204||out[1]!=130||out[2]!=95)return 0;
 if(!jpi_ict(120*65536,100*65536,-100*65536,out)||out[0]!=108||out[1]!=255||out[2]!=255)return 0;
 return 1;
}
static int jpi_test_limits(void){int32_t x[2]={JPI_LIMIT,JPI_LIMIT},o[2],step;uint8_t rgb[3];jpi_quant q;
 return !jpi_inverse97(x,2,o)&&!jpi_inverse97(x,0,o)&&!jpi_inverse97(x,257,o)&&!jpi_inverse97_2d(x,257,1,1)&&!jpi_quant_read(jpi_real_qcd,sizeof jpi_real_qcd-1,2,&q)&&!jpi_step(8,0,31,0,&step)&&!jpi_dequant(32767,JPI_LIMIT,&step)&&!jpi_ict(JPI_LIMIT+1,0,0,rgb);
}
static int jpi_selftest(void){int ok[8]={jpi_test_dwt(jpi_even,jpi_even_ref,8,1,1),jpi_test_dwt(jpi_odd,jpi_odd_ref,7,1,1),jpi_test_dwt(jpi_multi,jpi_multi_ref,9,7,3),jpi_test_dwt(jpi_column,jpi_column_ref,1,9,2),jpi_test_qcd(),jpi_test_dequant(),jpi_test_ict(),jpi_test_limits()};
 const char *name[]={"DWT 9/7: longitud par","DWT 9/7: longitud impar","DWT 9/7 2D: 3 niveles","DWT 9/7: columna 1x9","QCD real y cuantificacion derivada","Descuantificacion: signo y ganancia","ICT: RGB y saturacion","Limites y QCD truncado"};int all=1;
 for(unsigned i=0;i<8;i++){vga_print(ok[i]?"[OK] ":"[ERROR] ");vga_print(name[i]);vga_print("\n");all&=ok[i];}vga_print("JPX: primitivas 9/7, QCD e ICT; render irreversible pendiente.\n");return all;
}
#endif
