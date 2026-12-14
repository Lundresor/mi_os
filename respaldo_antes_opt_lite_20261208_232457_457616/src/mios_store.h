/* VFS3: compact snapshots in disjoint space on the dedicated IDE slave.
 * Legacy VFS1 and account/preferences sectors are never rewritten by VFS2. */
extern uint8_t *vfs_snapshot(void);
extern uint32_t vfs_snapshot_size(void);
#define STORE_V1 0x3153464Du
#define STORE_V2 0x3253464Du
#define STORE_V3 0x3353464Du
#define STORE_PENDING 0x5046534Du
#define STORE_MIGRATING 0x4D46534Du
#define STORE_OLD_STRIDE 4188u
#define STORE_OLD_LEN (128u*STORE_OLD_STRIDE)
#define STORE_META 92u
#define STORE_V2_BASE 8192u
#define STORE_V2_SPAN 18432u
#define STORE_BASE 45056u
#define STORE_SPAN 40960u
#define STORE_END (STORE_BASE+2u*STORE_SPAN)
#define STORE_CAP (VFS_MAX_NODES*STORE_META+VFS_POOL_CAP)
#define STORE_V2_CAP (128u*(STORE_META+65536u))
_Static_assert(__builtin_offsetof(vfs_node_t,data)==88,"metadata layout");

_Static_assert(STORE_CAP<=(STORE_SPAN-1)*512u,"slot capacity");
static uint8_t store_tmp[STORE_CAP];
static int store_slot=-1,store_ready=0,store_legacy=0;
static uint32_t store_gen=0;
typedef union {uint16_t w[256];uint32_t d[128];uint8_t b[512];} store_sector;
static int store_flush(void){outb(0x1F7,0xE7);at_delay();return at_wait(0);}
static int store_io(uint32_t lba,uint16_t *b,int wr) {
    if(!((lba>=2048 && lba<6176)||(lba>=STORE_V2_BASE && lba<STORE_END))) return 0;
    outb(0x1F6,0xF0); at_delay(); if(!at_wait(0)) return 0;
    outb(0x1F2,1); outb(0x1F3,lba&255); outb(0x1F4,(lba>>8)&255); outb(0x1F5,(lba>>16)&255);
    outb(0x1F7,wr?0x30:0x20); at_delay(); if(!at_wait(1)) return 0;
    if(wr){for(int i=0;i<256;i++) __asm__ volatile("outw %0, %1"::"a"(b[i]),"Nd"((uint16_t)0x1F0));}
    else { /* Transfer one full ATA sector with string I/O; same PIO protocol. */
        uint16_t *dst=b; unsigned count=256;
        __asm__ volatile("cld; rep insw" : "+D"(dst), "+c"(count) : "d"((uint16_t)0x1F0) : "memory", "cc");
    }
    at_delay(); if(!at_wait(0)) return 0;
    if(wr==1&&!store_flush())return 0;return 1;
}
static uint32_t store_hash(const uint8_t *p,uint32_t n){uint32_t h=2166136261u;for(uint32_t i=0;i<n;i++)h=(h^p[i])*16777619u;return h;}
static int store_blank(uint16_t *b){for(int i=0;i<256;i++)if(b[i])return 0;return 1;}
static uint32_t store_u32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
/* Inspect header first. Payload is not trusted until hash and tree checks pass. */
static int store_header_at(uint32_t base,int ver,uint32_t *gen,uint32_t *len,uint32_t *hash){
    store_sector b; if(!store_io(base,b.w,0))return -1;
    if(store_blank(b.w))return 0;
    if(ver==3&&b.d[0]==STORE_MIGRATING&&b.d[1]==~STORE_MIGRATING){*gen=b.d[2];return -2;}
    uint32_t n=b.d[1],g=b.d[2];
    if(b.d[0]!=(ver==1?STORE_V1:ver==2?STORE_V2:STORE_V3)||!g||(ver==1?n!=STORE_OLD_LEN:(n<128u*STORE_META||n>(ver==2?STORE_V2_CAP:STORE_CAP))))return -1;
    *gen=g;*len=n;*hash=b.d[3];return 1;
}
/* Return 1 only after reading the full payload and verifying its hash. */
static int store_scan_at(uint32_t base,int ver,uint32_t *gen,uint32_t *len){
    uint32_t hash=0;int r=store_header_at(base,ver,gen,len,&hash);if(r!=1)return r;
    store_sector b;uint32_t n=*len;
    for(uint32_t off=0;off<n;off+=512){if(!store_io(base+1+off/512,b.w,0))return -1;for(uint32_t j=0;j<512&&off+j<n;j++)store_tmp[off+j]=b.b[j];}
    return store_hash(store_tmp,n)==hash?1:-1;
}
/* Validate complete tree before changing RAM. Both layouts share metadata offsets. */
static int store_decode(uint32_t n,int ver){
    int legacy=ver==1;uint32_t total=0;
    uint32_t offsets[128],pos=0;uint8_t used[128];
    for(unsigned i=0;i<128;i++){
        uint32_t meta=legacy?STORE_OLD_STRIDE:STORE_META;
        if(pos>n||meta>n-pos)return 0;offsets[i]=pos;const uint8_t *p=store_tmp+pos;
        unsigned u=p[legacy?4184:88];if(u>1)return 0;used[i]=u;
        uint32_t size=u?store_u32(p+84):0;
        if(size>(legacy?4096u:ver==2?65536u:VFS_MAX_DATA)||size>VFS_POOL_CAP-total)return 0;total+=size;
        if(u){uint32_t type=store_u32(p+68),parent=store_u32(p+72);if(store_u32(p)!=i||parent>=128||(type!=NODE_DIR&&type!=NODE_FILE)||(type==NODE_DIR&&size)||p[76]>=16||p[77]>1)return 0;unsigned k=0;while(k<64&&p[4+k])k++;if(!k||k==64)return 0;}
        pos+=meta;if(!legacy){if(size>n-pos)return 0;pos+=size;}
    }
    if(pos!=n||!used[0]||store_u32(store_tmp+68)!=NODE_DIR||store_u32(store_tmp+72)!=0)return 0;
    for(unsigned i=1;i<128;i++)if(used[i]){unsigned j=i,k;for(k=0;j&&k<128;k++){j=store_u32(store_tmp+offsets[j]+72);if(j>=128||!used[j]||store_u32(store_tmp+offsets[j]+68)!=NODE_DIR)return 0;}if(j)return 0;}
    vfs_restore_reset();vfs_node_t *nodes=(vfs_node_t*)vfs_snapshot();for(unsigned i=0;i<128;i++){
        uint8_t *dst=(uint8_t*)&nodes[i];const uint8_t *p=store_tmp+offsets[i];
        for(unsigned j=0;j<sizeof(vfs_node_t);j++)dst[j]=0;if(!used[i])continue;
        for(unsigned j=0;j<88;j++)dst[j]=p[j];nodes[i].used=1;
        if(vfs_restore_data(i,p+(legacy?88:STORE_META),nodes[i].size))return 0;
    }return 1;
}
static uint32_t store_encode(void){
    const vfs_node_t *nodes=(const vfs_node_t*)vfs_snapshot();uint32_t p=0;
    for(unsigned i=0;i<128;i++){
        const uint8_t *s=(const uint8_t*)&nodes[i];unsigned used=nodes[i].used,size=used?nodes[i].size:0;
        if(used>1||size>VFS_MAX_DATA||p>STORE_CAP-STORE_META||size>STORE_CAP-p-STORE_META)return 0;
        for(unsigned j=0;j<88;j++)store_tmp[p+j]=used?s[j]:0;
        store_tmp[p+88]=used;store_tmp[p+89]=store_tmp[p+90]=store_tmp[p+91]=0;p+=STORE_META;
        for(unsigned j=0;j<size;j++)store_tmp[p++]=nodes[i].data[j];
    }return p;
}
static int store_region_blank(uint32_t start,uint32_t end){store_sector b;for(uint32_t l=start;l<end;l++)if(!store_io(l,b.w,0)||!store_blank(b.w))return 0;return 1;}
static void store_load(void){
    if(ata_probe()!=1){vga_print("[ERROR] Disco VFS no disponible. RAM solamente.\n");return;}
    int interrupted=0;uint32_t previous_gen=0;
    for(int ver=3;ver>=1;ver--){
        uint32_t base=ver==3?STORE_BASE:ver==2?STORE_V2_BASE:2048u;
        uint32_t span=ver==3?STORE_SPAN:ver==2?STORE_V2_SPAN:2048u;
        uint32_t g[2]={0,0},n[2]={0,0},hash[2]={0,0};int r[2];
        for(int i=0;i<2;i++)r[i]=store_header_at(base+span*i,ver,&g[i],&n[i],&hash[i]);
        if(r[0]==0&&r[1]==0)continue;
        if(ver==3&&r[0]==-2&&r[1]==0){interrupted=1;previous_gen=g[0];continue;}
        int first=r[0]==1&&(r[1]!=1||g[0]>=g[1])?0:1;
        for(int j=0;j<2;j++){int slot=j?1-first:first;uint32_t gg,nn;if(r[slot]!=1)continue;
            if(store_scan_at(base+span*slot,ver,&gg,&nn)!=1||gg!=g[slot]||nn!=n[slot]||(interrupted&&gg!=previous_gen)||!store_decode(nn,ver))continue;
            store_slot=ver==3?slot:-1;store_gen=gg;store_ready=1;store_legacy=ver==3?0:ver;
            vga_print(ver==3?"[OK] Archivos VFS3 recuperados.\n":ver==2?"[OK] Archivos VFS2 recuperados. sync migra a VFS3.\n":"[OK] Archivos VFS1 recuperados. sync migra a VFS3.\n");return;
        }goto fail; /* never silently roll back from an unreadable newer format */
    }
    if((interrupted&&previous_gen)||!store_region_blank(2048,6144))goto fail;
    store_ready=1;vga_print("Disco VFS vacio. Usa sync para guardar.\n");return;
fail: vga_print("[ERROR] VFS ilegible. Escritura VFS bloqueada. Restaura respaldo.\n");
}
static void store_save(void){
    store_sector b;int slot=store_slot==0?1:0;uint32_t base=STORE_BASE+STORE_SPAN*slot;
    if(!store_ready||ata_probe()!=1||store_gen==0xffffffffu)goto fail;
    if(!store_io(base,b.w,0))goto fail;
    if(store_blank(b.w)){vga_print("Verificando zona VFS3 reservada...\n");if(!store_region_blank(base,base+STORE_SPAN)){vga_print("Zona nueva ocupada o ilegible; no se escribe.\n");goto fail;}}
    else if(store_slot<0){if(b.d[0]!=STORE_MIGRATING||b.d[1]!=~STORE_MIGRATING||b.d[2]!=store_gen)goto fail;}
    else if(b.d[0]!=STORE_V3&&!(b.d[0]==STORE_PENDING&&b.d[1]==~STORE_PENDING)&&!(b.d[0]==STORE_MIGRATING&&b.d[1]==~STORE_MIGRATING))goto fail;
    uint32_t n=store_encode();if(!n)goto fail;uint32_t hash=store_hash(store_tmp,n);
    for(unsigned j=0;j<256;j++)b.w[j]=0;b.d[0]=store_slot<0?STORE_MIGRATING:STORE_PENDING;b.d[1]=~b.d[0];b.d[2]=store_gen;
    if(!store_io(base,b.w,1))goto fail;
    for(uint32_t off=0;off<n;off+=512){for(unsigned j=0;j<512;j++)b.b[j]=off+j<n?store_tmp[off+j]:0;if(!store_io(base+1+off/512,b.w,2))goto fail;}
    if(!store_flush())goto fail;
    for(unsigned j=0;j<256;j++)b.w[j]=0;b.d[0]=STORE_V3;b.d[1]=n;b.d[2]=store_gen+1;b.d[3]=hash;
    if(!store_io(base,b.w,1))goto fail;
    uint32_t g,len;if(store_scan_at(base,3,&g,&len)!=1||g!=store_gen+1||len!=n||store_hash(store_tmp,len)!=hash)goto fail;
    store_slot=slot;store_gen=g;store_ready=1;store_legacy=0;vga_print("[OK] Archivos y carpetas guardados (VFS3).\n");return;
fail: vga_print("[ERROR] No se pudo guardar. No apagues sin respaldo.\n");
}
