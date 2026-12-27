// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OS_MPY_MAX_APPS     16
#define OS_MPY_NAME_LEN     64

typedef struct {
    char name[OS_MPY_NAME_LEN];
    size_t file_size;
    bool is_bytecode; // .mpy vs .py
} os_mpy_app_info_t;

esp_err_t os_mpy_host_init(void);
size_t os_mpy_host_scan_apps(os_mpy_app_info_t *out_apps, size_t max_apps);
size_t os_mpy_host_get_heap_budget(void);

#ifdef __cplusplus
}
#endif
