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
/* 18.19-18.26: trusted local sessions and a small textual DOM fixture.
 * This is NOT a security boundary; no external scripts, network or VFS bindings. */
#define JS_SESSION_MAX 32u
#define JS_SESSION_SOFT_HEAP (128u*1024u)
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
static int js_session_eval(const char *src,int show,unsigned *used){
 unsigned char fpu[108] __attribute__((aligned(16)));unsigned cr0=js_fpu_begin(fpu);
 js_last_hits=0;js_stopped=0;js_budget=4096;
 jerry_value_t v=jerry_eval((const jerry_char_t*)src,k_strlen(src),JERRY_PARSE_NO_OPTS);
 int ok=!jerry_value_is_exception(v);
 if(show||!ok)js_show(v);
 jerry_value_free(v);
 jerry_heap_gc(JERRY_GC_PRESSURE_HIGH);
 jerry_heap_stats_t st={0};int stats=jerry_heap_stats(&st);
 js_last_heap=stats?st.size:0;js_last_peak=stats?st.peak_allocated_bytes:0;
 *used=stats?st.allocated_bytes:JS_SESSION_SOFT_HEAP;
 js_count++;js_fpu_end(cr0,fpu);
 return js_stopped||!stats||*used>=JS_SESSION_SOFT_HEAP?-1:ok;
}
static void js_session(int dom){
 if(!js_cpu_ok()){vga_print("[ERROR] CPU sin x87.\n");return;}
 unsigned char fpu[108] __attribute__((aligned(16)));unsigned cr0=js_fpu_begin(fpu);
 jerry_init(JERRY_INIT_EMPTY);js_last_hits=0;js_stopped=0;js_budget=4096;
 if(!jerry_feature_enabled(JERRY_FEATURE_VM_EXEC_STOP)){jerry_cleanup();js_fpu_end(cr0,fpu);vga_print("[ERROR] Motor sin limite VM.\n");return;}
 js_stop_token=jerry_string_sz("Limite local");jerry_halt_handler(16,js_stop,0);
 jerry_heap_stats_t initial={0};int measured=jerry_heap_stats(&initial);
 unsigned used=measured?initial.allocated_bytes:JS_SESSION_SOFT_HEAP,steps=0;int ready_session=measured&&used<JS_SESSION_SOFT_HEAP;
 js_fpu_end(cr0,fpu);
 if(dom&&ready_session){ready_session=js_session_eval(js_dom_fixture,0,&used)==1;}
 vga_print(dom?"DOM textual local | documento de prueba\n":"Consola JavaScript local | variables de sesion\n");
 vga_print("Solo codigo propio. :salir | :mem | max 32 evaluaciones.\n");
 if(dom)vga_print(":ver muestra texto | :enter envia evento de prueba.\n");
 while(ready_session&&steps<JS_SESSION_MAX){
  char line[128];vga_print("js> ");read_line_vga(line,sizeof line);
  if(str_eq_k(line,":salir"))break;
  if(!line[0])continue;
  if(str_eq_k(line,":mem")){info_field("Heap vivo: ",used," bytes");info_field("Evaluaciones: ",steps,"/32");continue;}
  const char *src=line;
  if(dom&&str_eq_k(line,":ver"))src="document.getElementById('titulo').textContent+' | '+document.getElementById('estado').textContent";
  else if(dom&&str_eq_k(line,":enter"))src="document.dispatchKey('Enter')";
  else if(line[0]==':'){vga_print("Comando local desconocido. Usa :salir.\n");continue;}
  steps++;
  if(js_session_eval(src,1,&used)<0){vga_print("[AVISO] Sesion cerrada por limite VM o umbral de heap.\n");break;}
 }
 cr0=js_fpu_begin(fpu);jerry_halt_handler(16,0,0);jerry_value_free(js_stop_token);jerry_cleanup();js_fpu_end(cr0,fpu);
 vga_print("Contexto eliminado. Variables descartadas.\n");
}
static void js_dom_test(void){
 /* Exercise persistent evaluation with the same session lifecycle. */
 if(!js_cpu_ok()){vga_print("[ERROR] CPU sin x87.\n");return;}
 unsigned char fpu[108] __attribute__((aligned(16)));unsigned cr0=js_fpu_begin(fpu);
 jerry_init(JERRY_INIT_EMPTY);js_last_hits=0;js_stopped=0;js_budget=4096;
 if(!jerry_feature_enabled(JERRY_FEATURE_VM_EXEC_STOP)){jerry_cleanup();js_fpu_end(cr0,fpu);vga_print("[ERROR] Motor sin limite VM.\n");return;}
 js_stop_token=jerry_string_sz("Limite local");jerry_halt_handler(16,js_stop,0);
 unsigned passed=0;
 jerry_value_t init=jerry_eval((const jerry_char_t*)js_dom_fixture,k_strlen(js_dom_fixture),JERRY_PARSE_NO_OPTS);
 int ok=!jerry_value_is_exception(init);jerry_value_free(init);
 const struct {const char *name,*code;} cases[]={
 {"Documento local","document.getElementById('titulo').textContent==='ARGOS Academic'"},
 {"Nodo ausente","document.getElementById('noexiste')===null"},
 {"Modificar texto","(document.getElementById('titulo').textContent='MiOS')==='MiOS'"},
 {"Estado entre evaluaciones","document.getElementById('titulo').textContent==='MiOS'"},
 {"Campo textual","(document.getElementById('entrada').value='Estudio')==='Estudio'"},
 {"Evento Enter","document.dispatchKey('Enter'); document.getElementById('estado').textContent==='Enter recibido'"},
 {"Sin red ni archivos","typeof fetch==='undefined' && typeof XMLHttpRequest==='undefined' && typeof require==='undefined'"}};
 for(unsigned i=0;ok&&i<sizeof cases/sizeof cases[0];i++){
  js_budget=4096;js_last_hits=0;js_stopped=0;
  jerry_value_t v=jerry_eval((const jerry_char_t*)cases[i].code,k_strlen(cases[i].code),JERRY_PARSE_NO_OPTS);
  int pass=jerry_value_is_boolean(v)&&jerry_value_is_true(v);passed+=pass;jerry_value_free(v);
  vga_print(pass?"[OK] ":"[ERROR] ");vga_print(cases[i].name);vga_putc('\n');
  if(js_stopped)break;
 }
 jerry_halt_handler(16,0,0);jerry_value_free(js_stop_token);jerry_cleanup();js_fpu_end(cr0,fpu);
 info_field("DOM local: ",passed,"/7");
}

static int js_command(const char *line){
 if(str_eq_k(line,"jsrepl")||str_eq_k(line,"jsdom")||str_eq_k(line,"jsdomtest")){if(active_uid){vga_print("Solo administrador (motor experimental sin aislamiento).\n");return 1;}if(str_eq_k(line,"jsdomtest"))js_dom_test();else js_session(str_eq_k(line,"jsdom"));return 1;}
 if(str_eq_k(line,"jslimits")){vga_print("Heap reservado 512 KiB. Umbral suave de sesion 128 KiB.\n32 evaluaciones por sesion; limite VM por evaluacion.\nSin aislamiento de memoria; error fatal requiere reinicio.\nSolo codigo propio. JavaScript web OFF.\n");return 1;}
 if(str_eq_k(line,"jsinfo")||str_eq_k(line,"help js")||str_eq_k(line,"js")){vga_print("JerryScript 3.0.0 | x86 local experimental\nHeap: 512 KiB reservado | sin DOM ni red ni archivos\njs EXPRESION (admin, codigo propio; contexto nuevo)\njstest: diagnostico | jsmem: ultima ejecucion\njsrepl | jsdom | jsdomtest | jslimits\nFecha fija UTC 1970; azar de prueba, no criptografico.\nNo ejecutar codigo ajeno. sync antes de probar.\n");return 1;}
 if(str_eq_k(line,"jsmem")){info_field("Ejecuciones: ",js_count,"");info_field("Heap total ultima: ",js_last_heap," bytes");info_field("Heap pico ultima: ",js_last_peak," bytes");info_field("Comprobaciones VM ultima: ",js_last_hits,"");return 1;}
 if(!str_eq_k(line,"jstest")&&!starts_with_k(line,"js "))return 0;
 if(active_uid){vga_print("Solo administrador (motor experimental sin aislamiento).\n");return 1;}
 if(starts_with_k(line,"js ")){js_run(line+3,0);return 1;}
 static const struct {const char *name,*code;int mode;} tests[]={
 {"Aritmetica","6*7===42",1},{"Funciones","(function(n){return n*n})(9)===81",1},{"Arrays","[1,2,3].map(n=>n*2).join(',')==='2,4,6'",1},{"Fecha UTC fija","new Date(0).toUTCString()==='Thu, 01 Jan 1970 00:00:00 GMT'",1},{"JSON","JSON.parse('{\"a\":7}').a===7",1},{"Matematicas","Math.sqrt(81)===9 && Math.abs(Math.sin(Math.PI))<1e-12 && Math.pow(2,10)===1024",1},{"Error sintaxis","var = ;",2},{"Excepcion","throw new Error('prueba')",2},{"Interrupcion de bucle","while(true){}",3},{"Recuperacion (nuevo contexto)","var variableMiOS=42; 2+2===4",1},{"Contexto limpio","typeof variableMiOS==='undefined'",1}};
 unsigned n=0;for(unsigned i=0;i<sizeof tests/sizeof tests[0];i++){int ok=js_run(tests[i].code,tests[i].mode);n+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(tests[i].name);vga_putc('\n');}
 info_field("Pruebas: ",n,"/11");return 1;
}
