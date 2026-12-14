#define _POSIX_C_SOURCE 200809L
#include "mios_tui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <sys/stat.h>

static const UserAccount *cur_user(const OsState *st) {
    if (st->current_user_idx >= 0 && st->current_user_idx < st->user_count) {
        return &st->users[st->current_user_idx];
    }
    return &st->users[0];
}

static bool is_admin(const OsState *st) {
    return cur_user(st)->role == ROLE_ADMIN;
}

static void mode_to_rwx(uint16_t mode, char out[11]) {
    out[0] = '-';
    out[1] = (mode & 0400) ? 'r' : '-';
    out[2] = (mode & 0200) ? 'w' : '-';
    out[3] = (mode & 0100) ? 'x' : '-';
    out[4] = (mode & 0040) ? 'r' : '-';
    out[5] = (mode & 0020) ? 'w' : '-';
    out[6] = (mode & 0010) ? 'x' : '-';
    out[7] = (mode & 0004) ? 'r' : '-';
    out[8] = (mode & 0002) ? 'w' : '-';
    out[9] = (mode & 0001) ? 'x' : '-';
    out[10] = '\0';
}

static bool fs_has_perm(const OsState *st, const FsNode *node, char need_perm) {
    const UserAccount *u = cur_user(st);
    if (u->role == ROLE_ADMIN) return true;

    int shift = 0;
    if (strcmp(node->owner, u->username) == 0) {
        shift = 6;
    } else if (strcmp(node->group, "users") == 0 && strcmp(u->username, "usuario") == 0) {
        shift = 3;
    }

    uint16_t mask = 0;
    if (need_perm == 'r') mask = 04;
    else if (need_perm == 'w') mask = 02;
    else if (need_perm == 'x') mask = 01;

    return ((node->mode >> shift) & mask) != 0;
}

static int resolve_path(const OsState *st, const char *path) {
    if (!path || path[0] == '\0') return -1;
    int cur = 0;
    size_t i = 0;

    if (path[0] == '/') {
        cur = 0;
        while (path[i] == '/') i++;
    } else {
        cur = 0;
        char cwd_copy[MAX_PATH_LEN];
        snprintf(cwd_copy, sizeof(cwd_copy), "%s", st->cwd);
        char *tok = strtok(cwd_copy, "/");
        while (tok) {
            int found = -1;
            for (int n = 0; n < MAX_FS_NODES; n++) {
                if (st->nodes[n].used && st->nodes[n].parent_id == cur &&
                    strcmp(st->nodes[n].name, tok) == 0) {
                    found = n;
                    break;
                }
            }
            if (found < 0) break;
            cur = found;
            tok = strtok(NULL, "/");
        }
    }

    char rest[MAX_PATH_LEN];
    snprintf(rest, sizeof(rest), "%s", path + i);
    char *tok = strtok(rest, "/");
    while (tok) {
        if (strcmp(tok, ".") == 0) {
            tok = strtok(NULL, "/");
            continue;
        }
        if (strcmp(tok, "..") == 0) {
            if (st->nodes[cur].parent_id >= 0) {
                cur = st->nodes[cur].parent_id;
            }
            tok = strtok(NULL, "/");
            continue;
        }
        int found = -1;
        for (int n = 0; n < MAX_FS_NODES; n++) {
            if (st->nodes[n].used && st->nodes[n].parent_id == cur &&
                strcmp(st->nodes[n].name, tok) == 0) {
                found = n;
                break;
            }
        }
        if (found < 0) return -1;
        cur = found;
        tok = strtok(NULL, "/");
    }
    return cur;
}

static void build_full_path(const OsState *st, int node_idx, char *out, size_t cap) {
    if (node_idx <= 0) {
        snprintf(out, cap, "/");
        return;
    }
    char parts[32][MAX_NAME_LEN];
    int depth = 0;
    int cur = node_idx;
    while (cur > 0 && depth < 32) {
        snprintf(parts[depth++], MAX_NAME_LEN, "%s", st->nodes[cur].name);
        cur = st->nodes[cur].parent_id;
    }
    out[0] = '\0';
    for (int d = depth - 1; d >= 0; d--) {
        size_t l = strlen(out);
        snprintf(out + l, cap - l, "/%s", parts[d]);
    }
}

static int alloc_fs_node(OsState *st) {
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (!st->nodes[i].used) {
            memset(&st->nodes[i], 0, sizeof(FsNode));
            st->nodes[i].id = i;
            st->nodes[i].used = true;
            st->nodes[i].modified = time(NULL);
            return i;
        }
    }
    return -1;
}

static void cmd_users(const OsState *st) {
    tui_draw_separator(78);
    printf("| %-18s | %-14s | %-18s | %-16s |\n", "USUARIO", "ROL", "DIRECTORIO HOME", "ESTADO");
    tui_draw_separator(78);
    for (int i = 0; i < st->user_count; i++) {
        if (!st->users[i].active) continue;
        printf("| %-18s | %-14s | %-18s | %-16s |\n",
               st->users[i].username,
               st->users[i].role == ROLE_ADMIN ? "administrador" : "estandar",
               st->users[i].home,
               (i == st->current_user_idx) ? "ACTIVO" : "DISPONIBLE");
    }
    tui_draw_separator(78);
}

static void cmd_useradd(OsState *st, const char *name, const char *role_str) {
    if (!is_admin(st)) {
        tui_print_line("Error: Solo el usuario administrador puede crear usuarios.");
        return;
    }
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: useradd <nombre> [admin|user]");
        return;
    }
    for (int i = 0; i < st->user_count; i++) {
        if (st->users[i].active && strcmp(st->users[i].username, name) == 0) {
            tui_print_line("Error: El usuario ya existe.");
            return;
        }
    }
    if (st->user_count >= MAX_USERS) {
        tui_print_line("Error: Limite maximo de usuarios alcanzado.");
        return;
    }
    UserAccount *u = &st->users[st->user_count++];
    snprintf(u->username, MAX_NAME_LEN, "%s", name);
    snprintf(u->home, MAX_PATH_LEN, "/home/%s", name);
    u->role = (role_str && strcmp(role_str, "admin") == 0) ? ROLE_ADMIN : ROLE_USER;
    u->active = true;

    int home_parent = resolve_path(st, "/home");
    if (home_parent >= 0) {
        int nd = alloc_fs_node(st);
        if (nd >= 0) {
            st->nodes[nd].parent_id = home_parent;
            snprintf(st->nodes[nd].name, MAX_NAME_LEN, "%s", name);
            st->nodes[nd].type = NODE_DIR;
            snprintf(st->nodes[nd].owner, MAX_NAME_LEN, "%s", name);
            snprintf(st->nodes[nd].group, MAX_NAME_LEN, "users");
            st->nodes[nd].mode = 0755;
        }
    }
    os_state_save(st);
    printf("Usuario '%s' creado correctamente (%s).\n", name, u->role == ROLE_ADMIN ? "administrador" : "estandar");
}

static void cmd_userdel(OsState *st, const char *name) {
    if (!is_admin(st)) {
        tui_print_line("Error: Permiso denegado. Se requiere rol administrador.");
        return;
    }
    if (!name || strcmp(name, "administrador") == 0 || strcmp(name, "usuario") == 0) {
        tui_print_line("Error: No se puede eliminar un usuario base del sistema.");
        return;
    }
    for (int i = 0; i < st->user_count; i++) {
        if (st->users[i].active && strcmp(st->users[i].username, name) == 0) {
            if (i == st->current_user_idx) {
                tui_print_line("Error: No puede eliminar el usuario actualmente activo.");
                return;
            }
            st->users[i].active = false;
            os_state_save(st);
            printf("Usuario '%s' eliminado.\n", name);
            return;
        }
    }
    tui_print_line("Error: Usuario no encontrado.");
}

static void cmd_su(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: su <usuario>");
        return;
    }
    for (int i = 0; i < st->user_count; i++) {
        if (st->users[i].active && strcmp(st->users[i].username, name) == 0) {
            st->current_user_idx = i;
            snprintf(st->cwd, MAX_PATH_LEN, "%s", st->users[i].home);
            os_state_save(st);
            printf("Sesion cambiada a '%s' (ubicacion: %s).\n", st->users[i].username, st->cwd);
            return;
        }
    }
    tui_print_line("Error: El usuario especificado no existe.");
}

static void cmd_chmod(OsState *st, const char *octal_str, const char *target) {
    if (!octal_str || !target) {
        tui_print_line("Uso: chmod <octal 000-777> <archivo_o_directorio>");
        return;
    }
    int idx = resolve_path(st, target);
    if (idx < 0) {
        tui_print_line("Error: Recurso no encontrado en el sistema de archivos de MiOS.");
        return;
    }
    if (!is_admin(st) && strcmp(st->nodes[idx].owner, cur_user(st)->username) != 0) {
        tui_print_line("Error: Solo el propietario o administrador puede cambiar permisos.");
        return;
    }
    char *endp = NULL;
    long val = strtol(octal_str, &endp, 8);
    if (*endp != '\0' || val < 0 || val > 0777) {
        tui_print_line("Error: Modo octal invalido (use valores de 000 a 777).");
        return;
    }
    st->nodes[idx].mode = (uint16_t)val;
    st->nodes[idx].modified = time(NULL);
    os_state_save(st);
    char rwx[11];
    mode_to_rwx(st->nodes[idx].mode, rwx);
    printf("Permisos actualizados para '%s': %04o (%s) [modelo interno MiOS].\n",
           st->nodes[idx].name, st->nodes[idx].mode, rwx);
}

static void cmd_chown(OsState *st, const char *owner, const char *target) {
    if (!is_admin(st)) {
        tui_print_line("Error: Solo administrador puede cambiar el propietario.");
        return;
    }
    if (!owner || !target) {
        tui_print_line("Uso: chown <usuario> <archivo_o_directorio>");
        return;
    }
    bool user_ok = false;
    for (int i = 0; i < st->user_count; i++) {
        if (st->users[i].active && strcmp(st->users[i].username, owner) == 0) {
            user_ok = true;
            break;
        }
    }
    if (!user_ok) {
        tui_print_line("Error: El usuario propietario no existe.");
        return;
    }
    int idx = resolve_path(st, target);
    if (idx < 0) {
        tui_print_line("Error: Archivo o directorio no encontrado.");
        return;
    }
    snprintf(st->nodes[idx].owner, MAX_NAME_LEN, "%s", owner);
    st->nodes[idx].modified = time(NULL);
    os_state_save(st);
    printf("Propietario de '%s' actualizado a '%s' [modelo interno MiOS].\n", st->nodes[idx].name, owner);
}

static void cmd_permissions(const OsState *st, const char *target) {
    int idx = resolve_path(st, (target && target[0]) ? target : st->cwd);
    if (idx < 0) {
        tui_print_line("Error: Recurso no encontrado.");
        return;
    }
    const FsNode *n = &st->nodes[idx];
    char rwx[11];
    mode_to_rwx(n->mode, rwx);
    tui_draw_separator(78);
    printf("| PERMISOS INTERNOS DE MiOS (NO ALTERA PERMISOS REALES DEL HOST LINUX)      |\n");
    tui_draw_separator(78);
    printf("| Recurso:     %-61s |\n", n->name);
    printf("| Tipo:        %-61s |\n", n->type == NODE_DIR ? "Directorio" : "Archivo");
    printf("| Propietario: %-61s |\n", n->owner);
    printf("| Grupo:       %-61s |\n", n->group);
    printf("| Octal/RWX:   %04o  (%s)                                          |\n", n->mode, rwx);
    tui_draw_separator(78);
}

static void print_memory_table(void) {
    FILE *f = fopen("/proc/meminfo", "r");
    long mem_total_kb = 0, mem_free_kb = 0, mem_avail_kb = 0;
    char line[256];
    if (f) {
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "MemTotal:", 9) == 0) sscanf(line + 9, "%ld", &mem_total_kb);
            else if (strncmp(line, "MemFree:", 8) == 0) sscanf(line + 8, "%ld", &mem_free_kb);
            else if (strncmp(line, "MemAvailable:", 13) == 0) sscanf(line + 13, "%ld", &mem_avail_kb);
        }
        fclose(f);
    }
    long total_mb = mem_total_kb / 1024;
    long free_mb  = mem_free_kb / 1024;
    long avail_mb = mem_avail_kb / 1024;
    long used_kb  = (mem_total_kb > mem_avail_kb) ? (mem_total_kb - mem_avail_kb) : 0;
    long used_mb  = used_kb / 1024;
    double pct    = (mem_total_kb > 0) ? ((double)used_kb * 100.0 / (double)mem_total_kb) : 0.0;

    printf("+----------------------------------------------------------------------------+\n");
    printf("|                    ADMINISTRACION RAM (WSL /proc/meminfo)                  |\n");
    printf("+----------------------------------------------------------------------------+\n");
    printf("| Memoria total:       %6ld MB                                             |\n", total_mb);
    printf("| Memoria utilizada:   %6ld MB                                             |\n", used_mb);
    printf("| Memoria disponible:  %6ld MB                                             |\n", avail_mb);
    printf("| Memoria libre:       %6ld MB                                             |\n", free_mb);
    printf("| Uso de memoria:      %5.1f %%                                              |\n", pct);
    printf("+----------------------------------------------------------------------------+\n");
}

static void print_memory_map(void) {
    FILE *f = fopen("/proc/self/maps", "r");
    printf("+----------------------------------------------------------------------------+\n");
    printf("|                   MAPA DE MEMORIA DEL PROCESO ACTUAL (/proc/self/maps)     |\n");
    printf("+----------------------------------------------------------------------------+\n");
    if (!f) {
        tui_print_line("| No se pudo leer /proc/self/maps en este entorno.                          |");
        tui_draw_separator(78);
        return;
    }
    char line[256];
    int count = 0;
    while (fgets(line, sizeof(line), f) && count < 12) {
        size_t l = strlen(line);
        if (l > 0 && line[l - 1] == '\n') line[l - 1] = '\0';
        printf("| %-74.74s |\n", line);
        count++;
    }
    fclose(f);
    tui_draw_separator(78);
}

static void print_processes(void) {
    printf("+----------------------------------------------------------------------------+\n");
    printf("|               PROCESOS EN EJECUCION EN WSL (ps -eo pid,comm,rss)          |\n");
    printf("+----------------------------------------------------------------------------+\n");
    FILE *fp = popen("ps -eo pid,comm,rss --sort=-rss 2>/dev/null | head -n 15", "r");
    if (!fp) {
        tui_print_line("| Error al consultar procesos del entorno WSL.                                 |");
        tui_draw_separator(78);
        return;
    }
    char buf[256];
    while (fgets(buf, sizeof(buf), fp)) {
        size_t l = strlen(buf);
        if (l > 0 && buf[l - 1] == '\n') buf[l - 1] = '\0';
        printf("| %-74.74s |\n", buf);
    }
    pclose(fp);
    tui_draw_separator(78);
}

static void print_faults_table(const OsState *st) {
    tui_draw_separator(78);
    printf("| %-3s | %-15s | %-18s | %-17s | %-11s |\n",
           "#", "PROCESO", "DIRECCION/PAGINA", "TIPO DE FALLO", "ESTADO");
    tui_draw_separator(78);
    if (st->fault_count == 0) {
        printf("| %-74s |\n", "No hay fallos registrados actualmente.");
    } else {
        for (int i = 0; i < st->fault_count; i++) {
            const MemoryFault *mf = &st->faults[i];
            printf("| %-3d | %-15.15s | %-18.18s | %-17.17s | %-11.11s |\n",
                   mf->id, mf->process, mf->address, mf->fault_type, mf->status);
            printf("      Fecha/Hora: %s | Origen: %s\n",
                   mf->timestamp, mf->is_real_signal ? "Senal Real Linux" : "Registro Interno/Simulado");
        }
    }
    tui_draw_separator(78);
}

static void print_fault_info(const OsState *st) {
    tui_draw_separator(78);
    printf("| INFORMACION DE FALLOS DE MEMORIA (REAL vs SIMULADO)                        |\n");
    tui_draw_separator(78);
    printf("| Total registros almacenados: %-45d |\n", st->fault_count);
    printf("| - Senales reales (SIGSEGV/SIGBUS): capturadas si ocurren durante ejecucion. |\n");
    printf("| - Fallos de pagina de hardware (MMU): gestionados por el kernel de Linux/WSL|\n");
    printf("| - Eventos de prueba/simulados: registrados en bitacora interna persistente.  |\n");
    tui_draw_separator(78);
}

static void cmd_ls(const OsState *st, const char *arg) {
    int dir_idx = resolve_path(st, (arg && arg[0]) ? arg : st->cwd);
    if (dir_idx < 0) {
        tui_print_line("ls: No existe el archivo o directorio.");
        return;
    }
    if (st->nodes[dir_idx].type != NODE_DIR) {
        char rwx[11];
        mode_to_rwx(st->nodes[dir_idx].mode, rwx);
        printf("%s  %-12s  %6zu B  %s\n", rwx, st->nodes[dir_idx].owner,
               strlen(st->nodes[dir_idx].content), st->nodes[dir_idx].name);
        return;
    }
    if (!fs_has_perm(st, &st->nodes[dir_idx], 'r')) {
        tui_print_line("ls: Permiso denegado para leer este directorio.");
        return;
    }

    tui_draw_separator(78);
    printf("| %-11s | %-14s | %-6s | %-8s | %-25s |\n",
           "PERMISOS", "PROPIETARIO", "TIPO", "TAM(B)", "NOMBRE");
    tui_draw_separator(78);
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].parent_id == dir_idx) {
            char rwx[11];
            mode_to_rwx(st->nodes[i].mode, rwx);
            rwx[0] = (st->nodes[i].type == NODE_DIR) ? 'd' : '-';
            size_t sz = (st->nodes[i].type == NODE_FILE) ? strlen(st->nodes[i].content) : 0;
            printf("| %-11s | %-14.14s | %-6s | %-8zu | %-25.25s |\n",
                   rwx, st->nodes[i].owner,
                   st->nodes[i].type == NODE_DIR ? "DIR" : "ARCH",
                   sz, st->nodes[i].name);
        }
    }
    tui_draw_separator(78);
}

static void cmd_cd(OsState *st, const char *arg) {
    if (!arg || arg[0] == '\0') {
        snprintf(st->cwd, MAX_PATH_LEN, "%s", cur_user(st)->home);
        os_state_save(st);
        return;
    }
    int idx = resolve_path(st, arg);
    if (idx < 0 || st->nodes[idx].type != NODE_DIR) {
        tui_print_line("cd: No existe el directorio.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[idx], 'x')) {
        tui_print_line("cd: Permiso denegado para entrar al directorio.");
        return;
    }
    build_full_path(st, idx, st->cwd, sizeof(st->cwd));
    os_state_save(st);
}

static void cmd_mkdir(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: mkdir <nombre_directorio>");
        return;
    }
    int parent_idx = resolve_path(st, st->cwd);
    if (parent_idx < 0 || !fs_has_perm(st, &st->nodes[parent_idx], 'w')) {
        tui_print_line("mkdir: Permiso denegado para crear directorios aqui.");
        return;
    }
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].parent_id == parent_idx &&
            strcmp(st->nodes[i].name, name) == 0) {
            tui_print_line("mkdir: Ya existe un elemento con ese nombre.");
            return;
        }
    }
    int nd = alloc_fs_node(st);
    if (nd < 0) {
        tui_print_line("mkdir: Sin espacio en la tabla de nodos.");
        return;
    }
    st->nodes[nd].parent_id = parent_idx;
    snprintf(st->nodes[nd].name, MAX_NAME_LEN, "%s", name);
    st->nodes[nd].type = NODE_DIR;
    snprintf(st->nodes[nd].owner, MAX_NAME_LEN, "%s", cur_user(st)->username);
    snprintf(st->nodes[nd].group, MAX_NAME_LEN, "users");
    st->nodes[nd].mode = 0755;
    os_state_save(st);
    printf("Directorio '%s' creado en %s.\n", name, st->cwd);
}

static void cmd_touch(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: touch <nombre_archivo>");
        return;
    }
    int parent_idx = resolve_path(st, st->cwd);
    if (parent_idx < 0 || !fs_has_perm(st, &st->nodes[parent_idx], 'w')) {
        tui_print_line("touch: Permiso denegado.");
        return;
    }
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].parent_id == parent_idx &&
            strcmp(st->nodes[i].name, name) == 0) {
            st->nodes[i].modified = time(NULL);
            os_state_save(st);
            printf("Marca de tiempo actualizada para '%s'.\n", name);
            return;
        }
    }
    int nd = alloc_fs_node(st);
    if (nd < 0) {
        tui_print_line("touch: Sin espacio en la tabla de nodos.");
        return;
    }
    st->nodes[nd].parent_id = parent_idx;
    snprintf(st->nodes[nd].name, MAX_NAME_LEN, "%s", name);
    st->nodes[nd].type = NODE_FILE;
    snprintf(st->nodes[nd].owner, MAX_NAME_LEN, "%s", cur_user(st)->username);
    snprintf(st->nodes[nd].group, MAX_NAME_LEN, "users");
    st->nodes[nd].mode = 0644;
    st->nodes[nd].content[0] = '\0';
    os_state_save(st);
    printf("Archivo '%s' creado.\n", name);
}

static void cmd_cat(const OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: cat <archivo>");
        return;
    }
    int idx = resolve_path(st, name);
    if (idx < 0 || st->nodes[idx].type != NODE_FILE) {
        tui_print_line("cat: No existe el archivo.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[idx], 'r')) {
        tui_print_line("cat: Permiso de lectura denegado.");
        return;
    }
    printf("%s", st->nodes[idx].content);
    size_t l = strlen(st->nodes[idx].content);
    if (l == 0 || st->nodes[idx].content[l - 1] != '\n') putchar('\n');
}

static void cmd_nano_edit(OsState *st, const char *name, const char *inline_text) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: nano <archivo> [texto_opcional]");
        return;
    }
    int idx = resolve_path(st, name);
    if (idx < 0) {
        cmd_touch(st, name);
        idx = resolve_path(st, name);
    }
    if (idx < 0 || st->nodes[idx].type != NODE_FILE) {
        tui_print_line("nano: No se puede editar un directorio.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[idx], 'w')) {
        tui_print_line("nano: Permiso de escritura denegado.");
        return;
    }
    if (inline_text && inline_text[0] != '\0') {
        snprintf(st->nodes[idx].content, MAX_CONTENT_LEN, "%s\n", inline_text);
        st->nodes[idx].modified = time(NULL);
        os_state_save(st);
        printf("Archivo '%s' guardado.\n", name);
        return;
    }

    printf("--- Editor nano integrado de MiOS (%s) ---\n", name);
    printf("Contenido actual:\n%s\n", st->nodes[idx].content);
    char line[512];
    tui_read_line("Nueva linea (o '.' en linea sola para cancelar): ", line, sizeof(line), st, "SISTEMA DE ARCHIVOS");
    if (strcmp(line, ".") == 0) {
        tui_print_line("Edicion cancelada sin cambios.");
        return;
    }
    snprintf(st->nodes[idx].content, MAX_CONTENT_LEN, "%s\n", line);
    st->nodes[idx].modified = time(NULL);
    os_state_save(st);
    printf("Cambios guardados en '%s'.\n", name);
}

static void cmd_cp(OsState *st, const char *src, const char *dst) {
    if (!src || !dst) {
        tui_print_line("Uso: cp <origen> <destino>");
        return;
    }
    int s_idx = resolve_path(st, src);
    if (s_idx < 0 || st->nodes[s_idx].type != NODE_FILE) {
        tui_print_line("cp: Archivo de origen no encontrado.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[s_idx], 'r')) {
        tui_print_line("cp: Permiso de lectura denegado en origen.");
        return;
    }

    int d_idx = resolve_path(st, dst);
    int parent_idx = resolve_path(st, st->cwd);
    char new_name[MAX_NAME_LEN];
    snprintf(new_name, sizeof(new_name), "%s", dst);

    if (d_idx >= 0 && st->nodes[d_idx].type == NODE_DIR) {
        parent_idx = d_idx;
        snprintf(new_name, sizeof(new_name), "%s", st->nodes[s_idx].name);
    } else {
        const char *slash = strrchr(dst, '/');
        if (slash) {
            snprintf(new_name, sizeof(new_name), "%s", slash + 1);
            char parent_path[MAX_PATH_LEN];
            size_t plen = (size_t)(slash - dst);
            if (plen == 0) snprintf(parent_path, sizeof(parent_path), "/");
            else snprintf(parent_path, sizeof(parent_path), "%.*s", (int)plen, dst);
            int p = resolve_path(st, parent_path);
            if (p >= 0) parent_idx = p;
        }
    }

    if (!fs_has_perm(st, &st->nodes[parent_idx], 'w')) {
        tui_print_line("cp: Permiso de escritura denegado en destino.");
        return;
    }

    int nd = alloc_fs_node(st);
    if (nd < 0) {
        tui_print_line("cp: Sin espacio en tabla de nodos.");
        return;
    }
    st->nodes[nd] = st->nodes[s_idx];
    st->nodes[nd].id = nd;
    st->nodes[nd].parent_id = parent_idx;
    snprintf(st->nodes[nd].name, MAX_NAME_LEN, "%s", new_name);
    snprintf(st->nodes[nd].owner, MAX_NAME_LEN, "%s", cur_user(st)->username);
    st->nodes[nd].modified = time(NULL);
    os_state_save(st);
    printf("Copiado '%s' -> '%s'.\n", src, new_name);
}

static void cmd_mv(OsState *st, const char *src, const char *dst) {
    if (!src || !dst) {
        tui_print_line("Uso: mv <origen> <destino>");
        return;
    }
    int s_idx = resolve_path(st, src);
    if (s_idx < 0 || s_idx == 0) {
        tui_print_line("mv: Origen no encontrado.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[s_idx], 'w')) {
        tui_print_line("mv: Permiso denegado para mover/renombrar.");
        return;
    }

    int d_idx = resolve_path(st, dst);
    if (d_idx >= 0 && st->nodes[d_idx].type == NODE_DIR) {
        st->nodes[s_idx].parent_id = d_idx;
        st->nodes[s_idx].modified = time(NULL);
        os_state_save(st);
        printf("Movido '%s' al directorio '%s'.\n", src, st->nodes[d_idx].name);
        return;
    }

    const char *slash = strrchr(dst, '/');
    if (slash) {
        char base[MAX_NAME_LEN];
        snprintf(base, sizeof(base), "%s", slash + 1);
        char ppath[MAX_PATH_LEN];
        size_t plen = (size_t)(slash - dst);
        if (plen == 0) snprintf(ppath, sizeof(ppath), "/");
        else snprintf(ppath, sizeof(ppath), "%.*s", (int)plen, dst);
        int p = resolve_path(st, ppath);
        if (p < 0 || st->nodes[p].type != NODE_DIR) {
            tui_print_line("mv: Directorio destino invalido.");
            return;
        }
        st->nodes[s_idx].parent_id = p;
        snprintf(st->nodes[s_idx].name, MAX_NAME_LEN, "%s", base);
    } else {
        snprintf(st->nodes[s_idx].name, MAX_NAME_LEN, "%s", dst);
    }
    st->nodes[s_idx].modified = time(NULL);
    os_state_save(st);
    printf("Actualizado '%s' -> '%s'.\n", src, dst);
}

static void cmd_rm(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: rm <archivo>");
        return;
    }
    int idx = resolve_path(st, name);
    if (idx <= 0 || st->nodes[idx].type != NODE_FILE) {
        tui_print_line("rm: Archivo no encontrado o es un directorio (use rmdir).");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[idx], 'w')) {
        tui_print_line("rm: Permiso denegado.");
        return;
    }
    st->nodes[idx].used = false;
    os_state_save(st);
    printf("Archivo '%s' eliminado.\n", name);
}

static void cmd_rmdir(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: rmdir <directorio>");
        return;
    }
    int idx = resolve_path(st, name);
    if (idx <= 0 || st->nodes[idx].type != NODE_DIR) {
        tui_print_line("rmdir: Directorio no encontrado.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[idx], 'w')) {
        tui_print_line("rmdir: Permiso denegado.");
        return;
    }
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].parent_id == idx) {
            tui_print_line("rmdir: El directorio no esta vacio.");
            return;
        }
    }
    st->nodes[idx].used = false;
    os_state_save(st);
    printf("Directorio '%s' eliminado.\n", name);
}

static void find_rec(const OsState *st, int dir_idx, const char *pattern) {
    char pbuf[MAX_PATH_LEN];
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].parent_id == dir_idx) {
            build_full_path(st, i, pbuf, sizeof(pbuf));
            if (!pattern || pattern[0] == '\0' || strstr(st->nodes[i].name, pattern) != NULL) {
                printf("%s\n", pbuf);
            }
            if (st->nodes[i].type == NODE_DIR) {
                find_rec(st, i, pattern);
            }
        }
    }
}

static void cmd_find(const OsState *st, const char *pattern) {
    int start = resolve_path(st, st->cwd);
    if (start < 0) start = 0;
    find_rec(st, start, pattern);
}

static void tree_rec(const OsState *st, int dir_idx, int depth) {
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].parent_id == dir_idx) {
            for (int d = 0; d < depth; d++) printf("  ");
            printf("|-- %s%s\n", st->nodes[i].name, st->nodes[i].type == NODE_DIR ? "/" : "");
            if (st->nodes[i].type == NODE_DIR) {
                tree_rec(st, i, depth + 1);
            }
        }
    }
}

static void cmd_tree(const OsState *st, const char *arg) {
    int idx = resolve_path(st, (arg && arg[0]) ? arg : st->cwd);
    if (idx < 0) idx = 0;
    char full[MAX_PATH_LEN];
    build_full_path(st, idx, full, sizeof(full));
    printf("%s\n", full);
    tree_rec(st, idx, 0);
}

static bool is_safe_script_line(const char *line) {
    const char *blocked[] = {
        "rm -rf /", "mkfs", "dd if=", ":(){", "shutdown", "reboot", "sudo rm", NULL
    };
    for (int i = 0; blocked[i]; i++) {
        if (strstr(line, blocked[i]) != NULL) return false;
    }
    return true;
}

static void cmd_script_create(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: script <nombre_script.sh>");
        return;
    }
    cmd_touch(st, name);
    int idx = resolve_path(st, name);
    if (idx < 0 || !fs_has_perm(st, &st->nodes[idx], 'w')) {
        tui_print_line("script: No se puede escribir el script.");
        return;
    }
    char buf[MAX_CONTENT_LEN];
    buf[0] = '\0';
    printf("Ingrese lineas del script (termine con una linea que diga END):\n");
    while (1) {
        char line[256];
        tui_read_line("> ", line, sizeof(line), st, "EJECUCION DE SCRIPTS");
        if (strcmp(line, "END") == 0) break;
        if (!is_safe_script_line(line)) {
            printf("Linea bloqueada por politica de seguridad de MiOS: %s\n", line);
            continue;
        }
        size_t cur_l = strlen(buf);
        if (cur_l + strlen(line) + 2 < sizeof(buf)) {
            snprintf(buf + cur_l, sizeof(buf) - cur_l, "%s\n", line);
        }
    }
    snprintf(st->nodes[idx].content, MAX_CONTENT_LEN, "%s", buf);
    st->nodes[idx].mode = 0755;
    st->nodes[idx].modified = time(NULL);
    os_state_save(st);
    printf("Script '%s' guardado.\n", name);
}

static void cmd_scripts_list(const OsState *st) {
    int cwd_idx = resolve_path(st, st->cwd);
    tui_draw_separator(78);
    printf("| %-30s | %-12s | %-28s |\n", "SCRIPT", "PERMISOS", "UBICACION");
    tui_draw_separator(78);
    int found = 0;
    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used && st->nodes[i].type == NODE_FILE && st->nodes[i].parent_id == cwd_idx) {
            size_t nl = strlen(st->nodes[i].name);
            if ((nl > 3 && strcmp(st->nodes[i].name + nl - 3, ".sh") == 0) || (st->nodes[i].mode & 0111)) {
                char rwx[11];
                mode_to_rwx(st->nodes[i].mode, rwx);
                printf("| %-30s | %-12s | %-28s |\n", st->nodes[i].name, rwx, st->cwd);
                found++;
            }
        }
    }
    if (found == 0) {
        printf("| %-74s |\n", "No hay scripts en el directorio actual.");
    }
    tui_draw_separator(78);
}

static void cmd_run_script(OsState *st, const char *name) {
    if (!name || name[0] == '\0') {
        tui_print_line("Uso: run <script>");
        return;
    }
    int idx = resolve_path(st, name);
    if (idx < 0 || st->nodes[idx].type != NODE_FILE) {
        tui_print_line("run: Script no encontrado en el sistema de archivos de MiOS.");
        return;
    }
    if (!fs_has_perm(st, &st->nodes[idx], 'x') || !fs_has_perm(st, &st->nodes[idx], 'r')) {
        tui_print_line("run: Permiso de ejecucion/lectura denegado (verifique chmod +x).");
        return;
    }

    char copy[MAX_CONTENT_LEN];
    snprintf(copy, sizeof(copy), "%s", st->nodes[idx].content);
    char *line = strtok(copy, "\n");
    int line_no = 0;
    bool dummy_exit = false;

    printf("=== Ejecutando script '%s' ===\n", name);
    while (line) {
        line_no++;
        while (*line == ' ' || *line == '\t') line++;
        if (line[0] == '\0' || line[0] == '#') {
            line = strtok(NULL, "\n");
            continue;
        }
        if (!is_safe_script_line(line)) {
            printf("[Linea %d] Error de seguridad: comando no permitido.\n", line_no);
            os_record_fault(st, name, "script_sandbox", "Script Blocked", "Bloqueado", false);
            line = strtok(NULL, "\n");
            continue;
        }
        if (strncmp(line, "echo ", 5) == 0) {
            printf("%s\n", line + 5);
        } else {
            int rc = cmd_execute(st, line, &dummy_exit);
            if (rc != 0) {
                printf("[Linea %d] Error al ejecutar: %s\n", line_no, line);
            }
        }
        line = strtok(NULL, "\n");
    }
    printf("=== Fin de ejecucion de '%s' ===\n", name);
}

static void run_host_net_cmd(const char *shell_cmd, const char *title) {
    tui_draw_separator(78);
    printf("| %-74.74s |\n", title);
    tui_draw_separator(78);
    FILE *fp = popen(shell_cmd, "r");
    if (!fp) {
        tui_print_line("| No fue posible invocar la herramienta de red en WSL.                       |");
        tui_draw_separator(78);
        return;
    }
    char buf[256];
    bool any = false;
    while (fgets(buf, sizeof(buf), fp)) {
        any = true;
        size_t l = strlen(buf);
        if (l > 0 && buf[l - 1] == '\n') buf[l - 1] = '\0';
        printf("| %-74.74s |\n", buf);
    }
    if (!any) {
        printf("| %-74s |\n", "(Sin salida o herramienta no disponible en este contenedor WSL)");
    }
    pclose(fp);
    tui_draw_separator(78);
}

static void print_sysinfo(const OsState *st) {
    struct utsname u;
    uname(&u);
    tui_draw_separator(78);
    printf("| INFORMACION DEL SISTEMA (WSL LINUX + MiOS TUI)                              |\n");
    tui_draw_separator(78);
    printf("| SO Proyecto:  %-60s |\n", "MiOS (Entorno Interactivo WSL)");
    printf("| Kernel Host:  %-40.40s (%-16.16s) |\n", u.sysname, u.release);
    printf("| Arquitectura: %-60s |\n", u.machine);
    printf("| Hostname:     %-60s |\n", u.nodename);
    printf("| Usuario MiOS: %-60s |\n", cur_user(st)->username);
    printf("| Ubicacion:    %-60s |\n", st->cwd);
    tui_draw_separator(78);
}

void cmd_print_help(void) {
    tui_draw_separator(78);
    printf("| COMANDOS DISPONIBLES EN MiOS                                               |\n");
    tui_draw_separator(78);
    printf("| Basicos:   help, clear, whoami, pwd, date, history, exit                   |\n");
    printf("| Usuarios:  users, useradd, userdel, su, chmod, chown, permissions          |\n");
    printf("| Memoria:   memory, meminfo, free, memorymap, processes                   |\n");
    printf("| Fallos:    faults, faulttable, faultinfo, clearfaults                    |\n");
    printf("| Archivos:  ls, cd, mkdir, touch, cat, nano, cp, mv, rm, rmdir, find, tree  |\n");
    printf("| Scripts:   script, run, execute, scripts                                   |\n");
    printf("| Red:       network, ifconfig, ip, ping, hostname, netstat, nslookup      |\n");
    tui_draw_separator(78);
}

int cmd_execute(OsState *st, const char *cmdline, bool *should_exit) {
    if (!cmdline) return 0;
    while (*cmdline == ' ' || *cmdline == '\t') cmdline++;
    if (*cmdline == '\0') return 0;

    os_history_add(st, cmdline);

    char copy[MAX_PATH_LEN];
    snprintf(copy, sizeof(copy), "%s", cmdline);

    char *argv[16];
    int argc = 0;
    char *tok = strtok(copy, " \t");
    while (tok && argc < 16) {
        argv[argc++] = tok;
        tok = strtok(NULL, " \t");
    }
    if (argc == 0) return 0;

    const char *c = argv[0];

    if (strcmp(c, "help") == 0) { cmd_print_help(); return 0; }
    if (strcmp(c, "clear") == 0) { tui_clear_black(); return 0; }
    if (strcmp(c, "whoami") == 0) { printf("%s\n", cur_user(st)->username); return 0; }
    if (strcmp(c, "pwd") == 0) { printf("%s\n", st->cwd); return 0; }
    if (strcmp(c, "date") == 0) {
        char ns[32];
        os_now_str(ns, sizeof(ns));
        printf("%s\n", ns);
        return 0;
    }
    if (strcmp(c, "history") == 0) {
        for (int i = 0; i < st->history_count; i++) {
            printf("%3d  %s\n", i + 1, st->history[i]);
        }
        return 0;
    }
    if (strcmp(c, "exit") == 0) {
        *should_exit = true;
        return 0;
    }

    if (strcmp(c, "users") == 0) { cmd_users(st); return 0; }
    if (strcmp(c, "useradd") == 0) { cmd_useradd(st, argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : "user"); return 0; }
    if (strcmp(c, "userdel") == 0) { cmd_userdel(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "su") == 0) { cmd_su(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "chmod") == 0) { cmd_chmod(st, argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : NULL); return 0; }
    if (strcmp(c, "chown") == 0) { cmd_chown(st, argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : NULL); return 0; }
    if (strcmp(c, "permissions") == 0) { cmd_permissions(st, argc > 1 ? argv[1] : NULL); return 0; }

    if (strcmp(c, "memory") == 0 || strcmp(c, "meminfo") == 0 || strcmp(c, "free") == 0) {
        print_memory_table();
        return 0;
    }
    if (strcmp(c, "memorymap") == 0) { print_memory_map(); return 0; }
    if (strcmp(c, "processes") == 0) { print_processes(); return 0; }

    if (strcmp(c, "faults") == 0 || strcmp(c, "faulttable") == 0) { print_faults_table(st); return 0; }
    if (strcmp(c, "faultinfo") == 0) { print_fault_info(st); return 0; }
    if (strcmp(c, "clearfaults") == 0) {
        st->fault_count = 0;
        os_state_save(st);
        tui_print_line("Tabla de fallos limpiada.");
        return 0;
    }

    if (strcmp(c, "ls") == 0) { cmd_ls(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "cd") == 0) { cmd_cd(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "mkdir") == 0) { cmd_mkdir(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "touch") == 0) { cmd_touch(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "cat") == 0) { cmd_cat(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "nano") == 0) {
        const char *rest_text = strstr(cmdline, argc > 2 ? argv[2] : "");
        cmd_nano_edit(st, argc > 1 ? argv[1] : NULL, (argc > 2 && rest_text) ? rest_text : NULL);
        return 0;
    }
    if (strcmp(c, "cp") == 0) { cmd_cp(st, argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : NULL); return 0; }
    if (strcmp(c, "mv") == 0) { cmd_mv(st, argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : NULL); return 0; }
    if (strcmp(c, "rm") == 0) { cmd_rm(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "rmdir") == 0) { cmd_rmdir(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "find") == 0) { cmd_find(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "tree") == 0) { cmd_tree(st, argc > 1 ? argv[1] : NULL); return 0; }

    if (strcmp(c, "script") == 0) { cmd_script_create(st, argc > 1 ? argv[1] : NULL); return 0; }
    if (strcmp(c, "scripts") == 0) { cmd_scripts_list(st); return 0; }
    if (strcmp(c, "run") == 0 || strcmp(c, "execute") == 0) { cmd_run_script(st, argc > 1 ? argv[1] : NULL); return 0; }

    if (strcmp(c, "network") == 0) {
        run_host_net_cmd("ip -br addr 2>/dev/null || hostname -I; cat /etc/resolv.conf 2>/dev/null | head -n 5",
                         "ESTADO DE RED Y DNS (WSL)");
        return 0;
    }
    if (strcmp(c, "ifconfig") == 0) {
        run_host_net_cmd("ifconfig 2>/dev/null || ip addr show 2>/dev/null", "INTERFACES DE RED");
        return 0;
    }
    if (strcmp(c, "ip") == 0) {
        run_host_net_cmd("ip addr show 2>/dev/null; echo '--- RUTA ---'; ip route show 2>/dev/null",
                         "DIRECCIONES IP Y PUERTA DE ENLACE");
        return 0;
    }
    if (strcmp(c, "ping") == 0) {
        const char *host = (argc > 1) ? argv[1] : "127.0.0.1";
        char cmd_buf[256];
        snprintf(cmd_buf, sizeof(cmd_buf), "ping -c 2 -W 2 %s 2>&1", host);
        run_host_net_cmd(cmd_buf, "PRUEBA DE CONECTIVIDAD (PING)");
        return 0;
    }
    if (strcmp(c, "hostname") == 0) {
        run_host_net_cmd("hostname; hostname -I 2>/dev/null", "NOMBRE DE HOST E IP");
        return 0;
    }
    if (strcmp(c, "netstat") == 0) {
        run_host_net_cmd("ss -tuln 2>/dev/null || netstat -tuln 2>/dev/null", "PUERTOS Y CONEXIONES");
        return 0;
    }
    if (strcmp(c, "nslookup") == 0) {
        const char *dom = (argc > 1) ? argv[1] : "localhost";
        char cmd_buf[256];
        snprintf(cmd_buf, sizeof(cmd_buf), "nslookup %s 2>/dev/null || getent hosts %s 2>/dev/null", dom, dom);
        run_host_net_cmd(cmd_buf, "CONSULTA DNS");
        return 0;
    }

    printf("Comando no reconocido: '%s'. Escriba 'help' para ver la lista de comandos.\n", c);
    return 1;
}

int module_shell_run(OsState *st) {
    bool should_exit = false;
    char line[MAX_PATH_LEN];
    char prompt[MAX_PATH_LEN + 96];

    snprintf(st->state_msg, sizeof(st->state_msg), "Terminal interactiva activa");
    tui_clear_black();
    tui_print_banner_header(st, "TERMINAL DE COMANDOS");
    tui_print_line("Escriba 'help' para ver comandos o 'exit' para volver al menu.");

    while (!should_exit) {
        snprintf(prompt, sizeof(prompt), "\n%s@mios:%s$ ", cur_user(st)->username, st->cwd);
        tui_read_line(prompt, line, sizeof(line), st, "TERMINAL DE COMANDOS");
        cmd_execute(st, line, &should_exit);
    }
    return 0;
}

int module_users_menu(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Administracion de usuarios y permisos");
    tui_clear_black();
    tui_print_banner_header(st, "USUARIOS Y PERMISOS");
    cmd_users(st);
    cmd_permissions(st, NULL);
    tui_print_line("\nComandos disponibles en terminal: users, useradd, userdel, su, chmod, chown, permissions");
    tui_print_line("Presione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
    return 0;
}

int module_memory_menu(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Consultando memoria y procesos WSL");
    tui_clear_black();
    tui_print_banner_header(st, "ADMINISTRACION DE MEMORIA RAM");
    print_memory_table();
    print_memory_map();
    print_processes();
    tui_print_line("\nPresione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
    return 0;
}

int module_faults_menu(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Consultando tabla de fallos de memoria");
    tui_clear_black();
    tui_print_banner_header(st, "TABLA DE FALLOS DE MEMORIA");
    print_faults_table(st);
    print_fault_info(st);
    tui_print_line("\nPresione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
    return 0;
}

int module_fs_menu(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Explorador y sistema de archivos persistente");
    tui_clear_black();
    tui_print_banner_header(st, "SISTEMA DE ARCHIVOS");
    cmd_ls(st, NULL);
    printf("\n");
    cmd_tree(st, NULL);
    tui_print_line("\nPresione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
    return 0;
}

int module_scripts_menu(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Modulo de scripts controlados");
    tui_clear_black();
    tui_print_banner_header(st, "EJECUCION DE SCRIPTS");
    cmd_scripts_list(st);
    tui_print_line("\nUse 'script <nombre.sh>' y 'run <nombre.sh>' desde la Terminal de comandos.");
    tui_print_line("Presione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
    return 0;
}

int module_network_menu(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Consultando red de WSL");
    tui_clear_black();
    tui_print_banner_header(st, "ADMINISTRACION DE RED");
    run_host_net_cmd("ip -br addr 2>/dev/null || hostname -I", "INTERFACES Y DIRECCIONES IP");
    run_host_net_cmd("cat /etc/resolv.conf 2>/dev/null | head -n 5", "CONFIGURACION DNS");
    tui_print_line("\nPresione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
    return 0;
}

void module_sysinfo_view(OsState *st) {
    snprintf(st->state_msg, sizeof(st->state_msg), "Informacion general del sistema");
    tui_clear_black();
    tui_print_banner_header(st, "INFORMACION DEL SISTEMA");
    print_sysinfo(st);
    tui_print_line("\nPresione Backspace o Enter para regresar al menu principal...");
    tui_read_key();
}
