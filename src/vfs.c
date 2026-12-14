#include "vfs.h"

/* Tabla de archivos y directorios */
static vfs_node_t nodes[VFS_MAX_NODES];
/* Packed shared arena; allocation is proportional to bytes used. No disk pointers. */
static uint8_t arena[VFS_POOL_CAP];
static uint32_t arena_end;
static void bytes_move(uint8_t *d,const uint8_t *s,uint32_t n){
    if(d<s){for(uint32_t i=0;i<n;i++)d[i]=s[i];}
    else if(d>s){while(n){--n;d[n]=s[n];}}
}
static uint32_t pool_used(void){uint32_t n=0;for(unsigned i=0;i<VFS_MAX_NODES;i++)if(nodes[i].used)n+=nodes[i].size;return n;}
static void pool_compact(void){
    unsigned order[VFS_MAX_NODES],count=0;
    for(unsigned i=0;i<VFS_MAX_NODES;i++)if(nodes[i].used&&nodes[i].size){unsigned j=count;while(j&&nodes[order[j-1]].data>nodes[i].data){order[j]=order[j-1];--j;}order[j]=i;++count;}
    uint32_t pos=0;for(unsigned j=0;j<count;j++){vfs_node_t *n=&nodes[order[j]];bytes_move(arena+pos,n->data,n->size);n->data=arena+pos;pos+=n->size;}
    arena_end=pos;
}
static int pool_resize(int idx,uint32_t size){
    uint32_t old=nodes[idx].size,total=pool_used();
    if(size>VFS_MAX_DATA||size>VFS_POOL_CAP-(total-old))return -1;
    pool_compact();
    uint32_t pos=old?(uint32_t)(nodes[idx].data-arena):arena_end;
    uint32_t tail=pos+old;
    bytes_move(arena+pos+size,arena+tail,arena_end-tail);
    for(unsigned i=0;i<VFS_MAX_NODES;i++)if((int)i!=idx&&nodes[i].used&&nodes[i].size&&nodes[i].data>=arena+tail)nodes[i].data=arena+(nodes[i].data-arena-old+size);
    arena_end=arena_end-old+size;nodes[idx].size=size;nodes[idx].data=size?arena+pos:0;
    return 0;
}
void vfs_restore_reset(void){for(unsigned i=0;i<VFS_MAX_NODES;i++){uint8_t *p=(uint8_t*)&nodes[i];for(unsigned j=0;j<sizeof nodes[i];j++)p[j]=0;}arena_end=0;}
int vfs_restore_reserve(unsigned i,uint32_t n,uint8_t **out){if(i>=VFS_MAX_NODES||!out||n>VFS_MAX_DATA||n>VFS_POOL_CAP-arena_end)return -1;nodes[i].size=n;nodes[i].data=n?arena+arena_end:0;*out=nodes[i].data;arena_end+=n;return 0;}
int vfs_restore_data(unsigned i,const uint8_t *p,uint32_t n){uint8_t *out;if(vfs_restore_reserve(i,n,&out))return -1;for(uint32_t j=0;j<n;j++)out[j]=p[j];return 0;}

_Static_assert(__builtin_offsetof(vfs_node_t,mode_tag)==78,"mode offset");
static uint8_t actor;
void vfs_actor(uint8_t uid){actor=uid;}
static unsigned mode_of(int i){unsigned m=nodes[i].mode_tag;return (m&0xfe00)==0x8000?m&0777:(i==0||(nodes[i].parent_id==0&&nodes[i].name[0]=='h'&&nodes[i].name[1]=='o'&&nodes[i].name[2]=='m'&&nodes[i].name[3]=='e'&&!nodes[i].name[4])?0755:nodes[i].type==NODE_DIR?0700:0600);}
static int allowed(int i,unsigned mask){if(i<0||i>=VFS_MAX_NODES||!nodes[i].used)return 0;if(!actor)return 1;unsigned shift=nodes[i].owner_uid==actor?6:(nodes[i].owner_uid!=0?3:0);return ((mode_of(i)>>shift)&mask)==mask;}
static int ancestors(int i){for(int k=0;k<VFS_MAX_NODES;k++){if(i==0)return allowed(0,1);i=nodes[i].parent_id;if(!allowed(i,1))return 0;}return 0;}
static int access_node(int i,unsigned mask){return allowed(i,mask)&&ancestors(i);}


/* Comparar cadenas */
static int iguales(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* Copiar cadenas */
static void copiar(char *dst, const char *src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* Inicializar sistema de archivos */
int vfs_init(void) {
    vfs_restore_reset();

    nodes[0].used = 1;
    nodes[0].id = 0;
    nodes[0].parent_id = 0;
    nodes[0].type = NODE_DIR;
    nodes[0].owner_uid = 0;
    nodes[0].is_protected = 0;
    nodes[0].size = 0;

    copiar(nodes[0].name, "/", VFS_MAX_NAME);

    return 0;
}

/* Buscar un elemento dentro de una carpeta */
static int buscar_hijo(int padre, const char *nombre) {
    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (nodes[i].used &&
            nodes[i].parent_id == (uint32_t)padre &&
            iguales(nodes[i].name, nombre)) {
            return i;
        }
    }
    return -1;
}

/* Buscar una ruta absoluta */
static int buscar_ruta(const char *ruta) {
    if (!ruta || ruta[0] != '/') return -1;

    int actual = 0;
    int pos = 1;

    while (ruta[pos]) {
        char nombre[VFS_MAX_NAME];
        int n = 0;

        while (ruta[pos] == '/') pos++;
        if (!ruta[pos]) break;

        while (ruta[pos] && ruta[pos] != '/') {
            if (n >= VFS_MAX_NAME - 1) return -1;
            nombre[n++] = ruta[pos++];
        }

        nombre[n] = '\0';

        if (nodes[actual].type != NODE_DIR)
            return -1;

        if (iguales(nombre, ".")) continue;

        if (iguales(nombre, "..")) {
            actual = nodes[actual].parent_id;
            continue;
        }

        actual = buscar_hijo(actual, nombre);

        if (actual < 0) return -1;
    }

    return actual;
}

/* Crear archivo o directorio */
static int crear_nodo(const char *ruta,
                      vfs_type_t tipo,
                      uint8_t uid,
                      char *ruta_final) {

    if (!ruta || ruta[0] != '/') return -1;

    int longitud = 0;

    while (ruta[longitud]) {
        longitud++;
        if (longitud >= VFS_MAX_PATH) return -1;
    }

    if (longitud <= 1) return -1;
    if (ruta[longitud - 1] == '/') return -1;

    int corte = longitud - 1;

    while (corte > 0 && ruta[corte] != '/') {
        corte--;
    }

    char padre[VFS_MAX_PATH];
    char nombre[VFS_MAX_NAME];

    if (corte == 0) {
        copiar(padre, "/", VFS_MAX_PATH);
    } else {
        for (int i = 0; i < corte; i++) {
            padre[i] = ruta[i];
        }
        padre[corte] = '\0';
    }

    if (longitud - corte - 1 >= VFS_MAX_NAME)
        return -1;

    copiar(nombre, ruta + corte + 1, VFS_MAX_NAME);

    if (iguales(nombre, ".") || iguales(nombre, ".."))
        return -1;

    int id_padre = buscar_ruta(padre);

    if (id_padre < 0) return -1;
    if (nodes[id_padre].type != NODE_DIR || !access_node(id_padre,3)) return -1;

    if (buscar_hijo(id_padre, nombre) >= 0)
        return -1;

    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (!nodes[i].used) {
            nodes[i].id = i;
            nodes[i].used = 1;
            nodes[i].type = tipo;
            nodes[i].parent_id = id_padre;
            nodes[i].owner_uid = uid;
            nodes[i].is_protected = 0;
            nodes[i].mode_tag = 0;
            nodes[i].pw_hash = 0;
            nodes[i].size = 0;
            nodes[i].data = 0;

            copiar(nodes[i].name, nombre, VFS_MAX_NAME);

            if (ruta_final) {
                copiar(ruta_final, ruta, VFS_MAX_PATH);
            }

            return 0;
        }
    }

    return -1;
}

/* Crear archivo */
int vfs_create_file(const char *canon_path,
                    uint8_t uid,
                    char *out_full_path) {

    return crear_nodo(canon_path, NODE_FILE,
                      uid, out_full_path);
}

/* Crear directorio */
int vfs_mkdir(const char *canon_path,
              uint8_t uid,
              char *out_full_path) {

    return crear_nodo(canon_path, NODE_DIR,
                      uid, out_full_path);
}

/* Resolver rutas absolutas y relativas */
int vfs_resolve_path(const char *cwd,
                     const char *input,
                     char *out_canon) {

    if (!cwd || !input || !out_canon)
        return -1;

    if (cwd[0] != '/')
        return -1;

    char ruta[VFS_MAX_PATH];
    int n = 0;

    if (input[0] != '/') {
        while (cwd[n]) {
            if (n >= VFS_MAX_PATH - 1)
                return -1;

            ruta[n] = cwd[n];
            n++;
        }

        if (ruta[n - 1] != '/') {
            if (n >= VFS_MAX_PATH - 1)
                return -1;

            ruta[n++] = '/';
        }
    }

    for (int i = 0; input[i]; i++) {
        if (n >= VFS_MAX_PATH - 1)
            return -1;

        ruta[n++] = input[i];
    }

    ruta[n] = '\0';

    int pos = 0;
    int len = 1;

    out_canon[0] = '/';
    out_canon[1] = '\0';

    while (ruta[pos]) {

        while (ruta[pos] == '/') pos++;

        if (!ruta[pos]) break;

        char parte[VFS_MAX_NAME];
        int p = 0;

        while (ruta[pos] && ruta[pos] != '/') {
            if (p >= VFS_MAX_NAME - 1)
                return -1;

            parte[p++] = ruta[pos++];
        }

        parte[p] = '\0';

        /* Permanecer en el directorio actual */
        if (iguales(parte, "."))
            continue;

        /* Regresar al directorio padre */
        if (iguales(parte, "..")) {
            while (len > 1 &&
                   out_canon[len - 1] != '/') {
                len--;
            }

            if (len > 1) len--;

            out_canon[len] = '\0';
            continue;
        }

        /* Comprobar espacio disponible */
        if (len + (len > 1 ? 1 : 0) + p
            >= VFS_MAX_PATH)
            return -1;

        if (len > 1)
            out_canon[len++] = '/';

        for (int i = 0; i < p; i++) {
            out_canon[len++] = parte[i];
        }

        out_canon[len] = '\0';
    }

    return 0;
}

/* Comprobar si una ruta es un directorio */
int vfs_is_dir(const char *ruta) {
    int idx = buscar_ruta(ruta);

    if (idx < 0)
        return 0;

    return nodes[idx].type == NODE_DIR;
}

/* Comprobar si una ruta existe */
int vfs_exists(const char *ruta) {
    return buscar_ruta(ruta) >= 0;
}

/* Funcion de impresion de la consola */
extern void vfs_print(const char *texto);

/* Listar archivos y directorios */
int vfs_ls(const char *canon_path) {
    int idx = buscar_ruta(canon_path);

    if (idx < 0) {
        vfs_print("Error: ruta inexistente\n");
        return -1;
    }

    if (nodes[idx].type != NODE_DIR || !access_node(idx,5)) {
        vfs_print("Error: no es un directorio\n");
        return -1;
    }

    int encontrados = 0;

    for (int i = 0; i < VFS_MAX_NODES; i++) {

        if (!nodes[i].used)
            continue;

        if (i == idx)
            continue;

        if (nodes[i].parent_id != nodes[idx].id)
            continue;

        if (nodes[i].type == NODE_DIR) {
            vfs_print("[DIR]  ");
        } else {
            vfs_print("[FILE] ");
        }

        vfs_print(nodes[i].name);
        vfs_print("\n");

        encontrados++;
    }

    if (encontrados == 0) {
        vfs_print("(Directorio vacio)\n");
    }

    return 0;
}

/* Escribir contenido en un archivo */
int vfs_write_file(const char *canon_path,
                   const uint8_t *data,
                   uint32_t len,
                   int append) {

    int idx = buscar_ruta(canon_path);

    if (idx < 0)
        return -1;

    if (nodes[idx].type != NODE_FILE)
        return -1;

    if (!access_node(idx,2)) return -1;
    if (!data && len != 0)
        return -1;

    if (nodes[idx].is_protected)
        return -1;

    uint32_t inicio = append ? nodes[idx].size : 0;

    if (inicio > VFS_MAX_DATA)
        return -1;

    if (len > VFS_MAX_DATA - inicio)
        return -1;

    if(pool_resize(idx,inicio+len))return -1;
    for (uint32_t i = 0; i < len; i++) {
        nodes[idx].data[inicio + i] = data[i];
    }

    nodes[idx].size = inicio + len;

    return 0;
}

/* Leer contenido de un archivo */
int vfs_read_file(const char *canon_path,
                  uint8_t *buf,
                  uint32_t max_len,
                  uint32_t *out_len) {

    int idx = buscar_ruta(canon_path);

    if (idx < 0)
        return -1;

    if (nodes[idx].type != NODE_FILE)
        return -1;

    if (!access_node(idx,4)) return -1;
    if (!buf || !out_len)
        return -1;

    if (nodes[idx].is_protected)
        return -1;

    uint32_t len = nodes[idx].size;

    if (len > max_len || len > VFS_MAX_DATA)
        return -1;

    for (uint32_t i = 0; i < len; i++) {
        buf[i] = nodes[idx].data[i];
    }

    *out_len = len;

    return 0;
}

/* Eliminar un archivo */
int vfs_remove_file(const char *canon_path,
                    uint8_t uid) {

    int idx = buscar_ruta(canon_path);

    if (idx <= 0)
        return -1;

    if (nodes[idx].type != NODE_FILE)
        return -1;

    if (!access_node(idx,2) || !access_node(nodes[idx].parent_id,3)) return -1;
    if (uid != 0 && nodes[idx].owner_uid != uid)
        return -1;

    if (nodes[idx].is_protected)
        return -1;

    for (uint32_t i = 0; i < nodes[idx].size; i++) nodes[idx].data[i]=0;
    nodes[idx].data=0;

    nodes[idx].size = 0;
    nodes[idx].name[0] = '\0';
    nodes[idx].pw_hash = 0;
    nodes[idx].is_protected = 0;
    nodes[idx].used = 0;

    return 0;
}

/* Copiar o mover archivos sin sobrescribir el destino. */
static int transfer_file(const char *src, const char *dst, uint8_t uid, int move) {
    int i = buscar_ruta(src);
    if (i <= 0 || nodes[i].type != NODE_FILE || nodes[i].is_protected) return -1;
    if (!access_node(i,4) || (move && (!access_node(i,2)||!access_node(nodes[i].parent_id,3)))) return -1;
    if (uid != 0 && nodes[i].owner_uid != uid) return -1;
    if (buscar_ruta(dst) >= 0 || nodes[i].size > VFS_MAX_DATA) return -1;
    if (vfs_create_file(dst, nodes[i].owner_uid, 0) != 0) return -1;
    int j = buscar_ruta(dst);
    if (j <= 0) return -1;
    nodes[j].mode_tag=nodes[i].mode_tag;
    if(move){nodes[j].size=nodes[i].size;nodes[j].data=nodes[i].data;nodes[i].size=0;nodes[i].data=0;nodes[i].used=0;return 0;}
    if(pool_resize(j,nodes[i].size)){nodes[j].used=0;return -1;}
    for(uint32_t n=0;n<nodes[i].size;n++)nodes[j].data[n]=nodes[i].data[n];
    return 0;
}
int vfs_copy(const char *src, const char *dst, uint8_t uid) {
    return transfer_file(src, dst, uid, 0);
}
int vfs_move(const char *src, const char *dst, uint8_t uid) {
    return transfer_file(src, dst, uid, 1);
}

uint8_t *vfs_snapshot(void) { return (uint8_t *)nodes; }
uint32_t vfs_snapshot_size(void) { return sizeof(nodes); }

/* Advanced operations; unchanged on-disk node layout. */
static int adv_under(int n,int root) {
    for(int k=0;k<VFS_MAX_NODES;k++) { if(n==root)return 1; if(n<=0||n>=VFS_MAX_NODES||!nodes[n].used)return 0; n=nodes[n].parent_id; } return 0;
}
static int adv_path(int n,char *out) {
    int chain[VFS_MAX_NODES], count=0,p=0;
    while(n>0 && n<VFS_MAX_NODES && count<VFS_MAX_NODES && nodes[n].used) {chain[count++]=n;n=nodes[n].parent_id;}
    if(n!=0)return -1; out[p++]='/';
    while(count) {int i=chain[--count]; if(p>1) {if(p>=VFS_MAX_PATH-1)return -1;out[p++]='/';} for(int j=0;nodes[i].name[j];j++){if(p>=VFS_MAX_PATH-1)return -1;out[p++]=nodes[i].name[j];}}
    out[p]=0;return p;
}
static void adv_num(uint32_t n) {char b[12];int p=11;b[p]=0;do{b[--p]='0'+n%10;n/=10;}while(n);vfs_print(b+p);}
int vfs_remove_dir(const char *path,const char *cwd,int recursive,int force,uint8_t uid) {
    (void)force;int r=buscar_ruta(path), c=buscar_ruta(cwd);uint8_t selected[VFS_MAX_NODES]={0};
    if(r<=0||nodes[r].type!=NODE_DIR||adv_under(c,r)||!access_node(nodes[r].parent_id,3))return -1;
    for(int i=1;i<VFS_MAX_NODES;i++)if(nodes[i].used&&adv_under(i,r)){if(!access_node(i,nodes[i].type==NODE_DIR?3:2)||!access_node(nodes[i].parent_id,3)||(i!=r&&!recursive)||nodes[i].is_protected||(uid&&nodes[i].owner_uid!=uid))return -1;selected[i]=1;}
    for(int i=1;i<VFS_MAX_NODES;i++)if(selected[i]){uint8_t *p=(uint8_t*)&nodes[i];for(unsigned j=0;j<sizeof(nodes[i]);j++)p[j]=0;}return 0;
}
int vfs_copy_tree(const char *src,const char *dst,uint8_t uid) {
    int r=buscar_ruta(src),map[VFS_MAX_NODES],list[VFS_MAX_NODES],count=0,free=0;char path[VFS_MAX_PATH];
    if(r<=0||nodes[r].type!=NODE_DIR||buscar_ruta(dst)>=0)return -1;
    int sl=adv_path(r,path),dl=0;while(dst[dl])dl++;if(sl<0)return -1;
    for(int i=0;i<VFS_MAX_NODES;i++){map[i]=-1;if(!nodes[i].used)free++;else if(adv_under(i,r)){int l=adv_path(i,path);if(!access_node(i,nodes[i].type==NODE_DIR?5:4)||l<0||dl+l-sl>=VFS_MAX_PATH||nodes[i].is_protected||(uid&&nodes[i].owner_uid!=uid))return -1;list[count++]=i;}}
    if(free<count)return -1;
    /* Reject a destination inside source, even when its parent exists. */
    adv_path(r,path);int k=0;while(path[k]&&path[k]==dst[k])k++;if(!path[k]&&dst[k]=='/')return -1;
    if(vfs_mkdir(dst,nodes[r].owner_uid,0))return -1;map[r]=buscar_ruta(dst);nodes[map[r]].mode_tag=nodes[r].mode_tag;
    for(int pass=0;pass<count;pass++)for(int j=0;j<count;j++){int i=list[j];if(map[i]>=0||map[nodes[i].parent_id]<0)continue;int n=1;while(n<VFS_MAX_NODES&&nodes[n].used)n++;if(n==VFS_MAX_NODES)goto rollback;nodes[n]=nodes[i];nodes[n].size=0;nodes[n].data=0;nodes[n].id=n;nodes[n].parent_id=map[nodes[i].parent_id];map[i]=n;if(pool_resize(n,nodes[i].size))goto rollback;for(uint32_t b=0;b<nodes[i].size;b++)nodes[n].data[b]=nodes[i].data[b];}
    for(int j=0;j<count;j++)if(map[list[j]]<0)goto rollback;return 0;
rollback: for(int j=0;j<count;j++)if(map[list[j]]>=0)nodes[map[list[j]]].used=0;return -1;
}
static void long_one(int i);
int vfs_report(const char *path,int mode,const char *name) {
    int r=buscar_ruta(path);char p[VFS_MAX_PATH];uint32_t total=0;int found=0;if(r<0||!access_node(r,nodes[r].type==NODE_DIR?5:4))return -1;
    if(mode==2){vfs_print(nodes[r].type==NODE_DIR?"Directorio: ":"Archivo: ");vfs_print(path);vfs_print("\nBytes: ");adv_num(nodes[r].size);vfs_print("\n");long_one(r);return 0;}
    /* Depth-first traversal without recursive stack use. */
    int stack[VFS_MAX_NODES],next[VFS_MAX_NODES],d=0;stack[0]=r;next[0]=0;
    while(d>=0){int i=stack[d];if(!access_node(i,nodes[i].type==NODE_DIR?5:4)){d--;continue;}if(next[d]==0){if(nodes[i].type==NODE_FILE)total+=nodes[i].size;if(mode==0||(mode==1&&iguales(nodes[i].name,name))){if(adv_path(i,p)>=0){vfs_print(p);vfs_print(nodes[i].type==NODE_DIR?" [DIR]\n":" [FILE]\n");found++;}}next[d]=1;}
    int j=next[d];while(j<VFS_MAX_NODES&&(!nodes[j].used||nodes[j].parent_id!=(uint32_t)i||j==i))j++;if(j==VFS_MAX_NODES||d==VFS_MAX_NODES-1){d--;continue;}next[d]=j+1;stack[++d]=j;next[d]=0;}
    if(mode==3){adv_num(total);vfs_print(" bytes de contenido\n");}if(mode==1&&!found)vfs_print("Sin resultados\n");return 0;
}

extern const char *vfs_owner_name(unsigned uid);
int vfs_access_dir(const char *path){int i=buscar_ruta(path);return i>=0&&nodes[i].type==NODE_DIR&&access_node(i,1);}
int vfs_chmod(const char *path,unsigned mode){int i=buscar_ruta(path);if(i<0||mode>0777||!ancestors(i)||(actor&&nodes[i].owner_uid!=actor))return -1;nodes[i].mode_tag=0x8000|mode;return 0;}
int vfs_chown(const char *path,uint8_t uid){int i=buscar_ruta(path);if(actor||i<=0)return -1;nodes[i].owner_uid=uid;return 0;}
int vfs_uid_used(uint8_t uid){for(int i=0;i<VFS_MAX_NODES;i++)if(nodes[i].used&&nodes[i].owner_uid==uid)return 1;return 0;}
static void long_one(int i){char b[12];b[0]=nodes[i].type==NODE_DIR?'d':'-';unsigned m=mode_of(i);for(int j=0;j<9;j++)b[j+1]=(m&(1u<<(8-j)))?"rwx"[j%3]:'-';b[10]=0;vfs_print(b);vfs_print(" ");vfs_print(vfs_owner_name(nodes[i].owner_uid));vfs_print(" ");adv_num(nodes[i].size);vfs_print(" ");vfs_print(nodes[i].name);vfs_print("\n");}
int vfs_long(const char *path){int i=buscar_ruta(path);if(i<0||!access_node(i,nodes[i].type==NODE_DIR?5:4))return -1;if(nodes[i].type==NODE_FILE)long_one(i);else for(int j=1;j<VFS_MAX_NODES;j++)if(nodes[j].used&&nodes[j].parent_id==(uint32_t)i)long_one(j);return 0;}

int vfs_entries(const char *path,vfs_entry_t *out){int r=buscar_ruta(path),n=0;if(r<0||nodes[r].type!=NODE_DIR||!access_node(r,5))return -1;for(int i=1;i<VFS_MAX_NODES;i++)if(nodes[i].used&&nodes[i].parent_id==(uint32_t)r){copiar(out[n].name,nodes[i].name,VFS_MAX_NAME);out[n].dir=nodes[i].type==NODE_DIR;out[n].uid=nodes[i].owner_uid;out[n++].mode=mode_of(i);}return n;}

int vfs_can_edit(const char *path){int i=buscar_ruta(path);return i>=0&&nodes[i].type==NODE_FILE&&!nodes[i].is_protected&&access_node(i,6);}

/* Read-only borrowed pointer, valid until next VFS mutation. */
int vfs_read_view(const char *p,const uint8_t **out,uint32_t *len){int i=buscar_ruta(p);if(i<0||!out||!len||nodes[i].type!=NODE_FILE||!access_node(i,4)||nodes[i].is_protected)return -1;*out=nodes[i].data;*len=nodes[i].size;return 0;}
