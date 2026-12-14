/* JerryScript 3.0.0 - local trusted programs only, no web bindings. */
#include "jerryscript.h"
static unsigned js_last_heap,js_last_peak,js_last_hits,js_count;
static unsigned js_budget,js_stopped;
static jerry_value_t js_stop_token;
void mios_js_log(const char *s){unsigned n=0;while(s&&*s&&n++<256){unsigned char c=*s++;vga_putc(c=='\n'||(c>=32&&c<127)?c:'?');}}
void mios_js_fatal(int code){__asm__ volatile("cli");vga_print("\n[ERROR] Fatal JavaScript. Reinicia MiOS; no se guarda automaticamente. Codigo: ");info_num((unsigned)code);vga_putc('\n');for(;;)__asm__ volatile("hlt");}
static jerry_value_t js_stop(void *unused){(void)unused;js_last_hits++;if(js_budget){js_budget--;return jerry_undefined();}js_stopped=1;return jerry_value_copy(js_stop_token);}
static int js_cpu_ok(void){unsigned a,b,c,d;info_cpuid(1,&a,&b,&c,&d);return (d&1)!=0;}
static unsigned js_fpu_begin(unsigned char *state){unsigned cr0;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));unsigned next=(cr0&~12u)|2u;__asm__ volatile("mov %0,%%cr0; fnsave (%1); fwait; fninit"::"r"(next),"r"(state):"memory");return cr0;}
static void js_fpu_end(unsigned cr0,unsigned char *state){__asm__ volatile("frstor (%0); mov %1,%%cr0"::"r"(state),"r"(cr0):"memory");}
static void js_show(jerry_value_t v){
 if(jerry_value_is_exception(v)){vga_print(js_stopped?"[ERROR] Limite de ejecucion.\n":"[ERROR] Excepcion o sintaxis JavaScript.\n");return;}
 if(!(jerry_value_is_string(v)||jerry_value_is_number(v)||jerry_value_is_boolean(v)||jerry_value_is_null(v)||jerry_value_is_undefined(v)||jerry_value_is_bigint(v))){vga_print("[Objeto o funcion: usa JSON.stringify para mostrar datos.]\n");return;}
 jerry_value_t s=jerry_value_to_string(v);
 if(!jerry_value_is_exception(s)){jerry_char_t buf[256];unsigned total=jerry_string_size(s,JERRY_ENCODING_UTF8);unsigned n=jerry_string_to_buffer(s,JERRY_ENCODING_UTF8,buf,sizeof buf);for(unsigned i=0;i<n;i++){unsigned char c=buf[i];vga_putc(c=='\n'||(c>=32&&c<127)?c:'?');}if(n<total)vga_print("...");vga_putc('\n');}else vga_print("[ERROR] Conversion de resultado.\n");jerry_value_free(s);
}
/* mode 0=print, 1=expect true, 2=expect exception, 3=expect halted. */
static int js_run(const char *src,int mode){
 if(!js_cpu_ok()){vga_print("[ERROR] CPU sin x87.\n");return 0;}
 unsigned char fpu[108] __attribute__((aligned(16)));unsigned cr0=js_fpu_begin(fpu);
 jerry_init(JERRY_INIT_EMPTY);js_last_hits=0;js_stopped=0;js_budget=mode==3?64:4096;
 if(!jerry_feature_enabled(JERRY_FEATURE_VM_EXEC_STOP)){jerry_cleanup();js_fpu_end(cr0,fpu);vga_print("[ERROR] Motor sin limite VM.\n");return 0;}
 js_stop_token=jerry_string_sz("Limite local");jerry_halt_handler(16,js_stop,0);
 jerry_value_t v=jerry_eval((const jerry_char_t*)src,k_strlen(src),JERRY_PARSE_NO_OPTS);
 int ok=mode==1?(jerry_value_is_boolean(v)&&jerry_value_is_true(v)):mode==2?(jerry_value_is_exception(v)&&!js_stopped):mode==3?(jerry_value_is_exception(v)&&js_stopped):!jerry_value_is_exception(v);
 if(mode==0)js_show(v);
 jerry_value_free(v);jerry_halt_handler(16,0,0);jerry_value_free(js_stop_token);
 jerry_heap_stats_t st={0};if(jerry_heap_stats(&st)){js_last_heap=st.size;js_last_peak=st.peak_allocated_bytes;}else{js_last_heap=js_last_peak=0;ok=0;}
 jerry_cleanup();js_count++;js_fpu_end(cr0,fpu);return ok;
}
static int js_command(const char *line){
 if(str_eq_k(line,"jsinfo")||str_eq_k(line,"help js")||str_eq_k(line,"js")){vga_print("JerryScript 3.0.0 | x86 local experimental\nHeap: 512 KiB reservado | sin DOM ni red ni archivos\njs EXPRESION (admin, codigo propio; contexto nuevo)\njstest: diagnostico | jsmem: ultima ejecucion\nFecha fija UTC 1970; azar de prueba, no criptografico.\nNo ejecutar codigo ajeno. sync antes de probar.\n");return 1;}
 if(str_eq_k(line,"jsmem")){info_field("Ejecuciones: ",js_count,"");info_field("Heap total ultima: ",js_last_heap," bytes");info_field("Heap pico ultima: ",js_last_peak," bytes");info_field("Comprobaciones VM ultima: ",js_last_hits,"");return 1;}
 if(!str_eq_k(line,"jstest")&&!starts_with_k(line,"js "))return 0;
 if(active_uid){vga_print("Solo administrador (motor experimental sin aislamiento).\n");return 1;}
 if(starts_with_k(line,"js ")){js_run(line+3,0);return 1;}
 static const struct {const char *name,*code;int mode;} tests[]={
 {"Aritmetica","6*7===42",1},{"Funciones","(function(n){return n*n})(9)===81",1},{"Arrays","[1,2,3].map(n=>n*2).join(',')==='2,4,6'",1},{"Fecha UTC fija","new Date(0).toUTCString()==='Thu, 01 Jan 1970 00:00:00 GMT'",1},{"JSON","JSON.parse('{\"a\":7}').a===7",1},{"Matematicas","Math.sqrt(81)===9 && Math.abs(Math.sin(Math.PI))<1e-12 && Math.pow(2,10)===1024",1},{"Error sintaxis","var = ;",2},{"Excepcion","throw new Error('prueba')",2},{"Interrupcion de bucle","while(true){}",3},{"Recuperacion (nuevo contexto)","var variableMiOS=42; 2+2===4",1},{"Contexto limpio","typeof variableMiOS==='undefined'",1}};
 unsigned n=0;for(unsigned i=0;i<sizeof tests/sizeof tests[0];i++){int ok=js_run(tests[i].code,tests[i].mode);n+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(tests[i].name);vga_putc('\n');}
 info_field("Pruebas: ",n,"/11");return 1;
}
