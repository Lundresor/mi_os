#ifndef MIOS_PROTECT_H
#define MIOS_PROTECT_H
/* 18.43-18.48: temporary hardware-backed CPL3 probe; not a JS sandbox.
 * Fixed code only, no user-supplied instructions. Interrupts stay disabled.
 * Identity map covers 32 MiB only during the probe. All but two pages are
 * supervisor-only; page zero is absent. No networking or disk I/O in probe. */
#define MP_PAGE 4096u
#define MP_MAP (32u*1024u*1024u)
static uint32_t mp_pd[1024] __attribute__((aligned(4096)));
static uint32_t mp_pt[8][1024] __attribute__((aligned(4096)));
static uint8_t mp_code[MP_PAGE] __attribute__((aligned(4096)));
static uint8_t mp_ustack[MP_PAGE] __attribute__((aligned(4096)));
static uint8_t mp_kstack[MP_PAGE] __attribute__((aligned(4096)));
static uint8_t mp_tss[104] __attribute__((aligned(16)));
static volatile uint32_t mp_saved_sp __attribute__((used));
static volatile uint32_t mp_vector __attribute__((used));
static volatile uint32_t mp_error __attribute__((used));
static volatile uint32_t mp_cr2 __attribute__((used));
static volatile uint32_t mp_result __attribute__((used));
static volatile uint32_t mp_active __attribute__((used));
static volatile uint32_t mp_sentinel=0x13579bdfu;
static unsigned mp_last_ok,mp_last_total;
extern char mios_kernel_end[];
extern void mp_enter(uint32_t ip,uint32_t sp);
extern void mp_isr_ud(void),mp_isr_gp(void),mp_isr_pf(void),mp_isr_exit(void);
/* Stack from user: vector, error, EIP, CS, EFLAGS, user ESP, user SS.
 * A kernel exception is not recovered by this diagnostic. */
__asm__(
".text\n"
".global mp_enter,mp_isr_ud,mp_isr_gp,mp_isr_pf,mp_isr_exit\n"
"mp_enter:\n"
" pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
" movl %esp,mp_saved_sp\n"
" movl 20(%esp),%ecx\n movl 24(%esp),%edx\n"
" pushl $0x23\n pushl %edx\n pushl $2\n pushl $0x1b\n pushl %ecx\n"
" movw $0x23,%ax\n movw %ax,%ds\n movw %ax,%es\n movw %ax,%fs\n movw %ax,%gs\n"
" iret\n"
"mp_isr_ud:\n pushl $0\n pushl $6\n jmp mp_trap\n"
"mp_isr_gp:\n pushl $13\n jmp mp_trap\n"
"mp_isr_pf:\n pushl $14\n jmp mp_trap\n"
"mp_isr_exit:\n pushl $0\n pushl $129\n jmp mp_trap\n"
"mp_trap:\n"
" cld\n testb $3,12(%esp)\n jz mp_bad\n"
" movw $0x10,%dx\n movw %dx,%ds\n movw %dx,%es\n movw %dx,%fs\n movw %dx,%gs\n"
" cmpl $1,mp_active\n jne mp_bad\n"
" movl %eax,mp_result\n movl (%esp),%eax\n movl %eax,mp_vector\n"
" movl 4(%esp),%eax\n movl %eax,mp_error\n movl %cr2,%eax\n movl %eax,mp_cr2\n"
" movl mp_saved_sp,%esp\n popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n"
"mp_bad:\n cli\n1: hlt\n jmp 1b\n"
);
static uint32_t mp_get0(void){uint32_t x;__asm__ volatile("mov %%cr0,%0":"=r"(x));return x;}
static uint32_t mp_get3(void){uint32_t x;__asm__ volatile("mov %%cr3,%0":"=r"(x));return x;}
static uint32_t mp_get4(void){uint32_t x;__asm__ volatile("mov %%cr4,%0":"=r"(x));return x;}
static unsigned mp_cpl(void){uint16_t cs;__asm__ volatile("mov %%cs,%0":"=r"(cs));return cs&3;}
static uint32_t mp_flags(void){uint32_t x;__asm__ volatile("pushfl; popl %0":"=r"(x));return x;}
static void mp_set0(uint32_t x){__asm__ volatile("mov %0,%%cr0"::"r"(x):"memory");}
static void mp_set3(uint32_t x){__asm__ volatile("mov %0,%%cr3"::"r"(x):"memory");}
static uint32_t mp_addr(const volatile void *p){return (uint32_t)(uintptr_t)p;}
static void mp_put32(uint8_t *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(8*i));}
static void mp_clear(uint8_t *p,unsigned n){for(unsigned i=0;i<n;i++)p[i]=0;}
static void mp_map(void){
    for(unsigned i=0;i<1024;i++)mp_pd[i]=0;
    for(unsigned t=0;t<8;t++){
        mp_pd[t]=mp_addr(mp_pt[t])|7u;
        for(unsigned p=0;p<1024;p++)mp_pt[t][p]=((t*1024u+p)*MP_PAGE)|3u;
    }
    mp_pt[0][0]=0;
    uint32_t c=mp_addr(mp_code),s=mp_addr(mp_ustack);
    mp_pt[c>>22][(c>>12)&1023]=c|5u; /* user, present, read-only */
    mp_pt[s>>22][(s>>12)&1023]=s|7u; /* user, present, read/write */
}
static void mp_setup_tss(void){
    mp_clear(mp_tss,sizeof mp_tss);
    mp_put32(mp_tss+4,mp_addr(mp_kstack)+MP_PAGE); /* ESP0 */
    mp_tss[8]=0x10; /* SS0 */
    mp_tss[102]=sizeof mp_tss; /* no I/O bitmap => user I/O denied */
    uint32_t b=mp_addr(mp_tss),lim=sizeof mp_tss-1;
    lite_gdt[5]=(uint64_t)(lim|((b&0xffffu)<<16)) |
        ((uint64_t)(((b>>16)&255u)|0x8900u|(b&0xff000000u))<<32);
    uint16_t sel=0x28;
    __asm__ volatile("ltr %0"::"r"(sel):"memory");
}
static int mp_ready(void){
    uint32_t end=mp_addr(mios_kernel_end),sp;
    __asm__ volatile("mov %%esp,%0":"=r"(sp));
    return mp_cpl()==0 && !(mp_get0()&0x80000000u) && (mp_get0()&1u) &&
        !(mp_get4()&(1u<<5)) && !(mp_flags()&(0x100u|0x200u|0x3000u|0x4000u)) &&
        hw_ram_total_kb>=32u*1024u-128u && end<MP_MAP && end<=hw_ram_total_kb*1024u &&
        sp>=0x100000u && sp<end && mp_addr(mp_code)!=mp_addr(mp_ustack) &&
        !(mp_addr(mp_code)&4095u) && !(mp_addr(mp_ustack)&4095u) &&
        !(mp_addr(mp_pd)&4095u) && !(mp_addr(mp_pt)&4095u);
}
static void mp_program(unsigned n){
    mp_clear(mp_code,sizeof mp_code);mp_clear(mp_ustack,sizeof mp_ustack);
    unsigned len=0;uint32_t addr=mp_addr(&mp_sentinel);
    switch(n){
    case 0: mp_code[0]=0x68;mp_put32(mp_code+1,0x2468ace0u);mp_code[5]=0x58;len=6;break; /* push/pop eax */
    case 1: mp_code[0]=0xa1;mp_put32(mp_code+1,addr);len=5;break; /* read supervisor */
    case 2: mp_code[0]=0xc7;mp_code[1]=5;mp_put32(mp_code+2,addr);mp_put32(mp_code+6,0);len=10;break;
    case 3: mp_code[0]=0xc6;mp_code[1]=5;mp_put32(mp_code+2,mp_addr(mp_code));mp_code[6]=0x90;len=7;break;
    case 4: mp_code[0]=0xa1;mp_put32(mp_code+1,0);len=5;break;
    case 5: mp_code[0]=0xfa;len=1;break; /* CLI */
    case 6: mp_code[0]=0xe6;mp_code[1]=0x80;len=2;break; /* OUT */
    case 7: mp_code[0]=0x0f;mp_code[1]=0x0b;len=2;break; /* UD2 */
    case 8: mp_code[0]=0xcd;mp_code[1]=0x80;len=2;break; /* DPL0 gate */
    }
    mp_code[len]=0xcd;mp_code[len+1]=0x81;mp_code[len+2]=0x0f;mp_code[len+3]=0x0b;
}
static int mp_run(unsigned n){
    static const unsigned vec[]={129,14,14,14,14,13,13,6,13};
    static const unsigned err[]={0,5,7,7,4,0,0,0,0};
    uint32_t c0=mp_get0(),c3=mp_get3();
    mp_program(n);mp_map();mp_vector=0xffffffffu;mp_error=0;mp_cr2=0;mp_result=0;mp_active=1;
    mp_set3(mp_addr(mp_pd));mp_set0(c0|0x80010000u); /* PG + WP */
    mp_enter(mp_addr(mp_code),mp_addr(mp_ustack)+MP_PAGE);
    mp_set0(c0);mp_set3(c3);mp_active=0;
    int ok=mp_vector==vec[n] && mp_sentinel==0x13579bdfu && mp_cpl()==0 && mp_get0()==c0 && mp_get3()==c3;
    if(n==0)ok=ok&&mp_result==0x2468ace0u;
    if(n>=1&&n<=4){uint32_t target=n==3?mp_addr(mp_code):n==4?0:mp_addr(&mp_sentinel);ok=ok&&((mp_error&7u)==err[n])&&mp_cr2==target;}
    return ok;
}
static void mp_test(void){
    static const char *const names[]={"CPL3, pila y retorno","Lectura kernel denegada (#PF)","Escritura kernel denegada (#PF)","Escritura codigo denegada (#PF)","Pagina cero ausente (#PF)","CLI usuario denegado (#GP)","Puerto E/S denegado (#GP)","Instruccion invalida (#UD)","INT 80 kernel denegada (#GP)"};
    const uint8_t vectors[]={6,13,14,129};idt_entry_t saved[4];
    if(!mp_ready()){vga_print("[ERROR] Prueba requiere BIOS x86, CPL0, 32 MiB y paginacion OFF.\n");return;}
    /* Existing flat GDT + PIC setup; no IRQs are enabled by this routine. */
    lite_idle_init();mp_setup_tss();
    for(unsigned i=0;i<4;i++)saved[i]=idt[vectors[i]];
    idt_set_gate(6,mp_addr(mp_isr_ud),0x08,0x8e);
    idt_set_gate(13,mp_addr(mp_isr_gp),0x08,0x8e);
    idt_set_gate(14,mp_addr(mp_isr_pf),0x08,0x8e);
    idt_set_gate(129,mp_addr(mp_isr_exit),0x08,0xee);
    mp_last_ok=0;mp_last_total=0;
    for(unsigned i=0;i<9;i++){
        int ok=mp_run(i);mp_last_total++;mp_last_ok+=ok;
        vga_print(ok?"[OK] ":"[ERROR] ");vga_print(names[i]);vga_putc('\n');
        if(!ok)break;
    }
    for(unsigned i=0;i<4;i++)idt[vectors[i]]=saved[i];
    mp_clear(mp_code,sizeof mp_code);mp_clear(mp_ustack,sizeof mp_ustack);
    info_field("Pruebas CPL3: ",mp_last_ok,"/9");
    vga_print("Paginacion temporal retirada. JavaScript web sigue OFF.\n");
}
static int mp_command(const char *line){
    if(str_eq_k(line,"protectinfo")||str_eq_k(line,"help protecttest")){
        vga_print("Proteccion x86: laboratorio CPL3, codigo fijo.\n");
        info_field("CPL actual: ",mp_cpl(),"");
        vga_print(mp_get0()&0x80000000u?"Paginacion actual: ON\n":"Paginacion actual: OFF\n");
        info_field("Tablas de paginas: ",(sizeof mp_pd+sizeof mp_pt)/1024," KiB");
        info_field("Paginas de prueba y pilas: ",3*MP_PAGE/1024," KiB");
        info_field("Ultimas pruebas correctas: ",mp_last_ok,"/9");
        vga_print("protecttest: admin, 32 MiB, sync previo.\nJS no aislado. Scripts web OFF.\n");return 1;
    }
    if(str_eq_k(line,"protecttest")){
        if(active_uid){vga_print("Solo administrador.\n");return 1;}
        vga_print("Prueba CPU temporal. Solo codigo fijo; guarda con sync antes.\n");
        vga_print("Enter: iniciar | Esc: cancelar\n");
        if(ex_key()==10)mp_test();else vga_print("Cancelado.\n");return 1;
    }
    return 0;
}
#endif
