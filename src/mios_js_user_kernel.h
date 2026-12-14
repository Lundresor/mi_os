/* Fixed local JerryScript payload in a separate user mapping. No web code. */
#define MJS_BASE 0x40000000u
#define MJS_DATA 0x40080000u
#define MJS_STACK 0x40131000u
#define MJS_DATA_SIZE (544u*1024u)
#define MJS_STACK_SIZE (128u*1024u)
extern const uint8_t mjs_blob_start[],mjs_blob_end[],mjs_data_start[],mjs_data_end[];
static uint32_t mjs_pt[1024] __attribute__((aligned(4096)));
static uint8_t mjs_data[MJS_DATA_SIZE] __attribute__((aligned(4096)));
static uint8_t mjs_stack[MJS_STACK_SIZE] __attribute__((aligned(4096)));
static unsigned mjs_passed,mjs_peak,mjs_total;
static unsigned mjs_runs,mjs_last_heap,mjs_last_peak,mjs_last_hits;
static void mjs_map_range(uint32_t v,uint32_t p,unsigned n,unsigned flags){
    for(unsigned i=0;i<n;i+=MP_PAGE)mjs_pt[((v+i)>>12)&1023u]=(p+i)|flags;
}
static unsigned mjs_code_size(void){return mp_addr(mjs_blob_end)-mp_addr(mjs_blob_start);}
static unsigned mjs_init_size(void){return mp_addr(mjs_data_end)-mp_addr(mjs_data_start);}
static int mjs_ready(void){
    return mp_ready() && js_cpu_ok() && mjs_code_size()>0 && mjs_code_size()<=512u*1024u && !(mjs_code_size()&4095u) && !(mp_addr(mjs_blob_start)&4095u) && mjs_init_size()<=MP_PAGE && mp_addr(mjs_blob_end)<MP_MAP && mp_addr(mjs_stack)+sizeof mjs_stack<MP_MAP && mp_addr(mjs_data)+sizeof mjs_data<MP_MAP && mp_addr(mjs_pt)+sizeof mjs_pt<MP_MAP;
}
static void mjs_map(void){
    mp_map();
    /* Revoke all low user mappings from the earlier fixed-probe lab. */
    for(unsigned t=0;t<8;t++)for(unsigned p=0;p<1024;p++)mp_pt[t][p]&=~4u;
    for(unsigned i=0;i<1024;i++)mjs_pt[i]=0;
    mp_pd[MJS_BASE>>22]=mp_addr(mjs_pt)|7u;
    mjs_map_range(MJS_BASE,mp_addr(mjs_blob_start),mjs_code_size(),5u);
    mjs_map_range(MJS_DATA,mp_addr(mjs_data),sizeof mjs_data,7u);
    mjs_map_range(MJS_STACK,mp_addr(mjs_stack),sizeof mjs_stack,7u);
}
/* Additional CPU traps for this fixed payload; not a general process ABI. */
extern void mjs_isr_nm(void),mjs_isr_mf(void),mjs_isr_ss(void),mjs_isr_np(void),mjs_isr_ts(void),mjs_isr_db(void),mjs_isr_bp(void),mjs_isr_of(void),mjs_isr_br(void),mjs_isr_ac(void),mjs_isr_xm(void);
__asm__(".text\n"
".global mjs_isr_nm,mjs_isr_mf,mjs_isr_ss,mjs_isr_np,mjs_isr_ts,mjs_isr_db,mjs_isr_bp,mjs_isr_of,mjs_isr_br,mjs_isr_ac,mjs_isr_xm\n"
"mjs_isr_nm: pushl $0; pushl $7; jmp mp_trap\n"
"mjs_isr_mf: pushl $0; pushl $16; jmp mp_trap\n"
"mjs_isr_ss: pushl $12; jmp mp_trap\n"
"mjs_isr_np: pushl $11; jmp mp_trap\n"
"mjs_isr_ts: pushl $10; jmp mp_trap\n"
"mjs_isr_db: pushl $0; pushl $1; jmp mp_trap\n"
"mjs_isr_bp: pushl $0; pushl $3; jmp mp_trap\n"
"mjs_isr_of: pushl $0; pushl $4; jmp mp_trap\n"
"mjs_isr_br: pushl $0; pushl $5; jmp mp_trap\n"
"mjs_isr_ac: pushl $17; jmp mp_trap\n"
"mjs_isr_xm: pushl $0; pushl $19; jmp mp_trap\n");
#define MJS_LINE_CAP 128u
#define MJS_INPUT_CAP 2048u
#define MJS_INPUT_OFF 1024u
_Static_assert(256u+512u<=MJS_INPUT_OFF && MJS_INPUT_OFF+MJS_INPUT_CAP<=MP_PAGE,"Mailbox overlap");
#define MJS_OUTPUT_CAP 512u
/* Session memory is retained only during a synchronous local console session.
 * A fault, stop, explicit exit or limit discards the entire private arena. */
static unsigned mjs_session_live,mjs_session_count,mjs_session_used;
#define MJS_SESSION_MAX 32u
#define MJS_SESSION_HEAP (128u*1024u)
static void mjs_session_close(void){
    mp_clear(mjs_data,sizeof mjs_data);mp_clear(mjs_stack,sizeof mjs_stack);
    mjs_session_live=mjs_session_count=mjs_session_used=0;
}
static int mjs_run_ex(unsigned n,const char *input,char *output,unsigned *status){
    unsigned input_len=0;
    if((n==14||n==16)&&!mjs_session_live)return 0;
    if(n!=14&&n!=16&&mjs_session_live)return 0;
    if(n>=12){
        if(!output||!status||(n!=15&&!input))return 0;
        *status=0;output[0]=0;
        if(n!=15){
            while(input_len<MJS_INPUT_CAP&&input[input_len])input_len++;
            if(!input_len||input_len>=MJS_INPUT_CAP)return 0;
        }
    }
    unsigned char fpu[108] __attribute__((aligned(16)));
    uint32_t old0=mp_get0(),old3=mp_get3();
    volatile uint32_t *mail=(volatile uint32_t *)mjs_data;
    if(n==14||n==16)mp_clear(mjs_data,MP_PAGE);
    else {
        mp_clear(mjs_data,sizeof mjs_data);
        for(unsigned i=0;i<mjs_init_size();i++)mjs_data[MP_PAGE+i]=mjs_data_start[i];
    }
    mp_clear(mjs_stack,sizeof mjs_stack);
    mail[0]=n;mail[6]=mp_addr(&mp_sentinel);
    if(n>=12){mail[8]=input_len;for(unsigned i=0;i<input_len;i++)mjs_data[MJS_INPUT_OFF+i]=(uint8_t)input[i];}
    mjs_map();mp_vector=0xffffffffu;mp_error=mp_cr2=mp_result=0;mp_ticks=0;mp_tick_limit=n==7?100:300;mp_active=1;
    uint8_t mask=inb(0x21);
    unsigned saved_fpu=js_fpu_begin(fpu);uint32_t fpu0=mp_get0();
    outb(0x21,0xfe);outb(0x43,0x34);outb(0x40,0x9c);outb(0x40,0x2e);
    mp_set3(mp_addr(mp_pd));mp_set0(fpu0|0x80010000u);
    mp_enter(MJS_BASE,MJS_STACK+MJS_STACK_SIZE,0x202u);
    mp_set0(fpu0);mp_set3(old3);mp_active=0;
    outb(0x21,0xff);outb(0x43,0x30);outb(0x40,0x0c);outb(0x40,0xe9);outb(0x21,mask);
    js_fpu_end(saved_fpu,fpu);mp_tick_limit=5;
    int ok=mail[1]==3 && mp_sentinel==0x13579bdfu && mp_cpl()==0 && mp_get0()==old0 && mp_get3()==old3;
    if(n==5)ok=ok&&mp_vector==14&&(mp_error&7u)==5&&mp_cr2==mail[6];
    else if(n==6)ok=ok&&mp_vector==14&&(mp_error&7u)==7&&mp_cr2==MJS_BASE;
    else if(n==7)ok=ok&&mp_vector==32&&mp_ticks==100&&mail[7]==0x4a5300aau;
    else if(n==9)ok=ok&&mp_vector==129&&mp_result==0x4a5300f0u&&mail[5]==77;
    else {ok=ok&&mp_vector==129&&mp_result==0x4a530001u&&mail[2]==524280u&&mail[3]<=mail[2];if(n==3)ok=ok&&mail[4]==1;if(mail[3]>mjs_peak)mjs_peak=mail[3];}
    mjs_runs++;mjs_last_heap=mjs_last_peak=mjs_last_hits=0;
    if(ok&&mp_vector==129&&mp_result==0x4a530001u){mjs_last_heap=mail[2];mjs_last_peak=mail[3];mjs_last_hits=mail[12];}
    if(n>=12&&ok){
        unsigned st=mail[9],len=mail[10];
        ok=st>=1&&st<=4&&len<MJS_OUTPUT_CAP&&(st==1||len==0);
        if(ok){
            *status=st;
            /* VGA-safe ASCII only: no control characters or escape sequences. */
            for(unsigned i=0;i<len;i++){unsigned c=mjs_data[256+i];output[i]=(c>=32&&c<=126)?(char)c:'?';}
            output[len]=0;
        }
    }
    if(!ok){info_field("Vector: ",mp_vector,"");info_field("Error CPU: ",mp_error,"");info_field("Resultado: ",mp_result,"");info_field("Ticks: ",mp_ticks,"");}
    if(n>=13&&ok&&mail[11]<=mail[2]){
        mjs_session_used=mail[11];mjs_session_count++;
        if(*status==3||mjs_session_used>MJS_SESSION_HEAP||mjs_session_count>=MJS_SESSION_MAX){
            mjs_session_close();
        }else{mjs_session_live=1;mp_clear(mjs_data,MP_PAGE);mp_clear(mjs_stack,sizeof mjs_stack);}
    }else {if(n>=13)ok=0;mjs_session_close();}
    return ok;
}
static int mjs_run(unsigned n){return mjs_run_ex(n,0,0,0);}
static const uint8_t mjs_vec[]={0,1,3,4,5,6,7,10,11,12,13,14,16,17,19,32,129};
static void (*const mjs_handlers[])(void)={mp_isr_de,mjs_isr_db,mjs_isr_bp,mjs_isr_of,mjs_isr_br,mp_isr_ud,mjs_isr_nm,mjs_isr_ts,mjs_isr_np,mjs_isr_ss,mp_isr_gp,mp_isr_pf,mjs_isr_mf,mjs_isr_ac,mjs_isr_xm,mp_isr_timer,mp_isr_exit};
static int mjs_install(idt_entry_t *saved){
    if(!mjs_ready()){vga_print("[ERROR] Requiere CPL0, x87, 32 MiB y paginacion OFF.\n");return 0;}
    lite_idle_init();mp_setup_tss();
    if(inb(0xa1)!=0xff){vga_print("[ERROR] PIC secundario activo.\n");return 0;}
    for(unsigned i=0;i<sizeof mjs_vec;i++){saved[i]=idt[mjs_vec[i]];idt_set_gate(mjs_vec[i],mp_addr(mjs_handlers[i]),0x08,mjs_vec[i]==129?0xee:0x8e);}
    return 1;
}
static void mjs_restore(const idt_entry_t *saved){for(unsigned i=0;i<sizeof mjs_vec;i++)idt[mjs_vec[i]]=saved[i];}
static void mjs_test(void){
static const uint8_t order[]={0,1,2,10,3,11,4,5,6,7,8,9,8};
    static const char *const names[]={"JerryScript CPL3: aritmetica/x87","Arrays y JSON","Error de sintaxis","Excepcion JS","Limite VM","Variable definida","Contexto limpio","Lectura kernel denegada (#PF)","Codigo de usuario solo lectura (#PF)","Bucle JS detenido por IRQ0","Recuperacion tras temporizador","Fatal simulado recuperado","Recuperacion tras fatal"};
    idt_entry_t saved[sizeof mjs_vec];
    if(!mjs_install(saved))return;
    mjs_passed=mjs_total=mjs_peak=0;
    for(unsigned i=0;i<sizeof order;i++){
        int ok=mjs_run(order[i]);mjs_total++;mjs_passed+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(names[i]);vga_putc('\n');if(!ok)break;
    }
    mjs_restore(saved);
    info_field("JerryScript CPL3: ",mjs_passed,"/13");
    info_field("Pico heap observado: ",mjs_peak," bytes");
    vga_print("Paginacion retirada. Solo pruebas fijas; JS web OFF.\n");
}
static int mjs_eval_local(const char *src,char *out,unsigned *st){
    idt_entry_t saved[sizeof mjs_vec];
    if(!mjs_install(saved))return 0;
    int ok=mjs_run_ex(12,src,out,st);
    mjs_restore(saved);return ok;
}
static int mjs_local_ready(void){
    if(active_uid){vga_print("Solo administrador.\n");return 0;}
    return 1;
}
static int mjs_local_print(const char *src){
    char out[MJS_OUTPUT_CAP];unsigned status=0;
    if(!mjs_eval_local(src,out,&status)){vga_print("[ERROR] Ejecucion CPL3 interrumpida o invalida.\n");return 0;}
    if(status==1){vga_print(out);vga_putc('\n');}
    else if(status==2)vga_print("[ERROR] Sintaxis o excepcion JavaScript.\n");
    else if(status==3)vga_print("[ERROR] Limite VM alcanzado.\n");
    else vga_print("[ERROR] Resultado demasiado largo (max 511 bytes).\n");
    return 1;
}
static void mjs_local_test(void){
    static const struct {const char *src,*out;unsigned status;} t[]={
        {"6*7","42",1},{"Math.sqrt(144)","12",1},
        {"[1,2,3].map(n=>n*2).join(',')","2,4,6",1},
        {"var = ;","",2},{"throw new Error('prueba')","",2},
        {"while(true){}","",3},{"'x'.repeat(512)","",4},
        {"'a\\nb'","a?b",1},{"var previa=5; previa","5",1},
        {"typeof previa","undefined",1},{"2+2","4",1}};
    unsigned pass=0;char out[MJS_OUTPUT_CAP];
    for(unsigned i=0;i<sizeof t/sizeof t[0];i++){
        unsigned st=0;int ok=mjs_eval_local(t[i].src,out,&st)&&st==t[i].status&&str_eq_k(out,t[i].out);
        vga_print(ok?"[OK] ":"[ERROR] ");vga_print(t[i].src);vga_putc('\n');pass+=ok;
        if(!ok)break;
    }
    info_field("JS local CPL3: ",pass,"/11");
}
static int mjs_session_eval(unsigned n,const char *src,char *out,unsigned *st){
    idt_entry_t saved[sizeof mjs_vec];
    if(!mjs_install(saved)){mjs_session_close();return 0;}
    int ok=mjs_run_ex(n,src,out,st);
    mjs_restore(saved);
    if(!ok)mjs_session_close();
    return ok;
}
static int mjs_session_expect(unsigned n,const char *src,unsigned expected,const char *text){
    char out[MJS_OUTPUT_CAP];unsigned st=0;
    return mjs_session_eval(n,src,out,&st)&&st==expected&&str_eq_k(out,text);
}
static void mjs_session_test(void){
    static const struct {unsigned n;const char *src;unsigned st;const char *out;const char *label;} t[]={
        {13,"var a=25",1,"undefined","Iniciar contexto"},
        {14,"var b=15; a+b",1,"40","Variables entre evaluaciones"},
        {14,"function f(x){return x*x}; f(a)",1,"625","Funcion en contexto"},
        {14,"f(9)",1,"81","Funcion conservada"},
        {14,"var = ;",2,"","Error de sintaxis"},
        {14,"a+b",1,"40","Recuperacion de sintaxis"},
        {14,"throw new Error('prueba')",2,"","Excepcion JS"},
        {14,"a+b",1,"40","Recuperacion de excepcion"},
        {14,"while(true){}",3,"","Limite VM y descarte"},
        {13,"typeof a",1,"undefined","Contexto nuevo limpio"},
    };
    unsigned pass=0;mjs_session_close();
    for(unsigned i=0;i<sizeof t/sizeof t[0];i++){
        int ok=mjs_session_expect(t[i].n,t[i].src,t[i].st,t[i].out);
        if(i==8)ok=ok&&!mjs_session_live;
        vga_print(ok?"[OK] ":"[ERROR] ");vga_print(t[i].label);vga_putc('\n');pass+=ok;if(!ok)break;
    }
    mjs_session_close();info_field("Sesion CPL3: ",pass,"/10");
}
static void mjs_dom_test(void){
    static const struct {const char *src,*out,*label;} t[]={
        {"document.getElementById('titulo').textContent","ARGOS Academic","Documento local"},
        {"document.getElementById('noexiste')===null","true","Nodo ausente"},
        {"document.getElementById('titulo').textContent='MiOS'","MiOS","Modificar texto"},
        {"document.getElementById('titulo').textContent","MiOS","Estado conservado"},
        {"document.getElementById('entrada').value='Estudio'","Estudio","Campo de texto"},
        {"document.dispatchKey('Enter');document.getElementById('estado').textContent","Enter recibido","Evento Enter"},
        {"typeof fetch+' '+typeof XMLHttpRequest+' '+typeof require","undefined undefined undefined","Sin red ni archivos"}
    };
    char out[MJS_OUTPUT_CAP];unsigned st=0,pass=0;mjs_session_close();
    if(mjs_session_eval(15,0,out,&st)&&st==1&&mjs_session_live){
        for(unsigned i=0;i<sizeof t/sizeof t[0];i++){
            int ok=mjs_session_expect(14,t[i].src,1,t[i].out);
            vga_print(ok?"[OK] ":"[ERROR] ");vga_print(t[i].label);vga_putc('\n');pass+=ok;if(!ok)break;
        }
    }else vga_print("[ERROR] Inicializacion DOM.\n");
    mjs_session_close();info_field("DOM CPL3: ",pass,"/7");
}
static void mjs_session_console(int dom){
    char src[MJS_LINE_CAP],out[MJS_OUTPUT_CAP];unsigned st=0;
    if(dom!=2&&dom!=3&&dom!=4){mjs_session_close();
    if(!mjs_session_expect(dom?15:13,dom?0:"void 0",1,"undefined")||!mjs_session_live){vga_print("[ERROR] Inicio de sesion CPL3.\n");mjs_session_close();return;}}
    else if(!mjs_session_live)return;
    vga_print(dom==4?"API web local CPL3 | :ver | :load | :tick | :enter | :mem | :salir\n":dom==3?"DOM HTML local CPL3 | document | :ver | :enter | :mem | :salir\n":dom==2?"HTML local CPL3 | htmlFields | :ver | :mem | :salir\n":dom?"DOM CPL3 local | documento de prueba\n:ver | :enter | :mem | :salir\n":"Sesion JavaScript CPL3. Solo codigo propio.\n:mem | :salir | max 32 evaluaciones incl. inicio.\n");
    for(unsigned i=0;i<64&&mjs_session_live;i++){
        vga_print("userjs> ");read_line_vga(src,sizeof src);
        if(str_eq_k(src,":salir"))break;
        if(str_eq_k(src,":mem")){info_field("Heap vivo: ",mjs_session_used," bytes");info_field("Evaluaciones: ",mjs_session_count,"/32");continue;}
        const char *code=src;
        if(dom==4&&str_eq_k(src,":ver"))code="document.readyState+' | '+(document.getElementById('estado')||{textContent:'sin estado'}).textContent";
        else if(dom==4&&str_eq_k(src,":load"))code="_webLab.load();document.readyState";
        else if(dom==4&&str_eq_k(src,":tick"))code="_webLab.tick();_webLab.now";
        else if(dom==3&&str_eq_k(src,":ver"))code="document.nodes.map(n=>n.tagName).join(' ')";
        else if(dom==2&&str_eq_k(src,":ver"))code="JSON.stringify(htmlFields)";
        else if(dom==1&&str_eq_k(src,":ver"))code="document.getElementById('titulo').textContent+' | '+document.getElementById('estado').textContent";
        else if((dom==1||dom==3||dom==4)&&str_eq_k(src,":enter"))code="document.dispatchKey('Enter')";
        if(!src[0])continue;
        if(!mjs_session_eval(14,code,out,&st)){vga_print("[ERROR] Ejecucion interrumpida.\n");break;}
        if(st==1){vga_print(out);vga_putc('\n');}
        else if(st==2)vga_print("[ERROR] Sintaxis o excepcion JavaScript.\n");
        else if(st==3)vga_print("[ERROR] Limite VM. Sesion descartada.\n");
        else vga_print("[ERROR] Resultado demasiado largo.\n");
        if(!mjs_session_live)vga_print("Limite de sesion o memoria; contexto descartado.\n");
    }
    mjs_session_close();vga_print("Sesion CPL3 cerrada. Variables descartadas.\n");
}
/* Import only compatible local GET fields, as data, not executable source. */
static const char mjs_html_fixture[]="<form method='get' action='/buscar'><input name='q' value='Sistemas operativos'><input name='autor' value='ARGOS'></form>";
static int mjs_html_open(const unsigned char *p,unsigned n){
    mf_doc d;mjs_session_close();
    if(!n||n>16384u)return 0;
    mf_parse(p,n,&d);
    if(d.flags||d.count!=1||d.form[0].flags||!d.form[0].count||!mf_str(d.form[0].method,"get"))return 0;
    mf_form *f=&d.form[0];
    for(unsigned i=0;i<f->count;i++)for(unsigned j=0;j<i;j++)if(str_eq_k(f->field[i].name,f->field[j].name))return 0;
    if(!mjs_session_expect(13,"var htmlFields=Object.create(null);void 0",1,"undefined")||!mjs_session_live)goto fail;
    for(unsigned i=0;i<f->count;i++){
        char input[MJS_LINE_CAP];unsigned z=0;
        for(const char *q=f->field[i].name;*q;q++)input[z++]=*q;
        input[z++]=':';
        for(const char *q=f->field[i].value;*q;q++)input[z++]=*q;
        input[z]=0;
        if(!mjs_session_expect(16,input,1,"undefined")||!mjs_session_live)goto fail;
    }
    return 1;
fail:mjs_session_close();return 0;
}
static void mjs_html_test(void){
    unsigned pass=0;int ok;
#define MHTML_TEST(label,expr) do{ok=(expr);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');mjs_session_close();if(!ok)goto html_done;}while(0)
#define MHTML_OPEN(s) mjs_html_open((const unsigned char *)(s),sizeof(s)-1)
    MHTML_TEST("Campos HTML importados",MHTML_OPEN(mjs_html_fixture)&&mjs_session_expect(14,"htmlFields.q+' | '+htmlFields.autor",1,"Sistemas operativos | ARGOS"));
    MHTML_TEST("Edicion en CPL3",MHTML_OPEN(mjs_html_fixture)&&mjs_session_expect(14,"htmlFields.q='Estudio';htmlFields.q",1,"Estudio"));
    MHTML_TEST("Scripts HTML no ejecutados",MHTML_OPEN("<script>var intruso=1</script><form><input name=q value=ok></form>")&&mjs_session_expect(14,"typeof intruso",1,"undefined"));
    MHTML_TEST("Comillas como datos",MHTML_OPEN("<form><input name=q value=\"a';var intruso=1;//\"></form>")&&mjs_session_expect(14,"htmlFields.q",1,"a';var intruso=1;//")&&mjs_session_expect(14,"typeof intruso",1,"undefined"));
    MHTML_TEST("Campo sensible rechazado",!MHTML_OPEN("<form><input name=q type=password></form>"));
    MHTML_TEST("Nombre duplicado rechazado",!MHTML_OPEN("<form><input name=q><input name=q></form>"));
    MHTML_TEST("POST rechazado",!MHTML_OPEN("<form method=post><input name=q></form>"));
    MHTML_TEST("HTML truncado rechazado",!MHTML_OPEN("<form><input name=q>"));
    MHTML_TEST("Sin red ni archivos",MHTML_OPEN(mjs_html_fixture)&&mjs_session_expect(14,"typeof fetch+' '+typeof require",1,"undefined undefined"));
#undef MHTML_OPEN
#undef MHTML_TEST
html_done:
    info_field("HTML CPL3: ",pass,"/9");
}
/* HTML is imported only as strings via the existing mailbox, not as source. */
static int mjs_document_open(const unsigned char *p,unsigned n){
 md_doc d;mjs_session_close();if(!n||n>MD_SCAN)return 0;md_parse(p,n,&d,1);if((d.flags&~MD_TEXT_CLIPPED)||!d.count||d.count>8)return 0;
 if(!mjs_session_expect(13,"var htmlFields=Object.create(null);void 0",1,"undefined")||!mjs_session_live)goto fail;
 for(unsigned i=0;i<d.count;i++){
  md_node *x=&d.node[i];const char *parts[]={x->tag,x->id,x->text,x->attr};char in[MJS_LINE_CAP];unsigned z=0;in[z++]='n';in[z++]='0'+i;in[z++]=':';
  for(unsigned j=0;j<4;j++){for(const char *q=parts[j];*q;q++){if(z+1>=sizeof in)goto fail;in[z++]=*q;}if(j!=3){if(z+1>=sizeof in)goto fail;in[z++]='\t';}}in[z]=0;
  if(!mjs_session_expect(16,in,1,"undefined")||!mjs_session_live)goto fail;
 }
 static const char *const init[]={
  "var document={nodes:Object.keys(htmlFields).map(k=>htmlFields[k].split('\\t'))};void 0",
  "document.nodes=document.nodes.map(a=>({tagName:a[0],id:a[1],textContent:a[2],attr:a[3]}));void 0",
  "document.nodes.forEach(n=>{if(n.tagName==='a')n.href=n.attr;if(n.tagName==='input')n.value=n.attr});void 0",
  "document.getElementById=id=>document.nodes.find(n=>n.id===id&&id!=='')||null;void 0",
  "document.getElementsByTagName=t=>document.nodes.filter(n=>n.tagName===t);void 0",
  "document.links=document.getElementsByTagName('a');var handlers=Object.create(null);void 0",
  "handlers.keydown=[];document.addEventListener=(t,f)=>{let a=handlers.keydown;if(t==='keydown'&&typeof f==='function'&&!a.some(x=>x.f===f)){if(a.length>=4)throw RangeError('listeners');a.push({f})}};document.removeEventListener=(t,f)=>{if(t==='keydown')handlers.keydown=handlers.keydown.filter(x=>x.f!==f)};void 0",
  "document.dispatchKey=k=>{if(typeof k!=='string'||k.length>24)return;let e={type:'keydown',key:k};handlers.keydown.slice().forEach(x=>{if(handlers.keydown.indexOf(x)>=0)x.f.call(document,e)})};void 0",
  "document.querySelectorAll=s=>{if(typeof s!=='string'||!s.length||s.length>24)return [];if(s==='*')return document.nodes.slice();let id=s[0]==='#',v=id?s.slice(1):s.toLowerCase();if(!v.length||v.length>(id?23:11)||(!id&&'abcdefghijklmnopqrstuvwxyz'.indexOf(v[0])<0))return [];let a='abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-';for(let i=0;i<v.length;i++)if(a.indexOf(v[i])<0)return [];return document.nodes.filter(n=>id?n.id===v:n.tagName===v)};document.querySelector=s=>document.querySelectorAll(s)[0]||null;htmlFields=null;void 0"
 };
 for(unsigned i=0;i<sizeof init/sizeof init[0];i++)if(!mjs_session_expect(14,init[i],1,"undefined")||!mjs_session_live)goto fail;
 return (d.flags&MD_TEXT_CLIPPED)?2:1;
fail:mjs_session_close();return 0;
}
static void mjs_document_test(void){unsigned pass=0;int ok;
#define MDT(label,expr) do{ok=(expr);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(label);vga_putc('\n');mjs_session_close();if(!ok)goto end;}while(0)
#define MDO(s) mjs_document_open((const unsigned char *)(s),sizeof(s)-1)
 MDT("Elementos HTML e ID",MDO(md_fixture)&&mjs_session_expect(14,"document.getElementById('titulo').textContent",1,"ARGOS Academic"));
 MDT("Enlaces como datos",MDO(md_fixture)&&mjs_session_expect(14,"document.links[0].href",1,"/articulo"));
 MDT("Campo textual",MDO(md_fixture)&&mjs_session_expect(14,"document.getElementById('q').value",1,"Sistemas"));
 MDT("Edicion local",MDO(md_fixture)&&mjs_session_expect(14,"document.getElementById('estado').textContent='Estudio'",1,"Estudio")&&mjs_session_expect(14,"document.getElementById('estado').textContent",1,"Estudio"));
 MDT("Evento Enter",MDO(md_fixture)&&mjs_session_expect(14,"document.addEventListener('keydown',e=>document.getElementById('estado').textContent=e.key);void 0",1,"undefined")&&mjs_session_expect(14,"document.dispatchKey('Enter');document.getElementById('estado').textContent",1,"Enter"));
 MDT("Script y atributos inertes",MDO("<script>var intruso=1</script><p id='x' onclick='intruso=2'>a &lt; b</p>")&&mjs_session_expect(14,"typeof intruso+' '+document.getElementById('x').textContent",1,"undefined a < b"));
 MDT("Campos sensibles omitidos",MDO("<input id='p' type='password' value='secreto'><p id='x'>OK</p>")&&mjs_session_expect(14,"document.getElementById('p')===null",1,"true"));
 MDT("ID duplicado rechazado",!MDO("<p id='x'>A</p><p id='x'>B</p>"));
 MDT("HTML truncado rechazado",!MDO("<p id='x'>A"));
 MDT("Sin red ni archivos",MDO(md_fixture)&&mjs_session_expect(14,"typeof fetch+' '+typeof require",1,"undefined undefined"));
end:info_field("Documento HTML CPL3: ",pass,"/10");
#undef MDT
#undef MDO
}

/* Limited flat DOM selectors and bounded keyboard listeners; no external scripts. */
static const char mjs_domplus_fixture[]="<h1 id='titulo'>ARGOS</h1><p id='estado'>Listo</p><p id='otro'>Texto</p><a id='enlace' href='/articulo'>Leer</a>";
static void mjs_domplus_test(void){
 unsigned pass=0;int ok;
 static const struct {const char *label,*expr,*expected;} tests[]={
  {"Selector por ID","document.querySelector('#estado').textContent","Listo"},
  {"Etiqueta y orden","document.querySelectorAll('P').map(n=>n.id).join(',')","estado,otro"},
  {"Selector universal y copia","let a=document.querySelectorAll('*');a.pop();document.querySelectorAll('*').length","4"},
  {"Ausente y sintaxis limitada","document.querySelector('#no')===null&&document.querySelectorAll('p a').length===0&&document.querySelectorAll('.x').length===0","true"},
  {"ID distingue mayusculas","document.querySelector('#Estado')===null","true"},
  {"Edicion por selector","document.querySelector('#estado').textContent='Estudio';document.getElementById('estado').textContent","Estudio"},
  {"Dos eventos en orden","var s='';document.addEventListener('keydown',e=>s+=e.key);document.addEventListener('keydown',()=>s+='!');document.dispatchKey('Enter');s","Enter!"},
  {"Duplicado y retirada","var n=0,f=()=>n++;document.addEventListener('keydown',f);document.addEventListener('keydown',f);document.dispatchKey('Enter');document.removeEventListener('keydown',f);document.dispatchKey('Enter');n","1"},
  {"Retirada durante evento","var s='',f=()=>s+='B';document.addEventListener('keydown',()=>{s+='A';document.removeEventListener('keydown',f)});document.addEventListener('keydown',f);document.dispatchKey('Enter');s","A"},
  {"Limite cuatro manejadores","for(let i=0;i<4;i++)document.addEventListener('keydown',()=>i);var rejected=false;try{document.addEventListener('keydown',()=>5)}catch(e){rejected=e instanceof RangeError}rejected&&handlers.keydown.length===4","true"},
  {"Sin red ni archivos","typeof fetch+' '+typeof require+' '+typeof XMLHttpRequest","undefined undefined undefined"},
 };
 for(unsigned i=0;i<sizeof tests/sizeof tests[0];i++){
  ok=!!(mjs_document_open((const unsigned char*)mjs_domplus_fixture,sizeof mjs_domplus_fixture-1)&&mjs_session_expect(14,tests[i].expr,1,tests[i].expected)&&mjs_session_live);
  pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(tests[i].label);vga_putc('\n');mjs_session_close();
 }
 info_field("DOM ampliado CPL3: ",pass,"/11");
}

/* Explicit local authoring lab only. No entry point from the network/browser. */
static const char mjs_script_fixture[]="<h1 id='titulo'>ARGOS</h1><p id='estado'>Listo</p><script>document.getElementById('estado').textContent='Estudio';</script>";
static int mjs_script_open(const unsigned char *p,unsigned n,char *out,unsigned *st){
 char source[MJS_LINE_CAP];mjs_session_close();
 if(!mscr_local_source(p,n,source,sizeof source)||!mjs_document_open(p,n))return 0;
 if(!mjs_session_eval(14,source,out,st)||*st!=1||!mjs_session_live){mjs_session_close();return 0;}
 return 1;
}
static void mjs_script_test(void){
 unsigned pass=0,st=0;char out[MJS_OUTPUT_CAP];int ok;
#define SRUN(s) mjs_script_open((const unsigned char*)(s),sizeof(s)-1,out,&st)
#define SRT(l,e) do{ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
 SRT("Script local modifica DOM",SRUN(mjs_script_fixture)&&mjs_session_expect(14,"document.getElementById('estado').textContent",1,"Estudio"));
 SRT("Sin red ni archivos",SRUN(mjs_script_fixture)&&mjs_session_expect(14,"typeof fetch+' '+typeof require",1,"undefined undefined"));
 SRT("Externo no ejecutado",!SRUN("<p>OK</p><script src='/a.js'></script>"));
 SRT("Error de sintaxis y cierre",!SRUN("<p>OK</p><script>var = ;</script>")&&!mjs_session_live);
 SRT("Bucle limitado y recuperacion",!SRUN("<p>OK</p><script>while(true){}</script>")&&!mjs_session_live&&SRUN(mjs_script_fixture));
 SRT("Contexto descartado",!mjs_session_live&&mjs_session_expect(13,"typeof document",1,"undefined"));
#undef SRT
#undef SRUN
 info_field("Script local CPL3: ",pass,"/6");
}

static void mjs_legacy_test(void){
    static const struct {const char *name,*code;unsigned st;const char *out;} t[]={
      {"Aritmetica","6*7===42",1,"true"},{"Funciones","(function(n){return n*n})(9)===81",1,"true"},{"Arrays","[1,2,3].map(n=>n*2).join(',')==='2,4,6'",1,"true"},{"Fecha UTC fija","new Date(0).toUTCString()==='Thu, 01 Jan 1970 00:00:00 GMT'",1,"true"},{"JSON","JSON.parse('{\"a\":7}').a===7",1,"true"},{"Matematicas","Math.sqrt(81)===9 && Math.abs(Math.sin(Math.PI))<1e-12 && Math.pow(2,10)===1024",1,"true"},{"Error sintaxis","var = ;",2,""},{"Excepcion","throw new Error('prueba')",2,""},{"Interrupcion de bucle","while(true){}",3,""},{"Recuperacion (nuevo contexto)","var variableMiOS=42; 2+2===4",1,"true"},{"Contexto limpio","typeof variableMiOS==='undefined'",1,"true"}};
    unsigned pass=0;char out[MJS_OUTPUT_CAP];mjs_session_close();
    for(unsigned i=0;i<sizeof t/sizeof t[0];i++){unsigned st=0;int ok=mjs_eval_local(t[i].code,out,&st)&&st==t[i].st&&str_eq_k(out,t[i].out);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(t[i].name);vga_putc('\n');if(!ok)break;}
    info_field("Pruebas: ",pass,"/11");
}
static int mjs_legacy_command(const char *line){
    if(str_eq_k(line,"jsinfo")||str_eq_k(line,"help js")||str_eq_k(line,"js")){vga_print("JerryScript 3.0.0 | motor unico CPL3 local experimental\njs EXPRESION | jsrepl | jsdom | jsdomtest | jstest\njsmem | jslimits | jshtml [ruta] | jshtmltest\njsdocument [ruta] | jsdocumenttest | webdom\njswebapi | jswebapitest (laboratorio local)\njsfile RUTA | jsmultirun [ruta] | jsmultitest\nFecha UTC fija 1970; azar no criptografico. JS web OFF.\nSolo codigo propio; sync previo.\n");return 1;}
    if(str_eq_k(line,"jslimits")){vga_print("Heap 512 KiB; umbral suave 128 KiB; 32 evaluaciones por sesion.\nTeclado 127 bytes; jsfile/jsmultirun 2047; salida 511 bytes. Ring 3 experimental. JS web OFF.\n");return 1;}
    if(str_eq_k(line,"jsmem")){info_field("Ejecuciones: ",mjs_runs,"");info_field("Heap total ultima: ",mjs_last_heap," bytes");info_field("Heap pico ultima: ",mjs_last_peak," bytes");info_field("Comprobaciones VM ultima (aprox): ",mjs_last_hits,"");return 1;}
    if(str_eq_k(line,"jsrepl")||str_eq_k(line,"jsdom")||str_eq_k(line,"jsdomtest")||str_eq_k(line,"jstest")||starts_with_k(line,"js ")){
        if(!mjs_local_ready())return 1;
        if(str_eq_k(line,"jsrepl"))mjs_session_console(0);
        else if(str_eq_k(line,"jsdom"))mjs_session_console(1);
        else if(str_eq_k(line,"jsdomtest"))mjs_dom_test();
        else if(str_eq_k(line,"jstest"))mjs_legacy_test();
        else mjs_local_print(line+3);
        return 1;
    }return 0;
}
/* Limited, fixed local Web API lab. No web response or downloaded code enters this path.
 * Logical clock advances only by an explicit console command. State is not a security boundary. */
static const char mjs_api_fixture[]="<h1 id='titulo'>ARGOS</h1><p id='estado'>Listo</p>";
static const char *const mjs_api_init[]={
 "var navigator={userAgent:'MiOS Lite ARGOS local',onLine:false};var location={href:'about:blank',origin:'null'};void 0",
 "var window={document:document,navigator:navigator,location:location};document.readyState='loading';void 0",
 "var _webLab={now:0,next:1,q:[],onload:null};void 0",
 "window.addEventListener=(t,f)=>{if(t==='load'&&typeof f==='function')_webLab.onload=f};void 0",
 "_webLab.load=()=>{if(document.readyState==='loading'){document.readyState='complete';_webLab.onload&&_webLab.onload()}};void 0",
 "_webLab.valid=(f,d)=>typeof f==='function'&&Number.isInteger(d)&&d>=0&&d<=800;void 0",
 "var setTimeout=(f,d=0)=>{if(!_webLab.valid(f,d))throw RangeError('timer');return _webLab.add(f,d)};void 0",
 "_webLab.add=(f,d)=>{if(_webLab.q.length>=4)throw RangeError('full');return _webLab.push(f,d)};void 0",
 "_webLab.push=(f,d)=>{let i=_webLab.next++;_webLab.q.push({i,f,d:d+_webLab.now});return i};void 0",
 "var clearTimeout=i=>{_webLab.q=_webLab.q.filter(t=>t.i!==i)};void 0",
 "window.setTimeout=setTimeout;window.clearTimeout=clearTimeout;void 0",
 "_webLab.tick=()=>{_webLab.now+=100;let q=_webLab.q.slice();q.forEach(t=>{if(t.d<=_webLab.now)_webLab.fire(t)})};void 0",
 "_webLab.fire=t=>{if(_webLab.q.indexOf(t)>=0){clearTimeout(t.i);t.f()}};void 0",
};
static int mjs_api_open(void){
 mjs_session_close();if(!mjs_document_open((const unsigned char*)mjs_api_fixture,sizeof mjs_api_fixture-1))return 0;
 for(unsigned i=0;i<sizeof mjs_api_init/sizeof mjs_api_init[0];i++)if(!mjs_session_expect(14,mjs_api_init[i],1,"undefined")||!mjs_session_live){mjs_session_close();return 0;}
 return 1;
}
static void mjs_api_test(void){
 unsigned pass=0;int ok;
#define API(l,e) do{ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
#define E(s,r) mjs_session_expect(14,s,1,r)
 API("Window y documento",mjs_api_open()&&E("window.document===document && window.navigator===navigator","true"));
 API("Ubicacion local y origen nulo",mjs_api_open()&&E("location.href+' '+location.origin","about:blank null"));
 API("Sin red ni archivos",mjs_api_open()&&E("[typeof fetch,typeof XMLHttpRequest,typeof require,navigator.onLine].join(' ')","undefined undefined undefined false"));
 API("Carga manual y DOM",mjs_api_open()&&E("var n=0;window.addEventListener('load',()=>{n++;document.getElementById('estado').textContent='Cargado'})","undefined")&&E("_webLab.load();_webLab.load();n+' '+document.getElementById('estado').textContent","1 Cargado"));
 API("Reloj logico y temporizador",mjs_api_open()&&E("var n=0;setTimeout(()=>n++,200);_webLab.tick();n","0")&&E("_webLab.tick();n","1")&&E("_webLab.tick();n","1"));
 API("Cancelar temporizador",mjs_api_open()&&E("var n=0;let id=setTimeout(()=>n++,0);clearTimeout(id);_webLab.tick();n","0"));
 API("Limite de cuatro pendientes",mjs_api_open()&&E("for(let i=0;i<4;i++)setTimeout(()=>{},0);_webLab.q.length","4")&&mjs_session_expect(14,"setTimeout(()=>{},0)",2,""));
 API("Retardo y callback invalidos",mjs_api_open()&&mjs_session_expect(14,"setTimeout('codigo',0)",2,"")&&mjs_session_expect(14,"setTimeout(()=>{},801)",2,""));
 API("Callback nuevo espera otro tick",mjs_api_open()&&E("var n=0;setTimeout(()=>{n++;setTimeout(()=>n++,0)},0);_webLab.tick();n","1")&&E("_webLab.tick();n","2"));
 API("Bucle limitado y descarte",mjs_api_open()&&E("setTimeout(()=>{while(true){}},0);void 0","undefined")&&mjs_session_expect(14,"_webLab.tick()",3,"")&&!mjs_session_live);
 API("Contexto nuevo sin API anterior",mjs_session_expect(13,"typeof _webLab+' '+typeof window",1,"undefined undefined"));
 API("Recuperacion despues del limite",mjs_api_open()&&E("document.readyState","loading"));
#undef E
#undef API
 info_field("API web local CPL3: ",pass,"/12");
}
/* Own local files only. No browser/network entry point. */
static const char mjs_multi_fixture[]=
 "<h1 id='titulo'>ARGOS</h1><p id='estado'>Listo</p>"
 "<script>var notas=[15,18,20];function promedio(a){return a.reduce((s,n)=>s+n,0)/a.length;}"
 "var curso='Sistemas operativos';var mensaje='Investigacion y estudio';var notaFinal=promedio(notas);void 0;</script>"
 "<script>document.addEventListener('DOMContentLoaded',()=>document.getElementById('estado').textContent='DOM listo');</script>"
 "<script>window.addEventListener('load',()=>document.getElementById('estado').textContent='Promedio: '+notaFinal.toFixed(2));</script>";
static int mjs_multi_api(void){
 char src[MJS_INPUT_CAP];unsigned n=0;
 for(unsigned i=0;i<sizeof mjs_api_init/sizeof mjs_api_init[0];i++){
  for(const char *q=mjs_api_init[i];*q;q++){if(n+2>=sizeof src)return 0;src[n++]=*q;}
  src[n++]=';';
 }
 src[n]=0;
 if(!mjs_session_expect(14,src,1,"undefined")||!mjs_session_live)return 0;
 /* Add one bounded document-ready handler, leaving keydown handling intact. */
 const char *extra="var oldAdd=document.addEventListener,oldLoad=_webLab.load;_webLab.onready=null;"
 "document.addEventListener=(t,f)=>{if(t==='DOMContentLoaded'&&typeof f==='function')_webLab.onready=f;else oldAdd(t,f)};"
 "_webLab.load=()=>{if(document.readyState==='loading'){document.readyState='interactive';try{if(_webLab.onready)_webLab.onready()}finally{document.readyState='loading'}oldLoad()}};void 0";
 return mjs_session_expect(14,extra,1,"undefined")&&mjs_session_live;
}
static int mjs_multi_open(const unsigned char *p,unsigned n){
 mscr_doc d;char src[MJS_INPUT_CAP],out[MJS_OUTPUT_CAP];unsigned st=0;
 mjs_session_close();
 if(!mscr_local_plan(p,n,&d)||!mjs_document_open(p,n))goto fail;
 if(!mjs_multi_api())goto fail;
 for(unsigned i=0;i<d.count;i++){
  const mscr_item *x=&d.items[i];
  for(unsigned j=0;j<x->len;j++)src[j]=(char)p[x->offset+j];src[x->len]=0;
  if(!mjs_session_eval(14,src,out,&st)||st!=1||!mjs_session_live)goto fail;
 }
 return 1;
fail:mjs_session_close();return 0;
}
static int mjs_file_source(const unsigned char *p,unsigned n,char *src){
 if(!n||n>=MJS_INPUT_CAP)return 0;
 for(unsigned i=0;i<n;i++){unsigned c=p[i];if((c<32||c>126)&&c!=9&&c!=10&&c!=13)return 0;src[i]=(char)c;}
 src[n]=0;return 1;
}
static void mjs_multi_test(void){
 unsigned pass=0,st=0;int ok;char src[MJS_INPUT_CAP+1],out[MJS_OUTPUT_CAP];
#define MO(s) mjs_multi_open((const unsigned char*)(s),sizeof(s)-1)
#define ME(s,r) mjs_session_expect(14,s,1,r)
#define MT(l,e) do{ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
 mp_clear((uint8_t*)src,sizeof src);src[0]='4';src[1]='2';src[2]=';';for(unsigned i=3;i<MJS_INPUT_CAP-1;i++)src[i]=' ';
 MT("Entrada larga exacta",mjs_eval_local(src,out,&st)&&st==1&&str_eq_k(out,"42"));
 MT("Limite 2048 rechazado",(src[MJS_INPUT_CAP-1]=' ',src[MJS_INPUT_CAP]=0,1)&&!mjs_eval_local(src,out,&st));
 MT("Varios scripts y estado",MO(mjs_multi_fixture)&&ME("notaFinal.toFixed(2)","17.67"));
 MT("DOM listo antes de load",MO("<p id='estado'>OK</p><script>var orden='';document.addEventListener('DOMContentLoaded',()=>orden+=document.readyState)</script><script>window.addEventListener('load',()=>orden+=' '+document.readyState)</script>")&&ME("_webLab.load();_webLab.load();orden","interactive complete"));
 MT("Evento carga y DOM",MO(mjs_multi_fixture)&&ME("_webLab.load();document.getElementById('estado').textContent","Promedio: 17.67"));
 MT("Timer de script local",MO("<p>OK</p><script>var n=0;setTimeout(()=>n=9,200)</script>")&&ME("_webLab.tick();n","0")&&ME("_webLab.tick();n","9"));
 MT("Externo y atributos rechazados",!MO("<p>OK</p><script>var x=1</script><script src='/a.js'></script>")&&!MO("<p>OK</p><script type='module'>1</script>"));
 MT("Maximo cuatro scripts",MO("<p>OK</p><script>var a=1</script><script>a++</script><script>a++</script><script>a++</script>")&&ME("a","4"));
 MT("Quinto script rechazado",!MO("<p>OK</p><script>1</script><script>2</script><script>3</script><script>4</script><script>5</script>"));
 MT("Error descarta contexto",!MO("<p>OK</p><script>var previo=1</script><script>var = ;</script>")&&!mjs_session_live&&mjs_session_expect(13,"typeof previo",1,"undefined"));
 MT("Bucle limitado y recuperacion",!MO("<p>OK</p><script>while(true){}</script>")&&!mjs_session_live&&MO(mjs_multi_fixture));
 MT("Sin red ni archivos",MO(mjs_multi_fixture)&&ME("typeof fetch+' '+typeof require+' '+typeof XMLHttpRequest","undefined undefined undefined"));
#undef MT
#undef ME
#undef MO
 info_field("Scripts multiples CPL3: ",pass,"/12");
}
/* Remote HTML is DATA only. The sole evaluated code below is compiled into MiOS.
 * No arbitrary console while this context is live. Always discard it before returning. */
static int mjs_web_transform(const md_doc *d,char out[MWP_MAX][MWP_LINE]){
 mjs_session_close();mf_zero(out,MWP_MAX*MWP_LINE);
 if(!d->count||d->count>MWP_MAX||(d->flags&~MD_TEXT_CLIPPED))return 0;
 if(!mjs_session_expect(13,"var htmlFields=Object.create(null);void 0",1,"undefined")||!mjs_session_live)goto fail;
 for(unsigned i=0;i<d->count;i++){
  const md_node *x=&d->node[i];char in[64];unsigned z=0;in[z++]='n';in[z++]='0'+i;in[z++]=':';
  if(!mwp_tag(x->tag)||x->id[0]||x->attr[0])goto fail;
  for(unsigned j=0;j<sizeof x->tag&&x->tag[j];j++){if(z+2>=sizeof in)goto fail;in[z++]=x->tag[j];}in[z++]='\t';
  for(unsigned j=0;j<sizeof x->text&&x->text[j];j++){unsigned c=(unsigned char)x->text[j];if(c<32||c>126||z+1>=sizeof in)goto fail;in[z++]=(char)c;}in[z]=0;
  if(!mjs_session_expect(16,in,1,"undefined")||!mjs_session_live)goto fail;
 }
 if(!mjs_session_expect(14,"var document={nodes:Object.keys(htmlFields).map(k=>htmlFields[k].split('\\t')).map(a=>({tagName:a[0],textContent:a[1]}))};htmlFields=null;document.nodes.forEach(n=>{if(n.tagName[0]==='h')n.textContent=n.textContent.toUpperCase()});void 0",1,"undefined")||!mjs_session_live)goto fail;
 if(!mjs_session_expect(14,"typeof fetch+' '+typeof require+' '+typeof XMLHttpRequest+' '+typeof intruso",1,"undefined undefined undefined undefined")||!mjs_session_live)goto fail;
 for(unsigned i=0;i<d->count;i++){
  char expr[]="var n=document.nodes[0];n.tagName.toUpperCase()+' | '+n.textContent";expr[21]=(char)('0'+i);
  char result[MJS_OUTPUT_CAP];unsigned st=0;
  if(!mjs_session_eval(14,expr,result,&st)||st!=1||!mjs_session_live||mf_len(result)>=MWP_LINE)goto fail;
  cpy_k(out[i],result,MWP_LINE);
 }
 mjs_session_close();return 1;
fail:mjs_session_close();mf_zero(out,MWP_MAX*MWP_LINE);return 0;
}
static void mjs_webpreviewtest(void){
 md_doc d;char out[MWP_MAX][MWP_LINE];unsigned pass=0;int ok;
#define WP(s) mwp_collect((const unsigned char*)(s),sizeof(s)-1,&d)
#define WH(s) mwp_mime((const unsigned char*)(s),sizeof(s)-1)
#define WT(l,e) do{ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
 WT("MIME HTML valido",WH("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=UTF-8\r\n\r\n"));
 WT("MIME ambiguo o ausente",!WH("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Type: text/html\r\n\r\n")&&!WH("HTTP/1.1 200 OK\r\n\r\n"));
 WT("MIME no HTML o truncado",!WH("HTTP/1.1 200 OK\r\nContent-Type: text/javascript\r\n\r\n")&&!WH("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n"));
 WT("Solo texto, sin atributos",WP("<h1 id='x'>Estudio</h1><input value='privado'><a href='/a'>Leer</a>")&&d.count==2&&!d.node[0].id[0]&&!d.node[1].attr[0]);
 WT("HTML truncado rechazado",!WP("<p>incompleto"));
 WT("Limite de ocho elementos",WP("<p>1</p><p>2</p><p>3</p><p>4</p><p>5</p><p>6</p><p>7</p><p>8</p>")&&d.count==8&&!WP("<p>1</p><p>2</p><p>3</p><p>4</p><p>5</p><p>6</p><p>7</p><p>8</p><p>9</p>"));
 WT("Texto largo abreviado",WP("<p>1234567890123456789012345678901234567890123456789</p>")&&(d.flags&MD_TEXT_CLIPPED)&&mf_len(d.node[0].text)==39);
 WT("Formato CPL3 y orden",WP("<h1>Estudio</h1><p>Texto</p>")&&mjs_web_transform(&d,out)&&str_eq_k(out[0],"H1 | ESTUDIO")&&str_eq_k(out[1],"P | Texto")&&!mjs_session_live);
 WT("Scripts y comillas inertes",WP("<script>var intruso=1</script><p onclick='intruso=2'>a';intruso=3;//</p>")&&mjs_web_transform(&d,out)&&str_eq_k(out[0],"P | a';intruso=3;//"));
 WT("Ocho elementos CPL3",WP("<p>1</p><p>2</p><p>3</p><p>4</p><p>5</p><p>6</p><p>7</p><p>8</p>")&&mjs_web_transform(&d,out)&&str_eq_k(out[7],"P | 8")&&!mjs_session_live);
 WT("Contexto limpio siguiente",!mjs_session_live&&mjs_session_expect(13,"typeof document+' '+typeof htmlFields",1,"undefined undefined"));
#undef WT
#undef WH
#undef WP
 info_field("Vista HTML CPL3: ",pass,"/11");
}
/* Fixed first-party document, never takes code, URLs, or HTML from the network. */
static const char mjs_webdemo_fixture[]=
 "<h1 id='titulo'>ARGOS Academic</h1><p id='estado'>Listo</p>"
 "<script>var pulsos=0;var estado=document.getElementById('estado');document.addEventListener('keydown',e=>{if(e.key==='Enter'){pulsos++;estado.textContent='Enter: '+pulsos}});</script>"
 "<script>window.addEventListener('load',()=>{estado.textContent='Cargado';setTimeout(()=>estado.textContent='Timer: 200 ms',200)});</script>";
static int mjs_webdemo_open(void){
 return mjs_multi_open((const unsigned char*)mjs_webdemo_fixture,sizeof mjs_webdemo_fixture-1);
}
static const char *mjs_webdemo_expr(int k){
 if(k==10)return "document.dispatchKey('Enter');estado.textContent";
 if(k=='t'||k=='T')return "_webLab.tick();estado.textContent";
 return 0;
}
static int mjs_webdemo_step(const char *src,char out[MJS_OUTPUT_CAP]){
 unsigned st=0;if(!mjs_session_live||!mjs_session_eval(14,src,out,&st)||st!=1||!mjs_session_live||mf_len(out)>79){mjs_session_close();return 0;}
 for(unsigned i=0;out[i];i++)if((unsigned char)out[i]<32||(unsigned char)out[i]>126){mjs_session_close();return 0;}
 return 1;
}
static void mjs_webdemo(void){
 char out[MJS_OUTPUT_CAP];unsigned ticks=0;
 mjs_session_close();ex_screen(" MiOS LITE | DEMO JS DEL NAVEGADOR (LOCAL)");
 ex_text(3,0,80,"Documento y scripts fijos de MiOS. Sin Internet, cookies ni archivos.",ui_attr);
 ex_text(5,0,80,"Guarda con sync antes de probar. Enter: iniciar | Esc: cancelar",ui_attr);
 if(ex_key()!=10){ui_home();return;}
 if(!mjs_webdemo_open()||!mjs_webdemo_step("_webLab.load();estado.textContent",out))goto fail;
 for(;;){
  ex_screen(" MiOS LITE | ARGOS ACADEMIC - DEMO LOCAL CPL3");
  ex_text(2,0,80,"ARGOS Academic | Documento de prueba incorporado",0x1f);
  ex_text(5,0,80,"Estado del DOM:",ui_attr);ex_text(7,0,80,out,0x1e);
  ex_text(10,0,80,"Enter: evento de teclado | T: avanzar reloj simulado 100 ms",ui_attr);
  ex_text(12,0,80,"El temporizador se activa a los 200 ms simulados.",ui_attr);
  ex_text(15,0,80,"Sin codigo de Internet. Maximo ocho acciones por demostracion.",ui_attr);
  ex_text(24,0,80," Enter: evento | T: tick | Esc/F10: cerrar y descartar",0x1f);
  int k=ex_key();if(k==27||k==309)break;
  const char *expr=mjs_webdemo_expr(k);if(!expr)continue;
  if(ticks>=8){ex_text(18,0,80,"Limite de acciones. Pulsa una tecla para cerrar.",ui_attr);ex_key();break;}
  if(!mjs_webdemo_step(expr,out))goto fail;ticks++;
 }
 mjs_session_close();ui_home();return;
fail:mjs_session_close();ex_screen(" MiOS LITE | DEMO JS LOCAL");ex_text(3,0,80,"[ERROR] Sesion interrumpida; contexto descartado.",ui_attr);ex_key();ui_home();
}
static void mjs_webdemotest(void){
 unsigned pass=0;int ok;char out[MJS_OUTPUT_CAP];
#define DT(l,e) do{ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
#define DE(s,v) (mjs_webdemo_step(s,out)&&str_eq_k(out,v))
 DT("Documento fijo y estado",mjs_webdemo_open()&&DE("estado.textContent","Listo"));
 DT("Carga automatica",mjs_webdemo_open()&&DE("_webLab.load();estado.textContent","Cargado"));
 DT("Evento Enter modifica DOM",mjs_webdemo_open()&&DE(mjs_webdemo_expr(10),"Enter: 1")&&DE(mjs_webdemo_expr(10),"Enter: 2"));
 DT("Timer a 200 ms",mjs_webdemo_open()&&DE("_webLab.load();estado.textContent","Cargado")&&DE(mjs_webdemo_expr('t'),"Cargado")&&DE(mjs_webdemo_expr('T'),"Timer: 200 ms"));
 DT("Teclas no autorizadas ignoradas",!mjs_webdemo_expr('x')&&!mjs_webdemo_expr(27)&&!mjs_webdemo_expr(304));
 DT("Sin red ni archivos",mjs_webdemo_open()&&DE("typeof fetch+' '+typeof require+' '+typeof XMLHttpRequest","undefined undefined undefined"));
 DT("Excepcion descarta contexto",mjs_webdemo_open()&&!mjs_webdemo_step("throw Error('prueba')",out)&&!mjs_session_live);
 DT("Contexto limpio siguiente",mjs_session_expect(13,"typeof estado+' '+typeof pulsos",1,"undefined undefined"));
#undef DE
#undef DT
 info_field("Demo navegador CPL3: ",pass,"/8");
}
/* Cooperative first-party demo. PIT channel 2 is independent of IRQ0 watchdog.
 * Speaker muted during measurement; restore gate/speaker bits on every exit.
 * No interrupt or browser network activity while waiting; no foreign scripts. */
static void mjs_rt_arm(void){
 uint8_t p=inb(0x61);outb(0x61,p&~3u);outb(0x43,0xb0);
 outb(0x42,0x0b);outb(0x42,0xe9); /* 59659 / 1193182 ~= 50 ms */
 outb(0x61,(p&~3u)|1u);
}
static void mjs_rt_restore(uint8_t saved){outb(0x61,(inb(0x61)&~3u)|(saved&3u));}
static int mjs_rt_wait(int keys,int *key){
 *key=0;
 for(unsigned i=0;i<2000000u;i++){
  if(keys&&(inb(0x64)&1)){int k=teclado_leer();if(k){*key=k;return 2;}}
  if(inb(0x61)&0x20)return 1;
  __asm__ volatile("pause");
 }
 return 0;
}
static void mjs_rt_draw(const char *out,unsigned half){
 ex_screen(" MiOS LITE | ARGOS ACADEMIC - RELOJ REAL CPL3");
 ex_text(3,0,80,"Documento fijo local | PIT canal 2 | sin tareas en segundo plano",ui_attr);
 ex_text(6,0,80,"Estado del DOM:",ui_attr);ex_text(8,0,80,out,0x1e);
 ex_text(11,0,80,half>=4?"Timer completado. Enter modifica DOM.":"Esperando timer automatico (~200 ms), no pulses T.",ui_attr);
 ex_text(24,0,80," Enter: evento | Esc/F10: cerrar y descartar",0x1f);
}
static void mjs_webrealtime(void){
 char out[MJS_OUTPUT_CAP];unsigned half=0,actions=0;int k=0,ok=1,armed=0;
 uint8_t saved=0;mjs_session_close();
 ex_screen(" MiOS LITE | RELOJ REAL LOCAL CPL3");
 ex_text(3,0,80,"Guarda con sync. Timer automatico de 200 ms aproximados.",ui_attr);
 ex_text(5,0,80,"Enter: iniciar | Esc: cancelar",ui_attr);if(ex_key()!=10){ui_home();return;}
 if(!mjs_webdemo_open()||!mjs_webdemo_step("_webLab.load();estado.textContent",out)){ok=0;goto done;}
 mjs_rt_draw(out,0);saved=inb(0x61);mjs_rt_arm();armed=1;
 while(half<4){int w=mjs_rt_wait(1,&k);if(!w){ok=0;goto done;}
  if(w==2){if(k==27||k==309)goto done;if(k==10&&actions<4){actions++;if(!mjs_webdemo_step(mjs_webdemo_expr(10),out)){ok=0;goto done;}mjs_rt_draw(out,half);}continue;}
  half++;if(!(half&1u)){if(!mjs_webdemo_step(mjs_webdemo_expr('t'),out)){ok=0;goto done;}mjs_rt_draw(out,half);}
  if(half<4)mjs_rt_arm();
 }
 mjs_rt_restore(saved);armed=0;
 for(;;){k=ex_key();if(k==27||k==309)break;if(k==10&&actions<4){actions++;if(!mjs_webdemo_step(mjs_webdemo_expr(10),out)){ok=0;break;}mjs_rt_draw(out,half);}}
 done:if(armed)mjs_rt_restore(saved);mjs_session_close();if(!ok){ex_screen(" MiOS LITE | RELOJ REAL");ex_text(3,0,80,"[ERROR] Reloj o sesion interrumpida. Contexto descartado.",ui_attr);ex_key();}ui_home();
}
static void mjs_webrealtimetest(void){
 char out[MJS_OUTPUT_CAP];unsigned pass=0,halves=0;int key=0,ok;
 uint8_t saved=inb(0x61);
#define RR(l,e) do{int rr=!!(e);pass+=rr;vga_print(rr?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');}while(0)
 mjs_session_close();ok=mjs_webdemo_open()&&mjs_webdemo_step("_webLab.load();estado.textContent",out)&&str_eq_k(out,"Cargado");RR("Carga fija CPL3",ok);
 if(ok){for(unsigned i=0;i<4;i++){mjs_rt_arm();if(mjs_rt_wait(0,&key)!=1)break;halves++;if(!(halves&1u)){if(!mjs_webdemo_step(mjs_webdemo_expr('t'),out))break;}}}
 mjs_rt_restore(saved);RR("Cuatro periodos PIT2",halves==4);RR("Timer automatico 200 ms",halves==4&&mjs_session_live&&str_eq_k(out,"Timer: 200 ms"));
 RR("Gate y altavoz restaurados",(inb(0x61)&3u)==(saved&3u));
 mjs_session_close();RR("Contexto descartado",!mjs_session_live);RR("Nuevo contexto limpio",mjs_session_expect(13,"typeof estado",1,"undefined"));mjs_session_close();
#undef RR
 info_field("Reloj real CPL3: ",pass,"/6");
}
/* Only exact first-party fixture bytes, never arbitrary network input. */
static int mjs_verified_run(const char *src,char *out){
 char result[MJS_OUTPUT_CAP];int ok=0;mjs_session_close();
 if(!mr_exact((const unsigned char*)src,mf_len(src)))return 0;
 if(mjs_webdemo_open()&&mjs_webdemo_step(src,result)&&mjs_webdemo_step("estado.textContent",result)&&str_eq_k(result,"HTTPS verificado")&&mjs_session_expect(14,"typeof fetch+' '+typeof require+' '+typeof XMLHttpRequest",1,"undefined undefined undefined")){cpy_k(out,result,80);ok=1;}
 mjs_session_close();return ok;
}
static void mjs_verifiedtest(void){unsigned pass=0;char out[80];
#define VT(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
 VT("Bytes exactos",mr_exact((const unsigned char*)MR_CODE,sizeof(MR_CODE)-1));
 VT("Truncado rechazado",!mr_exact((const unsigned char*)MR_CODE,sizeof(MR_CODE)-2));
 VT("Codigo ajeno rechazado",!mjs_verified_run("6*7",out)&&!mjs_session_live);
 VT("DOM protegido",mjs_verified_run(MR_CODE,out)&&str_eq_k(out,"HTTPS verificado"));
 VT("Contexto descartado",!mjs_session_live);
 VT("Contexto nuevo limpio",mjs_session_expect(13,"typeof estado",1,"undefined"));
#undef VT
 info_field("Recurso verificado local: ",pass,"/6");
}
/* Only byte-identical first-party HTML may reach the local multi-script loader. */
static int mjs_doc_verified_open(const unsigned char *p,unsigned n){
 mjs_session_close();if(!mr_doc_exact(p,n))return 0;
 if(!mjs_multi_open(p,n)){mjs_session_close();return 0;}return 1;
}
static void mjs_doc_verified_test(void){unsigned pass=0;char out[MJS_OUTPUT_CAP];
#define VD_OPEN() mjs_doc_verified_open((const unsigned char*)MR_DOC,sizeof(MR_DOC)-1)
#define VD(l,e) do{int ok=!!(e);pass+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(l);vga_putc('\n');mjs_session_close();}while(0)
 VD("Documento exacto",mr_doc_exact((const unsigned char*)MR_DOC,sizeof(MR_DOC)-1));
 VD("Documento truncado rechazado",!mjs_doc_verified_open((const unsigned char*)MR_DOC,sizeof(MR_DOC)-2));
 VD("Documento ajeno rechazado",!mjs_doc_verified_open((const unsigned char*)"<p>otro</p>",11));
 VD("DOM y dos scripts",VD_OPEN()&&mjs_session_expect(14,"estado.textContent+' '+n",1,"Listo 0"));
 VD("Evento load",VD_OPEN()&&mjs_webdemo_step("_webLab.load();estado.textContent",out)&&str_eq_k(out,"Documento verificado"));
 VD("Enter y estado compartido",VD_OPEN()&&mjs_webdemo_step(mjs_webdemo_expr(10),out)&&str_eq_k(out,"Lectura: 1")&&mjs_webdemo_step(mjs_webdemo_expr(10),out)&&str_eq_k(out,"Lectura: 2"));
 VD("Sin acceso directo a red ni archivos",VD_OPEN()&&mjs_session_expect(14,"typeof fetch+' '+typeof require+' '+typeof XMLHttpRequest",1,"undefined undefined undefined"));
 VD("Contexto limpio",!mjs_session_live&&mjs_session_expect(13,"typeof estado+' '+typeof n",1,"undefined undefined"));
#undef VD
#undef VD_OPEN
 info_field("Documento verificado local: ",pass,"/8");
}
static int mjs_doc_verified_view(const unsigned char *p,unsigned n){
 char out[MJS_OUTPUT_CAP];int ok=0;unsigned actions=0;
 if(!mjs_doc_verified_open(p,n)||!mjs_webdemo_step("_webLab.load();estado.textContent",out)||!str_eq_k(out,"Documento verificado"))goto done;
 ok=1;
 for(;;){ex_screen(" MiOS LITE | DOCUMENTO HTTPS VERIFICADO CPL3");
  ex_text(2,0,80,"ARGOS Academic | HTML propio recibido y validado byte a byte.",ui_attr);
  ex_text(5,0,80,"Estado del DOM:",ui_attr);ex_text(7,0,80,out,0x1e);
  ex_text(10,0,80,actions>=4?"Limite de cuatro eventos alcanzado.":"Enter: modificar el documento",ui_attr);
  ex_text(20,0,80,"Sin cuentas, cookies, red ni archivos desde JavaScript.",ui_attr);
  ex_text(24,0,80," Enter: evento | Esc/F10: cerrar y descartar",0x1f);
  int k=ex_key();if(k==27||k==309)break;
  if(k==10&&actions<4){actions++;if(!mjs_webdemo_step(mjs_webdemo_expr(10),out)){ok=0;break;}}
 }
 done:mjs_session_close();return ok;
}
static int mjs_command(const char *line){
 if(str_eq_k(line,"help jsdomplus" )||str_eq_k(line,"help jsdomplustest")){vga_print("jsdomplus: DOM local de prueba. Selectores #id, etiqueta y *.\n:enter evento; :ver elementos; :salir descarta. Max 4 manejadores keydown.\njsdomplustest: 11 pruebas. Sin CSS completo ni JS web general.\n");return 1;}
 if(str_eq_k(line,"jsdomplus")||str_eq_k(line,"jsdomplustest")){
  if(!mjs_local_ready())return 1;
  vga_print("DOM ampliado LOCAL CPL3. Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()!=10)return 1;
  if(str_eq_k(line,"jsdomplustest"))mjs_domplus_test();
  else if(mjs_document_open((const unsigned char*)mjs_domplus_fixture,sizeof mjs_domplus_fixture-1))mjs_session_console(3);
  else vga_print("[ERROR] Inicio DOM ampliado fallido.\n");return 1;
 }

 if(str_eq_k(line,"help jsmultirun")||str_eq_k(line,"help jsfile")){vga_print("jsmultirun [ruta]: HTML propio, 16 KiB, 1..4 scripts internos sin atributos, 2047 bytes cada uno.\njsfile RUTA: JS propio hasta 2047 bytes. jsmultitest: 12 pruebas.\n:load carga manual; :tick reloj simulado; JS web OFF.\n");return 1;}
 if(str_eq_k(line,"jsmultitest")){if(mjs_local_ready()){vga_print("Prueba scripts multiples CPL3. Guarda con sync. Enter inicia.\n");if(ex_key()==10)mjs_multi_test();}return 1;}
 if(str_eq_k(line,"jsmultirun")||starts_with_k(line,"jsmultirun ")||starts_with_k(line,"jsfile ")){
  if(!mjs_local_ready())return 1;int file=starts_with_k(line,"jsfile ");const uint8_t *p=(const uint8_t*)mjs_multi_fixture;uint32_t n=sizeof mjs_multi_fixture-1;char path[VFS_MAX_PATH];
  if((file||starts_with_k(line,"jsmultirun "))&&(user_resolve(cwd,line+(file?7:11),path)||vfs_read_view(path,&p,&n))){vga_print("[ERROR] Archivo no disponible.\n");return 1;}
  vga_print("Solo codigo escrito por ti, NO archivos descargados. Guarda con sync.\nEnter: ejecutar localmente | Esc: cancelar\n");if(ex_key()!=10)return 1;
  if(file){char src[MJS_INPUT_CAP];if(!mjs_file_source(p,n,src)){vga_print("[ERROR] JS ASCII fuera del limite.\n");return 1;}mjs_session_close();mjs_local_print(src);return 1;}
  if(!mjs_multi_open(p,n)){vga_print("[ERROR] HTML fuera del perfil o script fallido; contexto descartado.\n");return 1;}
  vga_print("[OK] Scripts locales ejecutados en orden. :load inicia eventos.\n");mjs_session_console(4);return 1;
 }

 if(str_eq_k(line,"jswebapitest")||str_eq_k(line,"jswebapi")){
  if(!mjs_local_ready())return 1;
  vga_print("API web LOCAL CPL3. Guarda con sync. Enter inicia; Esc cancela.\n");if(ex_key()!=10)return 1;
  if(str_eq_k(line,"jswebapitest"))mjs_api_test();
  else if(mjs_api_open())mjs_session_console(4);else vga_print("[ERROR] Inicio API local fallido.\n");return 1;
 }
 if(str_eq_k(line,"help jswebapi")){vga_print("jswebapi: window/document/navigator/location locales; :load carga una vez.\n:tick avanza 100 ms SIMULADOS; max 4 timers, 0..800 ms.\njswebapitest: 12 pruebas. Sin red, archivos, cookies ni JS web.\n");return 1;}

 if(str_eq_k(line,"jsrunhtmltest")){if(mjs_local_ready()){vga_print("Prueba scripts locales CPL3. Guarda con sync. Enter inicia.\n");if(ex_key()==10)mjs_script_test();}return 1;}
 if(str_eq_k(line,"jsrunhtml")||starts_with_k(line,"jsrunhtml ")){
  if(!mjs_local_ready())return 1;const uint8_t *p=(const uint8_t*)mjs_script_fixture;uint32_t n=sizeof mjs_script_fixture-1;char path[VFS_MAX_PATH],out[MJS_OUTPUT_CAP];unsigned st=0;
  if(starts_with_k(line,"jsrunhtml ")&&(user_resolve(cwd,line+10,path)||vfs_read_view(path,&p,&n))){vga_print("[ERROR] Archivo no disponible.\n");return 1;}
  vga_print("Solo HTML escrito por ti. NO archivos descargados. Guarda con sync.\nEnter: ejecutar un script local | Esc: cancelar\n");if(ex_key()!=10)return 1;
  if(!mjs_script_open(p,n,out,&st)){vga_print("[ERROR] Script fuera del perfil o ejecucion fallida.\n");return 1;}
  vga_print("[OK] Script local CPL3 ejecutado. Resultado: ");vga_print(out);vga_putc('\n');mjs_session_console(3);return 1;
 }
 if(str_eq_k(line,"help jsrunhtml")){vga_print("jsrunhtml [ruta]: solo HTML propio, un script interno ASCII de hasta 127 bytes.\njsrunhtmltest: seis pruebas; webscripts: inventario inerte. JS web OFF.\n");return 1;}

    if(mjs_legacy_command(line))return 1;
    if(str_eq_k(line,"help jsdocument")){vga_print("jsdocument [ruta]: DOM HTML local limitado a 8 elementos, 16 KiB.\n:ver etiquetas; :enter evento local; :mem; :salir. Sin scripts HTML.\nwebdom / F8 en pagina: inspeccion sin JS.\n");return 1;}
    if(str_eq_k(line,"jsdocumenttest")){if(mjs_local_ready()){vga_print("Prueba documento CPL3. Guarda con sync. Enter inicia.\n");if(ex_key()==10)mjs_document_test();}return 1;}
    if(str_eq_k(line,"jsdocument")||starts_with_k(line,"jsdocument ")){
        if(!mjs_local_ready())return 1;const uint8_t *p=(const uint8_t*)md_fixture;uint32_t n=sizeof md_fixture-1;char path[VFS_MAX_PATH];
        if(starts_with_k(line,"jsdocument ")&&(user_resolve(cwd,line+11,path)||vfs_read_view(path,&p,&n))){vga_print("[ERROR] Archivo no disponible.\n");return 1;}
        int opened=mjs_document_open(p,n);if(!opened){vga_print("[ERROR] HTML fuera del perfil DOM local o sesion fallida.\n");return 1;}
        if(opened==2)vga_print("[AVISO] Texto abreviado a 39 caracteres por elemento. Archivo intacto.\n");
        mjs_session_console(3);return 1;
    }
    if(str_eq_k(line,"help jshtml")){vga_print("jshtml [ruta]: importa campos GET de HTML local propio, max 16 KiB.\n:ver muestra campos; :salir descarta. No scripts, red ni escritura.\njshtmltest: 9 pruebas. Solo administrador; sync previo.\n");return 1;}
    if(str_eq_k(line,"jshtmltest")){if(mjs_local_ready()){vga_print("Prueba HTML CPL3. Guarda con sync. Enter inicia.\n");if(ex_key()==10)mjs_html_test();}return 1;}
    if(str_eq_k(line,"jshtml")||starts_with_k(line,"jshtml ")){
        if(!mjs_local_ready())return 1;
        const uint8_t *p=(const uint8_t*)mjs_html_fixture;uint32_t n=sizeof mjs_html_fixture-1;
        char path[VFS_MAX_PATH];
        if(starts_with_k(line,"jshtml ")&&(user_resolve(cwd,line+7,path)||vfs_read_view(path,&p,&n))){vga_print("[ERROR] Archivo no disponible.\n");return 1;}
        if(!mjs_html_open(p,n)){vga_print("[ERROR] HTML no compatible o sesion fallida.\n");return 1;}
        mjs_session_console(2);return 1;
    }
    if(str_eq_k(line,"help jsusersession")){vga_print("jsusersession: variables en CPL3; jsuserdom: DOM local.\njsusersessiontest / jsuserdomtest: diagnosticos.\n32 evaluaciones, umbral suave 128 KiB; sync previo. JS web OFF.\n");return 1;}
    if(str_eq_k(line,"jsusersession")||str_eq_k(line,"jsuserdom")){
        if(mjs_local_ready())mjs_session_console(str_eq_k(line,"jsuserdom"));return 1;
    }
    if(str_eq_k(line,"jsusersessiontest")||str_eq_k(line,"jsuserdomtest")){
        if(!mjs_local_ready())return 1;
        vga_print("Prueba CPL3 local. Guarda con sync. Enter inicia.\n");
        if(ex_key()==10){if(str_eq_k(line,"jsusersessiontest"))mjs_session_test();else mjs_dom_test();}return 1;
    }
    if(str_eq_k(line,"help jsuser")){vga_print("jsuser EXPRESION: admin, codigo propio, contexto nuevo.\njsuser: consola de evaluaciones independientes; :salir.\njsuserlocaltest: 11 pruebas. sync previo. JS web OFF.\n");return 1;}
    if(str_eq_k(line,"jsuserlocaltest")){
        if(!mjs_local_ready())return 1;
        vga_print("Prueba local CPL3. Guarda con sync. Enter inicia.\n");if(ex_key()==10)mjs_local_test();return 1;
    }
    if(str_eq_k(line,"jsuser")){
        if(!mjs_local_ready())return 1;
        vga_print("JS CPL3 local. Solo codigo propio. Contexto nuevo por linea.\n:salir | max 127 bytes por linea. sync previo.\n");
        char src[MJS_LINE_CAP];
        for(unsigned i=0;i<32;i++){
            vga_print("userjs> ");read_line_vga(src,sizeof src);
            if(str_eq_k(src,":salir"))break;
            if(src[0]&&!mjs_local_print(src))break;
        }
        vga_print("Consola CPL3 cerrada. Sin variables persistentes.\n");return 1;
    }
    if(starts_with_k(line,"jsuser ")){
        if(mjs_local_ready())mjs_local_print(line+7);return 1;
    }
    if(str_eq_k(line,"jsuserinfo")||str_eq_k(line,"help jsusertest")){
        vga_print("JerryScript CPL3: motor unico, imagen independiente, JS local experimental.\n");
        info_field("Codigo usuario: ",mjs_code_size()/1024," KiB");
        info_field("Datos y pila reservados: ",(sizeof mjs_data+sizeof mjs_stack)/1024," KiB");
        info_field("Tabla adicional: ",sizeof mjs_pt/1024," KiB");
        info_field("Ultimas pruebas: ",mjs_passed,"/13");
        vga_print("jsusersession / jsuserdom: sesion CPL3 local experimental.\njsuser / jsuserlocaltest: admin, codigo propio. JS web OFF.\n");return 1;
    }
    if(str_eq_k(line,"jsusertest")){
        if(active_uid){vga_print("Solo administrador.\n");return 1;}
        vga_print("Prueba JerryScript CPL3. Solo codigo fijo. Guarda con sync.\nEnter: iniciar | Esc: cancelar\n");
        if(ex_key()==10)mjs_test();else vga_print("Cancelado.\n");return 1;
    }return 0;
}
