#include <stdint.h>
#include <stddef.h>
#include "jerryscript.h"
#include "jerryscript-port.h"
static uint32_t seed=1;
int rand(void){seed=seed*1664525u+1013904223u;return (int)(seed>>1);}
/* MiOS supplies these two functions; memory primitives are in bear_runtime.c. */
extern void mios_js_log(const char *s);
extern void mios_js_fatal(int code) __attribute__((noreturn));
uint64_t __udivmoddi4(uint64_t a,uint64_t b,uint64_t *rem){uint64_t q=0,r=0; if(!b)mios_js_fatal(90);for(int i=0;i<64;i++){uint64_t carry=r>>63;r=(r<<1)|(a>>63);a<<=1;q<<=1;if(carry||r>=b){r-=b;q|=1;}}if(rem)*rem=r;return q;}
uint64_t __udivdi3(uint64_t a,uint64_t b){return __udivmoddi4(a,b,0);}
uint64_t __umoddi3(uint64_t a,uint64_t b){uint64_t r;__udivmoddi4(a,b,&r);return r;}
void jerry_port_init(void){}
void jerry_port_fatal(jerry_fatal_code_t code){mios_js_log("[ERROR] Fatal del motor\n");mios_js_fatal((int)code);}
void jerry_port_log(const char *s){mios_js_log(s);}
double jerry_port_current_time(void){return 0.0;}
int32_t jerry_port_local_tza(double ms){(void)ms;return 0;}
jerry_char_t *jerry_port_path_normalize(const jerry_char_t *s,jerry_size_t n){(void)s;(void)n;return 0;}
void jerry_port_path_free(jerry_char_t *s){(void)s;}
jerry_size_t jerry_port_path_base(const jerry_char_t*s){(void)s;return 0;}
jerry_char_t *jerry_port_source_read(const char*s,jerry_size_t*n){(void)s;if(n)*n=0;return 0;}
void jerry_port_source_free(jerry_char_t*s){(void)s;}
