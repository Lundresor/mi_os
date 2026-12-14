#ifndef MIOS_VFS_H
#define MIOS_VFS_H

#include <stdint.h>

#define VFS_MAX_NAME   64
#define VFS_MAX_PATH   256
#define VFS_MAX_DATA   (8u*1024u*1024u)
/* Disk format capacity stays fixed; the RAM budget depends on build profile. */
#define VFS_DISK_POOL_CAP (16u*1024u*1024u)
#ifndef MIOS_RAM_PROFILE
#define MIOS_RAM_PROFILE 16
#endif
#if MIOS_RAM_PROFILE == 16
#define VFS_POOL_CAP (8u*1024u*1024u)
#define MIOS_HTTP_BODY_CAP (2u*1024u*1024u)
#elif MIOS_RAM_PROFILE == 32
#define VFS_POOL_CAP VFS_DISK_POOL_CAP
#define MIOS_HTTP_BODY_CAP VFS_MAX_DATA
#else
#error Perfil RAM invalido (16 o 32)
#endif
#define VFS_TEXT_CAP   65536u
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
    uint16_t mode_tag; /* previously alignment padding */
    uint32_t pw_hash;
    uint32_t size;
    uint8_t *data;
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

int vfs_copy_tree(const char *, const char *, uint8_t);
int vfs_report(const char *, int, const char *);
void vfs_actor(uint8_t uid);
int vfs_access_dir(const char *path);
int vfs_read_view(const char *, const uint8_t **, uint32_t *);
void vfs_restore_reset(void);
int vfs_restore_reserve(unsigned, uint32_t, uint8_t **);
int vfs_restore_data(unsigned, const uint8_t *, uint32_t);
int vfs_can_edit(const char *path);
int vfs_chmod(const char *path, unsigned mode);
int vfs_chown(const char *path, uint8_t uid);
int vfs_long(const char *path);
int vfs_uid_used(uint8_t uid);
typedef struct { char name[VFS_MAX_NAME]; unsigned dir, uid, mode; } vfs_entry_t;
int vfs_entries(const char *, vfs_entry_t *);
#endif
