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
#define STORE_CAP (VFS_MAX_NODES*STORE_META+VFS_DISK_POOL_CAP)
#define STORE_V2_CAP (128u*(STORE_META+65536u))
_Static_assert(__builtin_offsetof(vfs_node_t,data)==88,"metadata layout");

_Static_assert(STORE_CAP<=(STORE_SPAN-1)*512u,"slot capacity");
/* Streaming snapshots: one cached sector, no full duplicate of VFS. */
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
/* Disk reader with a single sector cache and bounded offsets. */
typedef struct {uint32_t base,len,sector;store_sector b;} store_reader;
static void store_reader_init(store_reader *r,uint32_t base,uint32_t len){r->base=base;r->len=len;r->sector=~0u;}
static int store_read(store_reader *r,uint32_t off,uint8_t *dst,uint32_t n){
    if(off>r->len||n>r->len-off)return 0;
    while(n){uint32_t sec=off/512u,j=off%512u,t=512u-j;if(t>n)t=n;
        if(r->sector!=sec){if(!store_io(r->base+1u+sec,r->b.w,0)){r->sector=~0u;return 0;}r->sector=sec;}
        for(uint32_t i=0;i<t;i++)dst[i]=r->b.b[j+i];dst+=t;off+=t;n-=t;
    }return 1;
}
static uint32_t store_hash_more(uint32_t h,const uint8_t *p,uint32_t n){for(uint32_t i=0;i<n;i++)h=(h^p[i])*16777619u;return h;}
static int store_scan_at(uint32_t base,int ver,uint32_t *gen,uint32_t *len){
    uint32_t hash=0;int r=store_header_at(base,ver,gen,len,&hash);if(r!=1)return r;
    store_sector b;uint32_t n=*len,h=2166136261u;
    for(uint32_t off=0;off<n;off+=512){if(!store_io(base+1+off/512,b.w,0))return -1;uint32_t t=n-off;if(t>512)t=512;h=store_hash_more(h,b.b,t);}
    return h==hash?1:-1;
}
/* Validate metadata and hierarchy before replacing RAM. On a second-pass
 * I/O failure, discard partial restoration; caller may try the other slot. */
static int store_decode(uint32_t base,uint32_t n,int ver,uint32_t expected_hash){
    int legacy=ver==1;uint32_t total=0,pos=0,offsets[128];
    uint8_t meta[128][STORE_META];store_reader r;store_reader_init(&r,base,n);
    for(unsigned i=0;i<128;i++){
        uint32_t stride=legacy?STORE_OLD_STRIDE:STORE_META;
        if(pos>n||stride>n-pos)return 0;offsets[i]=pos;uint8_t *p=meta[i];
        if(!store_read(&r,pos,p,legacy?88:STORE_META))return 0;
        if(legacy&&!store_read(&r,pos+4184,p+88,1))return 0;
        unsigned u=p[88];if(u>1)return 0;uint32_t size=u?store_u32(p+84):0;
        if(size>(legacy?4096u:ver==2?65536u:VFS_MAX_DATA)||size>VFS_POOL_CAP-total)return 0;total+=size;
        if(u){uint32_t type=store_u32(p+68),parent=store_u32(p+72);if(store_u32(p)!=i||parent>=128||(type!=NODE_DIR&&type!=NODE_FILE)||(type==NODE_DIR&&size)||p[76]>=16||p[77]>1)return 0;unsigned k=0;while(k<64&&p[4+k])k++;if(!k||k==64)return 0;}
        pos+=stride;if(!legacy){if(size>n-pos)return 0;pos+=size;}
    }
    if(pos!=n||!meta[0][88]||store_u32(meta[0]+68)!=NODE_DIR||store_u32(meta[0]+72)!=0)return 0;
    for(unsigned i=1;i<128;i++)if(meta[i][88]){unsigned j=i,k;for(k=0;j&&k<128;k++){j=store_u32(meta[j]+72);if(j>=128||!meta[j][88]||store_u32(meta[j]+68)!=NODE_DIR)return 0;}if(j)return 0;}
    vfs_restore_reset();vfs_node_t *nodes=(vfs_node_t*)vfs_snapshot();
    uint32_t h=2166136261u;uint8_t raw[STORE_OLD_STRIDE];r.sector=~0u;
    for(unsigned i=0;i<128;i++){
        uint32_t stride=legacy?STORE_OLD_STRIDE:STORE_META;
        if(!store_read(&r,offsets[i],raw,stride))goto failed;
        unsigned used=raw[legacy?4184:88];if(used!=meta[i][88])goto failed;
        for(unsigned j=0;j<(legacy?88:STORE_META);j++)if(raw[j]!=meta[i][j])goto failed;
        h=store_hash_more(h,raw,stride);
        if(!used)continue;uint8_t *dst=(uint8_t*)&nodes[i],*data=0;
        for(unsigned j=0;j<88;j++)dst[j]=meta[i][j];nodes[i].used=1;
        if(vfs_restore_reserve(i,nodes[i].size,&data))goto failed;
        if(legacy){for(uint32_t j=0;j<nodes[i].size;j++)data[j]=raw[88+j];}
        else{if(!store_read(&r,offsets[i]+STORE_META,data,nodes[i].size))goto failed;h=store_hash_more(h,data,nodes[i].size);}
    }
    if(h!=expected_hash)goto failed;
    {uint32_t g,l,hh;if(store_header_at(base,ver,&g,&l,&hh)!=1||l!=n||hh!=expected_hash)goto failed;}
    return 1;
failed: vfs_init();return 0;
}
/* Writer accumulates exactly one sector. Hash is over logical bytes, not padding. */
typedef struct {uint32_t base,off,hash;store_sector b;} store_writer;
static int store_write(store_writer *w,const uint8_t *p,uint32_t n){
    if(w->off>STORE_CAP||n>STORE_CAP-w->off)return 0;
    while(n){uint32_t j=w->off%512u,t=512u-j;if(t>n)t=n;
        for(uint32_t i=0;i<t;i++)w->b.b[j+i]=p[i];w->hash=store_hash_more(w->hash,p,t);w->off+=t;p+=t;n-=t;
        if(w->off%512u==0&&!store_io(w->base+w->off/512u,w->b.w,2))return 0;
    }return 1;
}
static uint32_t store_encoded_size(void){
    const vfs_node_t *nodes=(const vfs_node_t*)vfs_snapshot();uint32_t p=0;
    for(unsigned i=0;i<128;i++){unsigned used=nodes[i].used,size=used?nodes[i].size:0;
        if(used>1||size>VFS_MAX_DATA||(size&&!nodes[i].data)||p>STORE_CAP-STORE_META||size>STORE_CAP-p-STORE_META)return 0;p+=STORE_META+size;
    }return p;
}
static int store_encode_at(uint32_t base,uint32_t n,uint32_t *hash){
    const vfs_node_t *nodes=(const vfs_node_t*)vfs_snapshot();store_writer w;w.base=base;w.off=0;w.hash=2166136261u;
    for(unsigned i=0;i<128;i++){
        uint8_t m[STORE_META];const uint8_t *s=(const uint8_t*)&nodes[i];unsigned used=nodes[i].used,size=used?nodes[i].size:0;
        for(unsigned j=0;j<88;j++)m[j]=used?s[j]:0;m[88]=used;m[89]=m[90]=m[91]=0;
        if(!store_write(&w,m,STORE_META)||!store_write(&w,nodes[i].data,size))return 0;
    }
    if(w.off!=n)return 0;uint32_t j=w.off%512u;if(j){for(uint32_t i=j;i<512;i++)w.b.b[i]=0;if(!store_io(base+1+w.off/512u,w.b.w,2))return 0;}
    *hash=w.hash;return 1;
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
            if(ver>=2 && n[slot]>128u*STORE_META+VFS_POOL_CAP){
                vga_print("[ERROR] VFS excede RAM del perfil. Arranca perfil 32.\n");
                goto fail;
            }
            if(store_scan_at(base+span*slot,ver,&gg,&nn)!=1||gg!=g[slot]||nn!=n[slot]||(interrupted&&gg!=previous_gen)||!store_decode(base+span*slot,nn,ver,hash[slot]))continue;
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
    uint32_t n=store_encoded_size(),hash;if(!n)goto fail;
    for(unsigned j=0;j<256;j++)b.w[j]=0;b.d[0]=store_slot<0?STORE_MIGRATING:STORE_PENDING;b.d[1]=~b.d[0];b.d[2]=store_gen;
    if(!store_io(base,b.w,1))goto fail;
    if(!store_encode_at(base,n,&hash))goto fail;
    if(!store_flush())goto fail;
    for(unsigned j=0;j<256;j++)b.w[j]=0;b.d[0]=STORE_V3;b.d[1]=n;b.d[2]=store_gen+1;b.d[3]=hash;
    if(!store_io(base,b.w,1))goto fail;
    uint32_t g,len,verified_hash;if(store_scan_at(base,3,&g,&len)!=1||g!=store_gen+1||len!=n||store_header_at(base,3,&g,&len,&verified_hash)!=1||verified_hash!=hash)goto fail;
    store_slot=slot;store_gen=g;store_ready=1;store_legacy=0;vga_print("[OK] Archivos y carpetas guardados (VFS3).\n");return;
fail: vga_print("[ERROR] No se pudo guardar. No apagues sin respaldo.\n");
}
