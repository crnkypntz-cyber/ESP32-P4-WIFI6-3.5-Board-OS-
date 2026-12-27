// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OS_SSH_DISCONNECTED = 0,
    OS_SSH_CONNECTING,
    OS_SSH_CONNECTED,
    OS_SSH_ERROR,
} os_ssh_state_t;

typedef struct {
    char host[64];
    uint16_t port;
    char user[32];
} os_ssh_profile_t;

esp_err_t os_ssh_init(void);
os_ssh_state_t os_ssh_get_state(void);
size_t os_ssh_term_write(const char *data, size_t len);
size_t os_ssh_term_read(char *out, size_t max_len);
void os_ssh_term_clear(void);

#ifdef __cplusplus
}
#endif
