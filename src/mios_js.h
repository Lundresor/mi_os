/* CPU/FPU support for the isolated user engine. No JerryScript linked in kernel. */
static int js_cpu_ok(void){unsigned a,b,c,d;info_cpuid(1,&a,&b,&c,&d);return (d&1)!=0;}
static unsigned js_fpu_begin(unsigned char *state){unsigned cr0;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));unsigned next=(cr0&~12u)|2u;__asm__ volatile("mov %0,%%cr0; fnsave (%1); fwait; fninit"::"r"(next),"r"(state):"memory");return cr0;}
static void js_fpu_end(unsigned cr0,unsigned char *state){__asm__ volatile("frstor (%0); mov %1,%%cr0"::"r"(state),"r"(cr0):"memory");}
