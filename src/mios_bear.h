#include "bearssl.h"
static br_ssl_client_context bear_client;
static br_x509_minimal_context bear_x509;
static int bear_command(const char *line){
 if(!str_eq_k(line,"tlsversion")&&!str_eq_k(line,"tlsselftest"))return 0;
 if(active_uid){vga_print("Solo administrador.\n");return 1;}
 if(str_eq_k(line,"tlsversion")){vga_print("BearSSL 0.6 | TLS 1.2 | sin transporte ni certificados configurados\n");return 1;}
 static const uint8_t expected[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
 br_sha256_context h;uint8_t out[32],seed[32];unsigned diff=0;
 br_sha256_init(&h);br_sha256_update(&h,"a",1);br_sha256_update(&h,"bc",2);br_sha256_out(&h,out);for(unsigned i=0;i<32;i++)diff|=out[i]^expected[i];
 vga_print(diff?"[ERROR] BearSSL SHA256\n":"[OK] BearSSL SHA256\n");
 if(!crypto_random(seed,32)){vga_print("[ERROR] RDRAND\n");return 1;}
 br_ssl_client_init_full(&bear_client,&bear_x509,0,0);br_ssl_engine_inject_entropy(&bear_client.eng,seed,32);for(unsigned i=0;i<32;i++)((volatile uint8_t*)seed)[i]=0;
 vga_print("[OK] Contexto TLS inicializado y entropia inyectada.\nSin handshake ni confianza X509.\n");return 1;
}
