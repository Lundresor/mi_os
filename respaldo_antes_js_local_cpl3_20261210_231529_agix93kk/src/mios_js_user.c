/* Fixed local test payload, linked independently of the kernel. */
#include <stdint.h>
#include <stddef.h>
#include "jerryscript.h"
#include "jerryscript-port.h"
extern size_t strlen(const char *);
#define MAIL ((volatile uint32_t *)0x40080000u)
#define CODE ((volatile uint8_t *)0x40000000u)
#define SUCCESS 0x4a530001u
#define FAILURE 0x4a530002u
#define FATAL 0x4a5300f0u
static unsigned budget, stopped;
static jerry_value_t token;
static __attribute__((noreturn)) void finish(uint32_t n){__asm__ volatile("int $0x81"::"a"(n):"memory","cc");for(;;)__asm__ volatile("ud2");}
void mios_js_log(const char *s){(void)s;}
void mios_js_fatal(int code){MAIL[5]=(uint32_t)code;finish(FATAL);}
static jerry_value_t stop(void *unused){(void)unused;if(budget){--budget;return jerry_undefined();}stopped=1;return jerry_value_copy(token);}
uint32_t mjs_user_main(void){
    unsigned n=MAIL[0];uint16_t cs;__asm__ volatile("mov %%cs,%0":"=r"(cs));MAIL[1]=cs&3u;
    if(MAIL[1]!=3)return FAILURE;
    if(n==5){ volatile uint32_t v=*(volatile uint32_t *)MAIL[6]; return v; }
    if(n==6){ CODE[0]=0;return FAILURE; }
    if(n==9){ mios_js_fatal(77); }
    const char *src=0; unsigned mode=0;
    switch(n){
    case 0:src="6*7===42 && Math.sqrt(144)===12";break;
    case 1:src="[1,2,3].map(n=>n*2).join(',')==='2,4,6' && JSON.parse('{\"a\":7}').a===7";break;
    case 2:src="var = ;";mode=1;break;
    case 3:src="while(true){}";mode=2;break;
    case 4:src="typeof previa==='undefined'";break;
    case 7:src="while(true){}";mode=3;break;
    case 8:src="2+2===4";break;
    case 10:src="throw new Error('prueba')";mode=1;break;
    case 11:src="var previa=42; previa===42";break;
    default:return FAILURE;
    }
    jerry_init(JERRY_INIT_EMPTY);
    if(!jerry_feature_enabled(JERRY_FEATURE_VM_EXEC_STOP))return FAILURE;
    budget=mode==2?64:4096;stopped=0;
    token=jerry_string_sz("Limite local");
    if(mode!=3)jerry_halt_handler(16,stop,0);
    MAIL[7]=0x4a5300aau;
    jerry_value_t v=jerry_eval((const jerry_char_t *)src,strlen(src),JERRY_PARSE_NO_OPTS);
    int ok=mode==1?(jerry_value_is_exception(v)&&!stopped):mode==2?(jerry_value_is_exception(v)&&stopped):(!mode&&jerry_value_is_boolean(v)&&jerry_value_is_true(v));
    jerry_value_free(v);jerry_halt_handler(16,0,0);jerry_value_free(token);
    jerry_heap_stats_t st={0};if(jerry_heap_stats(&st)){MAIL[2]=st.size;MAIL[3]=st.peak_allocated_bytes;ok=ok&&st.size==524280u&&st.peak_allocated_bytes<=st.size;}else ok=0;
    MAIL[4]=stopped;jerry_cleanup();return ok?SUCCESS:FAILURE;
}
