#ifndef MIOS_AUTH_H
#define MIOS_AUTH_H

#include <stdint.h>

typedef enum {
    ROLE_GUEST = 0,
    ROLE_ADMIN = 1
} user_role_t;

typedef struct {
    const char *username;
    const char *password;
    uint8_t uid;
    user_role_t role;
} user_account_t;

int auth_login_prompt(user_account_t *active_user);
int auth_can_write(const user_account_t *u, const char *canon_path);
int auth_can_delete(const user_account_t *u, const char *canon_path);
int auth_can_admin(const user_account_t *u);

#endif
