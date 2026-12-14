#ifndef MIOS_TUI_H
#define MIOS_TUI_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <time.h>

#define MAX_USERS 16
#define MAX_FS_NODES 128
#define MAX_FAULTS 64
#define MAX_HISTORY 64
#define MAX_SCRIPTS 32
#define MAX_PATH_LEN 256
#define MAX_NAME_LEN 64
#define MAX_CONTENT_LEN 4096

#define KEY_UP     1001
#define KEY_DOWN   1002
#define KEY_LEFT   1003
#define KEY_RIGHT  1004
#define KEY_ENTER  1005
#define KEY_BACKSP 1006

typedef enum {
    ROLE_ADMIN = 0,
    ROLE_USER  = 1
} UserRole;

typedef struct {
    char username[MAX_NAME_LEN];
    char home[MAX_PATH_LEN];
    UserRole role;
    bool active;
} UserAccount;

typedef enum {
    NODE_FILE = 0,
    NODE_DIR  = 1
} NodeType;

typedef struct {
    int id;
    int parent_id;
    char name[MAX_NAME_LEN];
    NodeType type;
    char owner[MAX_NAME_LEN];
    char group[MAX_NAME_LEN];
    uint16_t mode;
    char content[MAX_CONTENT_LEN];
    time_t modified;
    bool used;
} FsNode;

typedef struct {
    int id;
    char process[MAX_NAME_LEN];
    char address[64];
    char fault_type[64];
    char timestamp[32];
    char status[32];
    bool is_real_signal;
} MemoryFault;

typedef struct {
    UserAccount users[MAX_USERS];
    int user_count;
    int current_user_idx;
    char cwd[MAX_PATH_LEN];
    FsNode nodes[MAX_FS_NODES];
    int node_count;
    MemoryFault faults[MAX_FAULTS];
    int fault_count;
    char history[MAX_HISTORY][MAX_PATH_LEN];
    int history_count;
    char state_msg[128];
} OsState;

void tui_init(void);
void tui_shutdown(void);
void tui_clear_black(void);
void tui_print_line(const char *s);
void tui_print_banner_header(const OsState *st, const char *module_name);
void tui_draw_separator(int width);
int  tui_read_key(void);
void tui_read_line(const char *prompt, char *buf, size_t cap, OsState *st, const char *module_name);

void boot_screen_run(OsState *st);

void os_state_init(OsState *st);
void os_state_load(OsState *st);
void os_state_save(const OsState *st);
void os_record_fault(OsState *st, const char *proc, const char *addr, const char *ftype, const char *status, bool real_sig);
void os_history_add(OsState *st, const char *cmd);
void os_now_str(char *out, size_t cap);

int  module_users_menu(OsState *st);
int  module_memory_menu(OsState *st);
int  module_faults_menu(OsState *st);
int  module_fs_menu(OsState *st);
int  module_scripts_menu(OsState *st);
int  module_network_menu(OsState *st);
void module_sysinfo_view(OsState *st);
int  module_shell_run(OsState *st);

int  cmd_execute(OsState *st, const char *cmdline, bool *should_exit);
void cmd_print_help(void);

#endif
