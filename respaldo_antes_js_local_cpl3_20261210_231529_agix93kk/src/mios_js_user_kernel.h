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
static int mjs_run(unsigned n){
    unsigned char fpu[108] __attribute__((aligned(16)));
    uint32_t old0=mp_get0(),old3=mp_get3();
    volatile uint32_t *mail=(volatile uint32_t *)mjs_data;
    mp_clear(mjs_data,sizeof mjs_data);mp_clear(mjs_stack,sizeof mjs_stack);
    for(unsigned i=0;i<mjs_init_size();i++)mjs_data[MP_PAGE+i]=mjs_data_start[i];
    mail[0]=n;mail[6]=mp_addr(&mp_sentinel);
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
    if(!ok){info_field("Vector: ",mp_vector,"");info_field("Error CPU: ",mp_error,"");info_field("Resultado: ",mp_result,"");info_field("Ticks: ",mp_ticks,"");}
    mp_clear(mjs_data,sizeof mjs_data);mp_clear(mjs_stack,sizeof mjs_stack);
    return ok;
}
static void mjs_test(void){
    static const uint8_t order[]={0,1,2,10,3,11,4,5,6,7,8,9,8};
    static const char *const names[]={"JerryScript CPL3: aritmetica/x87","Arrays y JSON","Error de sintaxis","Excepcion JS","Limite VM","Variable definida","Contexto limpio","Lectura kernel denegada (#PF)","Codigo de usuario solo lectura (#PF)","Bucle JS detenido por IRQ0","Recuperacion tras temporizador","Fatal simulado recuperado","Recuperacion tras fatal"};
    const uint8_t vec[]={0,1,3,4,5,6,7,10,11,12,13,14,16,17,19,32,129};
    void (*const handlers[])(void)={mp_isr_de,mjs_isr_db,mjs_isr_bp,mjs_isr_of,mjs_isr_br,mp_isr_ud,mjs_isr_nm,mjs_isr_ts,mjs_isr_np,mjs_isr_ss,mp_isr_gp,mp_isr_pf,mjs_isr_mf,mjs_isr_ac,mjs_isr_xm,mp_isr_timer,mp_isr_exit};
    idt_entry_t saved[sizeof vec];
    if(!mjs_ready()){vga_print("[ERROR] Requiere CPL0, x87, 32 MiB y paginacion OFF.\n");return;}
    lite_idle_init();mp_setup_tss();
    if(inb(0xa1)!=0xff){vga_print("[ERROR] PIC secundario activo.\n");return;}
    for(unsigned i=0;i<sizeof vec;i++){saved[i]=idt[vec[i]];idt_set_gate(vec[i],mp_addr(handlers[i]),0x08,vec[i]==129?0xee:0x8e);}
    mjs_passed=mjs_total=mjs_peak=0;
    for(unsigned i=0;i<sizeof order;i++){
        int ok=mjs_run(order[i]);mjs_total++;mjs_passed+=ok;vga_print(ok?"[OK] ":"[ERROR] ");vga_print(names[i]);vga_putc('\n');if(!ok)break;
    }
    for(unsigned i=0;i<sizeof vec;i++)idt[vec[i]]=saved[i];
    info_field("JerryScript CPL3: ",mjs_passed,"/13");
    info_field("Pico heap observado: ",mjs_peak," bytes");
    vga_print("Paginacion retirada. Solo pruebas fijas; JS web OFF.\n");
}
static int mjs_command(const char *line){
    if(str_eq_k(line,"jsuserinfo")||str_eq_k(line,"help jsusertest")){
        vga_print("JerryScript CPL3: imagen independiente, pruebas fijas.\n");
        info_field("Codigo usuario: ",mjs_code_size()/1024," KiB");
        info_field("Datos y pila reservados: ",(sizeof mjs_data+sizeof mjs_stack)/1024," KiB");
        info_field("Tabla adicional: ",sizeof mjs_pt/1024," KiB");
        info_field("Ultimas pruebas: ",mjs_passed,"/13");
        vga_print("jsusertest: admin, 32 MiB, sync previo. JS web OFF.\n");return 1;
    }
    if(str_eq_k(line,"jsusertest")){
        if(active_uid){vga_print("Solo administrador.\n");return 1;}
        vga_print("Prueba JerryScript CPL3. Solo codigo fijo. Guarda con sync.\nEnter: iniciar | Esc: cancelar\n");
        if(ex_key()==10)mjs_test();else vga_print("Cancelado.\n");return 1;
    }return 0;
}
