#ifndef MIOS_PROTECT_H
#define MIOS_PROTECT_H
/* 18.49-18.53: fixed CPL3 application probe; not a JS sandbox.
 * Identity map covers 32 MiB during probe only. Three user pages (code,
 * stack, data); page zero and stack guard absent. IRQ0 only in timer test.
 * No user-supplied code, networking or disk I/O in probe. No NX on this map. */
#define MP_PAGE 4096u
#define MP_MAP (32u*1024u*1024u)
static uint32_t mp_pd[1024] __attribute__((aligned(4096)));
static uint32_t mp_pt[8][1024] __attribute__((aligned(4096)));
static uint8_t mp_code[MP_PAGE] __attribute__((aligned(4096)));
/* Separate page immediately below user stack is deliberately unmapped. */
static uint8_t mp_stack_pair[2][MP_PAGE] __attribute__((aligned(4096)));
#define mp_ustack (mp_stack_pair[1])
#define mp_guard (mp_stack_pair[0])
static uint8_t mp_udata[MP_PAGE] __attribute__((aligned(4096),used));
static volatile uint32_t mp_ticks __attribute__((used));
static volatile uint32_t mp_tick_limit __attribute__((used))=5;
static unsigned mp_app_ok, mp_app_total;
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
extern void mp_enter(uint32_t ip,uint32_t sp,uint32_t flags);
extern void mp_isr_call(void),mp_isr_timer(void),mp_isr_de(void);
extern void mp_isr_ud(void),mp_isr_gp(void),mp_isr_pf(void),mp_isr_exit(void);
/* Stack from user: vector, error, EIP, CS, EFLAGS, user ESP, user SS.
 * A kernel exception is not recovered by this diagnostic. */
__asm__(
".text\n"
".global mp_enter,mp_isr_ud,mp_isr_gp,mp_isr_pf,mp_isr_exit,mp_isr_call,mp_isr_timer,mp_isr_de\n"
"mp_enter:\n"
" pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
" movl %esp,mp_saved_sp\n"
" movl 20(%esp),%ecx\n movl 24(%esp),%edx\n"
" movl 28(%esp),%eax\n pushl $0x23\n pushl %edx\n pushl %eax\n pushl $0x1b\n pushl %ecx\n"
" movw $0x23,%ax\n movw %ax,%ds\n movw %ax,%es\n movw %ax,%fs\n movw %ax,%gs\n"
" iret\n"
"mp_isr_ud:\n pushl $0\n pushl $6\n jmp mp_trap\n"
"mp_isr_gp:\n pushl $13\n jmp mp_trap\n"
"mp_isr_pf:\n pushl $14\n jmp mp_trap\n"
"mp_isr_exit:\n pushl $0\n pushl $129\n jmp mp_trap\n"
"mp_isr_de:\n pushl $0\n pushl $0\n jmp mp_trap\n"
/* Only fixed test programs may call this gate. EAX=1, EBX=user buffer,
 * ECX=length. Return byte sum or -1. Never follow an unchecked pointer. */
"mp_isr_call:\n"
" cld\n testb $3,4(%esp)\n jz mp_bad\n"
" pushl %edx\n pushl %ebx\n pushl %ecx\n"
" cmpl $1,mp_active\n jne 3f\n cmpl $1,%eax\n jne 3f\n"
" testl %ecx,%ecx\n jz 3f\n cmpl $64,%ecx\n ja 3f\n"
" cmpl $mp_udata,%ebx\n jb 3f\n"
" movl %ebx,%edx\n subl $mp_udata,%edx\n cmpl $4096,%edx\n jae 3f\n"
" addl %ecx,%edx\n cmpl $4096,%edx\n ja 3f\n"
" xorl %eax,%eax\n2: movzbl (%ebx),%edx\n addl %edx,%eax\n incl %ebx\n decl %ecx\n jnz 2b\n jmp 4f\n"
"3: movl $-1,%eax\n4: popl %ecx\n popl %ebx\n popl %edx\n iret\n"
/* IRQ0 enabled only for the timed fixed program; other PIC lines masked. */
"mp_isr_timer:\n pushl %eax\n movb $0x20,%al\n outb %al,$0x20\n popl %eax\n"
" testb $3,4(%esp)\n jz mp_bad\n cmpl $1,mp_active\n jne mp_bad\n"
" incl mp_ticks\n pushl %eax\n movl mp_ticks,%eax\n cmpl mp_tick_limit,%eax\n popl %eax\n jb 5f\n pushl $0\n pushl $32\n jmp mp_trap\n5: iret\n"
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
    uint32_t d=mp_addr(mp_udata),g=mp_addr(mp_guard);
    mp_pt[d>>22][(d>>12)&1023]=d|7u;
    mp_pt[g>>22][(g>>12)&1023]=0;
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
    mp_clear(mp_udata,sizeof mp_udata);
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
    case 9: /* user data read/write */
        mp_code[0]=0xc7;mp_code[1]=5;mp_put32(mp_code+2,mp_addr(mp_udata));mp_put32(mp_code+6,42);
        mp_code[10]=0xa1;mp_put32(mp_code+11,mp_addr(mp_udata));len=15;break;
    case 10: /* next context starts clean */
        mp_code[0]=0xa1;mp_put32(mp_code+1,mp_addr(mp_udata));len=5;break;
    case 11: /* overflow into guard page, push at lower stack boundary */
        mp_code[0]=0xbc;mp_put32(mp_code+1,mp_addr(mp_ustack));mp_code[5]=0x50;len=6;break;
    case 12: case 13: case 14: case 15: case 16: case 17: {
        /* fixed benign syscall arguments */
        uint32_t ptr=mp_addr(mp_udata),count=3,op=1;
        mp_udata[0]=1;mp_udata[1]=2;mp_udata[2]=3;
        if(n==13)ptr=mp_addr(&mp_sentinel);
        if(n==14)ptr+=4095;
        if(n==15)count=0;
        if(n==16)count=0xffffffffu;
        if(n==17)op=99;
        mp_code[0]=0xb8;mp_put32(mp_code+1,op);
        mp_code[5]=0xbb;mp_put32(mp_code+6,ptr);
        mp_code[10]=0xb9;mp_put32(mp_code+11,count);
        mp_code[15]=0xcd;mp_code[16]=0x82;len=17;break; }
    case 18: /* divide by zero */
        mp_code[0]=0x31;mp_code[1]=0xc9;mp_code[2]=0xf7;mp_code[3]=0xf1;len=4;break;
    case 19: /* fixed infinite jump: IRQ0 must terminate */
        mp_code[0]=0xeb;mp_code[1]=0xfe;len=2;break;
    case 20: /* normal recovery after timeout */
        mp_code[0]=0xb8;mp_put32(mp_code+1,123);len=5;break;
    }
    mp_code[len]=0xcd;mp_code[len+1]=0x81;mp_code[len+2]=0x0f;mp_code[len+3]=0x0b;
}
static int mp_run(unsigned n){
    static const unsigned vec[]={129,14,14,14,14,13,13,6,13,129,129,14,129,129,129,129,129,129,0,32,129};
    static const unsigned err[]={0,5,7,7,4,0,0,0,0};
    uint32_t c0=mp_get0(),c3=mp_get3();
    mp_program(n);mp_map();mp_vector=0xffffffffu;mp_error=0;mp_cr2=0;mp_result=0;mp_active=1;
    uint8_t mask=0xff;
    mp_ticks=0;mp_tick_limit=5;
    if(n==19){
        mask=inb(0x21);outb(0x21,0xfe); /* only IRQ0 */
        outb(0x43,0x34);outb(0x40,0x9c);outb(0x40,0x2e); /* 11932, ~10 ms */
    }
    mp_set3(mp_addr(mp_pd));mp_set0(c0|0x80010000u); /* PG + WP */
    mp_enter(mp_addr(mp_code),mp_addr(mp_ustack)+MP_PAGE,n==19?0x202u:2u);
    mp_set0(c0);mp_set3(c3);mp_active=0;
    if(n==19){
        outb(0x21,0xff);outb(0x43,0x30);outb(0x40,0x0c);outb(0x40,0xe9);
        outb(0x21,mask);
    }
    int ok=mp_vector==vec[n] && mp_sentinel==0x13579bdfu && mp_cpl()==0 && mp_get0()==c0 && mp_get3()==c3;
    if(n==0)ok=ok&&mp_result==0x2468ace0u;
    if(n>=1&&n<=4){uint32_t target=n==3?mp_addr(mp_code):n==4?0:mp_addr(&mp_sentinel);ok=ok&&((mp_error&7u)==err[n])&&mp_cr2==target;}
    if(n==9)ok=ok&&mp_result==42;
    if(n==10)ok=ok&&mp_result==0;
    if(n==11)ok=ok&&((mp_error&7u)==6)&&mp_cr2==mp_addr(mp_ustack)-4;
    if(n==12)ok=ok&&mp_result==6;
    if(n>=13&&n<=17)ok=ok&&mp_result==0xffffffffu;
    if(n==19)ok=ok&&mp_ticks==5;
    if(n==20)ok=ok&&mp_result==123;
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
    mp_clear(mp_code,sizeof mp_code);mp_clear(mp_ustack,sizeof mp_ustack);mp_clear(mp_udata,sizeof mp_udata);
    info_field("Pruebas CPL3: ",mp_last_ok,"/9");
    vga_print("Paginacion temporal retirada. JavaScript web sigue OFF.\n");
}
static void mp_app_test(void){
    static const char *const names[]={"Datos de usuario lectura/escritura","Contexto limpio siguiente","Guardia inferior de pila (#PF)","Llamada controlada suma=6","Puntero kernel rechazado","Rango entre paginas rechazado","Longitud cero rechazada","Longitud desbordada rechazada","Operacion desconocida rechazada","Division por cero (#DE)","Bucle detenido por IRQ0","Retorno normal tras temporizador"};
    const uint8_t vectors[]={0,6,13,14,32,129,130};idt_entry_t saved[7];
    if(!mp_ready()){vga_print("[ERROR] Requiere CPL0, 32 MiB y paginacion OFF.\n");return;}
    lite_idle_init();mp_setup_tss();
    if(inb(0xa1)!=0xff){vga_print("[ERROR] PIC secundario activo.\n");return;}
    for(unsigned i=0;i<7;i++)saved[i]=idt[vectors[i]];
    idt_set_gate(0,mp_addr(mp_isr_de),0x08,0x8e);
    idt_set_gate(6,mp_addr(mp_isr_ud),0x08,0x8e);
    idt_set_gate(13,mp_addr(mp_isr_gp),0x08,0x8e);
    idt_set_gate(14,mp_addr(mp_isr_pf),0x08,0x8e);
    idt_set_gate(32,mp_addr(mp_isr_timer),0x08,0x8e);
    idt_set_gate(129,mp_addr(mp_isr_exit),0x08,0xee);
    idt_set_gate(130,mp_addr(mp_isr_call),0x08,0xee);
    mp_app_ok=0;mp_app_total=0;
    for(unsigned n=9;n<=20;n++){
        if(n==19)vga_print("Prueba IRQ0: bucle fijo, temporizador...\n");
        int ok=mp_run(n);mp_app_total++;mp_app_ok+=ok;
        vga_print(ok?"[OK] ":"[ERROR] ");vga_print(names[n-9]);vga_putc('\n');
        if(!ok)break;
    }
    for(unsigned i=0;i<7;i++)idt[vectors[i]]=saved[i];
    mp_clear(mp_code,sizeof mp_code);mp_clear(mp_ustack,sizeof mp_ustack);mp_clear(mp_udata,sizeof mp_udata);
    info_field("Aplicaciones CPL3: ",mp_app_ok,"/12");
    vga_print("Paginacion retirada. Laboratorio fijo; JS web OFF.\n");
}

#include "mios_js_user_kernel.h"
static int mp_command(const char *line){
    if(mjs_command(line))return 1;
    if(str_eq_k(line,"appinfo")||str_eq_k(line,"help apptest")){
        vga_print("Laboratorio de aplicaciones x86: codigo fijo.\n");
        info_field("CPL actual: ",mp_cpl(),"");
        vga_print(mp_get0()&0x80000000u?"Paginacion actual: ON\n":"Paginacion actual: OFF\n");
        vga_print("Datos 4 KiB; pila usuario 4 KiB; guardia 4 KiB.\nLlamada INT 82: suma de hasta 64 bytes propios.\nIRQ0: 5 ticks de ~10 ms (solo prueba).\n");
        info_field("Ultimas pruebas: ",mp_app_ok,"/12");
        vga_print("apptest: admin, 32 MiB, sync previo. JS web OFF.\n");return 1;
    }
    if(str_eq_k(line,"apptest")){
        if(active_uid){vga_print("Solo administrador.\n");return 1;}
        vga_print("Prueba experimental CPU, memoria e IRQ0. Guarda con sync.\nEnter: iniciar | Esc: cancelar\n");
        if(ex_key()==10)mp_app_test();else vga_print("Cancelado.\n");return 1;
    }
    if(str_eq_k(line,"protectinfo")||str_eq_k(line,"help protecttest")){
        vga_print("Proteccion x86: laboratorio CPL3, codigo fijo.\n");
        info_field("CPL actual: ",mp_cpl(),"");
        vga_print(mp_get0()&0x80000000u?"Paginacion actual: ON\n":"Paginacion actual: OFF\n");
        info_field("Tablas de paginas: ",(sizeof mp_pd+sizeof mp_pt)/1024," KiB");
        info_field("Paginas de prueba, datos y pilas: ",5*MP_PAGE/1024," KiB");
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
