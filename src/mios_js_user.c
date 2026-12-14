/* Fixed local test payload, linked independently of the kernel. */
#include <stdint.h>
#include <stddef.h>
#include "jerryscript.h"
#include "jerryscript-port.h"
extern size_t strlen(const char *);
#define MAIL ((volatile uint32_t *)0x40080000u)
#define CODE ((volatile uint8_t *)0x40000000u)
#define INPUT ((char *)0x40080400u)
#define OUTPUT ((jerry_char_t *)0x40080100u)
#define INPUT_CAP 2048u
_Static_assert(0x40080100u+512u <= 0x40080400u && 0x40080400u+INPUT_CAP <= 0x40081000u, "Mailbox overlap");
#define OUTPUT_CAP 512u
#define SUCCESS 0x4a530001u
#define FAILURE 0x4a530002u
#define FATAL 0x4a5300f0u
static unsigned budget, stopped;
static const char js_dom_fixture[] =
 "var document=(function(){var nodes=Object.create(null);"
 "nodes.titulo={id:'titulo',textContent:'ARGOS Academic'};"
 "nodes.estado={id:'estado',textContent:'Listo'};"
 "nodes.entrada={id:'entrada',value:''};"
 "var handlers=Object.create(null);"
 "return {getElementById:function(id){return nodes[id]||null;},"
 "addEventListener:function(type,fn){if(type==='keydown'&&typeof fn==='function')handlers[type]=fn;},"
 "dispatchKey:function(key){if(handlers.keydown)handlers.keydown({type:'keydown',key:key});}};})();"
 "document.addEventListener('keydown',function(e){if(e.key==='Enter')"
 "document.getElementById('estado').textContent='Enter recibido';});";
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
    case 12: case 13: case 14: case 16:
        if(MAIL[8]==0 || MAIL[8]>=INPUT_CAP || INPUT[MAIL[8]]!=0 || strlen(INPUT)!=MAIL[8])return FAILURE;
        src=INPUT;break;
    case 15: src=js_dom_fixture;break;
    default:return FAILURE;
    }
    if(n!=14&&n!=16)jerry_init(JERRY_INIT_EMPTY);
    if(!jerry_feature_enabled(JERRY_FEATURE_VM_EXEC_STOP))return FAILURE;
    budget=mode==2?64:4096;stopped=0;
    token=jerry_string_sz("Limite local");
    if(mode!=3)jerry_halt_handler(16,stop,0);
    MAIL[7]=0x4a5300aau;
    jerry_value_t v;
    if(n==16){
        unsigned i=0;while(i<MAIL[8]&&INPUT[i]!=':')i++;
        if(!i||i>=MAIL[8]||i>=40)return FAILURE;
        INPUT[i]=0;
        jerry_value_t realm=jerry_current_realm();
        jerry_value_t fields=jerry_object_get_sz(realm,"htmlFields");
        jerry_value_t val=jerry_string_sz(INPUT+i+1);
        jerry_value_t set=jerry_object_set_sz(fields,INPUT,val);
        int good=jerry_value_is_true(set);
        jerry_value_free(set);jerry_value_free(val);jerry_value_free(fields);jerry_value_free(realm);
        if(!good)return FAILURE;
        v=jerry_undefined();
    }else v=jerry_eval((const jerry_char_t *)src,strlen(src),JERRY_PARSE_NO_OPTS);
    if(n>=12){
        unsigned status=0, len=0;
        if(jerry_value_is_exception(v))status=stopped?3:2;
        else {
            jerry_value_t str=jerry_value_to_string(v);
            if(jerry_value_is_exception(str))status=stopped?3:2;
            else {
                unsigned size=jerry_string_size(str,JERRY_ENCODING_UTF8);
                if(size>=OUTPUT_CAP)status=4;
                else {
                    len=jerry_string_to_buffer(str,JERRY_ENCODING_UTF8,OUTPUT,size);
                    status=len==size?1:5;
                }
            }
            jerry_value_free(str);
        }
        MAIL[9]=status;MAIL[10]=len;
    }
    int ok=mode==1?(jerry_value_is_exception(v)&&!stopped):mode==2?(jerry_value_is_exception(v)&&stopped):(!mode&&jerry_value_is_boolean(v)&&jerry_value_is_true(v));
    if(n>=12)ok=MAIL[9]>=1&&MAIL[9]<=4;
    jerry_value_free(v);jerry_halt_handler(16,0,0);jerry_value_free(token);
    jerry_heap_stats_t st={0};if(jerry_heap_stats(&st)){MAIL[2]=st.size;MAIL[3]=st.peak_allocated_bytes;MAIL[11]=st.allocated_bytes;ok=ok&&st.size==524280u&&st.peak_allocated_bytes<=st.size;}else ok=0;
    MAIL[12]=mode==3?0:(mode==2?64:4096)-budget;MAIL[4]=stopped;if(n<13)jerry_cleanup();return ok?SUCCESS:FAILURE;
}
