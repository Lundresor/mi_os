#include "vfs.h"

/* Tabla de archivos y directorios */
static vfs_node_t nodes[VFS_MAX_NODES];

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
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        nodes[i].used = 0;
    }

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
    if (nodes[id_padre].type != NODE_DIR) return -1;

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
            nodes[i].pw_hash = 0;
            nodes[i].size = 0;
            nodes[i].data[0] = 0;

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

    if (nodes[idx].type != NODE_DIR) {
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

    if (!data && len != 0)
        return -1;

    if (nodes[idx].is_protected)
        return -1;

    uint32_t inicio = append ? nodes[idx].size : 0;

    if (inicio > VFS_MAX_DATA)
        return -1;

    if (len > VFS_MAX_DATA - inicio)
        return -1;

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

    if (uid != 0 && nodes[idx].owner_uid != uid)
        return -1;

    if (nodes[idx].is_protected)
        return -1;

    for (uint32_t i = 0; i < VFS_MAX_DATA; i++) {
        nodes[idx].data[i] = 0;
    }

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
    if (uid != 0 && nodes[i].owner_uid != uid) return -1;
    if (buscar_ruta(dst) >= 0 || nodes[i].size > VFS_MAX_DATA) return -1;
    if (vfs_create_file(dst, nodes[i].owner_uid, 0) != 0) return -1;
    int j = buscar_ruta(dst);
    if (j <= 0) return -1;
    nodes[j].size = nodes[i].size;
    for (uint32_t n = 0; n < nodes[i].size; n++) nodes[j].data[n] = nodes[i].data[n];
    if (move && vfs_remove_file(src, uid) != 0) {
        vfs_remove_file(dst, 0);
        return -1;
    }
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
