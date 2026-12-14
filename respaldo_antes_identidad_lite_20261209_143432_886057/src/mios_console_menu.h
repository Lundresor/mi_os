/* Keyboard menu, restores the console and inserts a command without executing. */
static int con_menu(char *out,int cap){
    static const char *opts[]={"explorer","ls","tree","cd ","cat ","touch ","whoami","passwd","chmod ","logout","themes","theme hacker","color ","bgcolor ","date","time","sysinfo","sync","connect","browser","academic","dns ","help","history","downloads","download ","library","diagnostics","meminfo","hostpage","hosttest","timezone"};
    static uint8_t saved[4000];
    for(int i=0;i<4000;i++)saved[i]=VGA_MEM[i];
    int sel=0,ok=0;
    for(;;){
        ex_text(0,0,80," MiOS 2.0 | MENU INTERACTIVO",0x1f);
        for(int y=1;y<25;y++)ex_text(y,0,80,"",ui_attr);
        ex_text(2,0,80,"Elige un comando. Enter lo coloca en la consola; no lo ejecuta.",ui_attr);
        for(int i=0;i<32;i++)ex_text(5+i%16,(i/16)*40,39,opts[i],i==sel?0x1f:ui_attr);
        ex_text(22,0,80,"Flechas: elegir | Enter: insertar | Esc/F2/Tab: volver",0x1f);
        outb_port(0x3D4,0x0A);outb_port(0x3D5,0x20);
        int key=ex_key();
        if(key==27||key==301||key==9)break;
        if(key==10){cpy_k(out,opts[sel],cap);ok=1;break;}
        int base=sel<16?0:16, count=16;
        if(key==256)sel=base+(sel-base+count-1)%count;
        if(key==257)sel=base+(sel-base+1)%count;
        if(key==258||key==259){sel=sel<16?sel+16:sel-16;}
    }
    for(int i=0;i<4000;i++)VGA_MEM[i]=saved[i];
    return ok;
}
