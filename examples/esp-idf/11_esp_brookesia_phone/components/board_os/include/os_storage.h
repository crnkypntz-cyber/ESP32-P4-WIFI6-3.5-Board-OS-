// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*os_storage_dir_cb_t)(const char *name, bool is_dir, size_t size, void *user_ctx);

esp_err_t os_storage_mount(void);
esp_err_t os_storage_unmount(void);
bool os_storage_is_mounted(void);
esp_err_t os_storage_ensure_dirs(void);
esp_err_t os_storage_list_dir(const char *path, os_storage_dir_cb_t cb, void *user_ctx);

#ifdef __cplusplus
}
#endif
