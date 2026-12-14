#ifndef MIOS_VFS_H
#define MIOS_VFS_H

#include <stdint.h>

#define VFS_MAX_NAME   64
#define VFS_MAX_PATH   256
#define VFS_MAX_DATA   4096
#define VFS_MAX_NODES  128

typedef enum {
    NODE_FILE = 1,
    NODE_DIR  = 2
} vfs_type_t;

typedef struct vfs_node {
    uint32_t id;
    char name[VFS_MAX_NAME];
    vfs_type_t type;
    uint32_t parent_id;
    uint8_t owner_uid;
    uint8_t is_protected;
    uint32_t pw_hash;
    uint32_t size;
    uint8_t data[VFS_MAX_DATA];
    uint8_t used;
} vfs_node_t;

int  vfs_init(void);
int  vfs_resolve_path(const char *cwd, const char *input, char *out_canon);
int  vfs_create_file(const char *canon_path, uint8_t uid, char *out_full_path);
int  vfs_mkdir(const char *canon_path, uint8_t uid, char *out_full_path);
int  vfs_ls(const char *canon_path);
int  vfs_remove_dir(const char *canon_path, const char *cwd, int recursive, int force, uint8_t uid);
int  vfs_copy(const char *src_canon, const char *dst_canon, uint8_t uid);
int  vfs_move(const char *src_canon, const char *dst_canon, uint8_t uid);
int  vfs_set_file_password(const char *canon_path, const char *old_pw, const char *new_pw, uint8_t uid);
int  vfs_check_file_access(const char *canon_path, const char *pw_attempt);
int  vfs_read_file(const char *canon_path, uint8_t *buf, uint32_t max_len, uint32_t *out_len);
int  vfs_write_file(const char *canon_path, const uint8_t *data, uint32_t len, int append);
int  vfs_sync_to_disk(void);
int vfs_is_dir(const char *ruta);
int vfs_exists(const char *ruta);

int vfs_remove_file(const char *canon_path, uint8_t uid);

#endif
