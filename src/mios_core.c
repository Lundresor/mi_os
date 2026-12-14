#define _POSIX_C_SOURCE 200809L
#include "mios_tui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

static const char *STATE_FILE = ".mios_state.dat";
static const char *PERSIST_DIR = "mios_fs_data";

void os_now_str(char *out, size_t cap) {
    time_t t = time(NULL);
    struct tm *tm_info = localtime(&t);
    if (tm_info) {
        strftime(out, cap, "%Y-%m-%d %H:%M:%S", tm_info);
    } else {
        snprintf(out, cap, "1970-01-01 00:00:00");
    }
}

static int alloc_node(OsState *st) {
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

static void sync_node_to_host(const OsState *st, int idx) {
    if (idx < 0 || idx >= MAX_FS_NODES || !st->nodes[idx].used) return;
    mkdir(PERSIST_DIR, 0755);

    char parts[32][MAX_NAME_LEN];
    int depth = 0;
    int cur = idx;
    while (cur != -1 && depth < 32) {
        if (strcmp(st->nodes[cur].name, "/") != 0) {
            snprintf(parts[depth++], MAX_NAME_LEN, "%s", st->nodes[cur].name);
        }
        cur = st->nodes[cur].parent_id;
    }

    char host_path[512];
    snprintf(host_path, sizeof(host_path), "%s", PERSIST_DIR);
    for (int d = depth - 1; d >= 0; d--) {
        size_t cur_len = strlen(host_path);
        snprintf(host_path + cur_len, sizeof(host_path) - cur_len, "/%s", parts[d]);
    }

    if (st->nodes[idx].type == NODE_DIR) {
        mkdir(host_path, 0755);
    } else {
        FILE *f = fopen(host_path, "wb");
        if (f) {
            fwrite(st->nodes[idx].content, 1, strlen(st->nodes[idx].content), f);
            fclose(f);
        }
    }
}

void os_state_init(OsState *st) {
    memset(st, 0, sizeof(OsState));

    snprintf(st->users[0].username, MAX_NAME_LEN, "administrador");
    snprintf(st->users[0].home, MAX_PATH_LEN, "/root");
    st->users[0].role = ROLE_ADMIN;
    st->users[0].active = true;

    snprintf(st->users[1].username, MAX_NAME_LEN, "usuario");
    snprintf(st->users[1].home, MAX_PATH_LEN, "/home/usuario");
    st->users[1].role = ROLE_USER;
    st->users[1].active = true;

    st->user_count = 2;
    st->current_user_idx = 0;
    snprintf(st->cwd, MAX_PATH_LEN, "/home/usuario");
    snprintf(st->state_msg, sizeof(st->state_msg), "Listo");

    int root = alloc_node(st);
    st->nodes[root].parent_id = -1;
    snprintf(st->nodes[root].name, MAX_NAME_LEN, "/");
    st->nodes[root].type = NODE_DIR;
    snprintf(st->nodes[root].owner, MAX_NAME_LEN, "administrador");
    snprintf(st->nodes[root].group, MAX_NAME_LEN, "wheel");
    st->nodes[root].mode = 0755;

    int home_dir = alloc_node(st);
    st->nodes[home_dir].parent_id = root;
    snprintf(st->nodes[home_dir].name, MAX_NAME_LEN, "home");
    st->nodes[home_dir].type = NODE_DIR;
    snprintf(st->nodes[home_dir].owner, MAX_NAME_LEN, "administrador");
    snprintf(st->nodes[home_dir].group, MAX_NAME_LEN, "users");
    st->nodes[home_dir].mode = 0755;

    int u_dir = alloc_node(st);
    st->nodes[u_dir].parent_id = home_dir;
    snprintf(st->nodes[u_dir].name, MAX_NAME_LEN, "usuario");
    st->nodes[u_dir].type = NODE_DIR;
    snprintf(st->nodes[u_dir].owner, MAX_NAME_LEN, "usuario");
    snprintf(st->nodes[u_dir].group, MAX_NAME_LEN, "users");
    st->nodes[u_dir].mode = 0755;

    int r_dir = alloc_node(st);
    st->nodes[r_dir].parent_id = root;
    snprintf(st->nodes[r_dir].name, MAX_NAME_LEN, "root");
    st->nodes[r_dir].type = NODE_DIR;
    snprintf(st->nodes[r_dir].owner, MAX_NAME_LEN, "administrador");
    snprintf(st->nodes[r_dir].group, MAX_NAME_LEN, "wheel");
    st->nodes[r_dir].mode = 0700;

    int n1 = alloc_node(st);
    st->nodes[n1].parent_id = u_dir;
    snprintf(st->nodes[n1].name, MAX_NAME_LEN, "notas.txt");
    st->nodes[n1].type = NODE_FILE;
    snprintf(st->nodes[n1].owner, MAX_NAME_LEN, "usuario");
    snprintf(st->nodes[n1].group, MAX_NAME_LEN, "users");
    st->nodes[n1].mode = 0644;
    snprintf(st->nodes[n1].content, MAX_CONTENT_LEN, "Aprender sistemas operativos es genial.\n");

    int n2 = alloc_node(st);
    st->nodes[n2].parent_id = u_dir;
    snprintf(st->nodes[n2].name, MAX_NAME_LEN, "hola.txt");
    st->nodes[n2].type = NODE_FILE;
    snprintf(st->nodes[n2].owner, MAX_NAME_LEN, "usuario");
    snprintf(st->nodes[n2].group, MAX_NAME_LEN, "users");
    st->nodes[n2].mode = 0644;
    snprintf(st->nodes[n2].content, MAX_CONTENT_LEN, "vacio\n");

    os_record_fault(st, "mios_kernel_sim", "0x00000000004012A0", "Page Fault (Simulado)", "Registrado", false);
}

void os_state_save(const OsState *st) {
    FILE *f = fopen(STATE_FILE, "wb");
    if (!f) return;
    fwrite(st, sizeof(OsState), 1, f);
    fclose(f);

    for (int i = 0; i < MAX_FS_NODES; i++) {
        if (st->nodes[i].used) {
            sync_node_to_host(st, i);
        }
    }
}

void os_state_load(OsState *st) {
    os_state_init(st);
    FILE *f = fopen(STATE_FILE, "rb");
    if (!f) {
        os_state_save(st);
        return;
    }
    OsState loaded;
    size_t r = fread(&loaded, sizeof(OsState), 1, f);
    fclose(f);
    if (r == 1 && loaded.user_count > 0 && loaded.user_count <= MAX_USERS) {
        *st = loaded;
        if (st->current_user_idx < 0 || st->current_user_idx >= st->user_count) {
            st->current_user_idx = 0;
        }
    }
}

void os_record_fault(OsState *st, const char *proc, const char *addr, const char *ftype, const char *status, bool real_sig) {
    int idx;
    if (st->fault_count < MAX_FAULTS) {
        idx = st->fault_count++;
    } else {
        memmove(&st->faults[0], &st->faults[1], sizeof(MemoryFault) * (MAX_FAULTS - 1));
        idx = MAX_FAULTS - 1;
    }
    MemoryFault *mf = &st->faults[idx];
    mf->id = idx + 1;
    snprintf(mf->process, sizeof(mf->process), "%s", proc ? proc : "unknown");
    snprintf(mf->address, sizeof(mf->address), "%s", addr ? addr : "N/A");
    snprintf(mf->fault_type, sizeof(mf->fault_type), "%s", ftype ? ftype : "Error");
    os_now_str(mf->timestamp, sizeof(mf->timestamp));
    snprintf(mf->status, sizeof(mf->status), "%s", status ? status : "Registrado");
    mf->is_real_signal = real_sig;
}

void os_history_add(OsState *st, const char *cmd) {
    if (!cmd || cmd[0] == '\0') return;
    if (st->history_count < MAX_HISTORY) {
        snprintf(st->history[st->history_count++], MAX_PATH_LEN, "%s", cmd);
    } else {
        memmove(st->history[0], st->history[1], sizeof(st->history[0]) * (MAX_HISTORY - 1));
        snprintf(st->history[MAX_HISTORY - 1], MAX_PATH_LEN, "%s", cmd);
    }
}
