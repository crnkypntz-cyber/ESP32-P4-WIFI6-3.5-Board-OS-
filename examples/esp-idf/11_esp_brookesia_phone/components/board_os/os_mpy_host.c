// SPDX-License-Identifier: Apache-2.0
#include "os_mpy_host.h"
#include "os_config.h"
#include "os_storage.h"
#include "esp_log.h"

#include <string.h>

static const char *TAG = "os_mpy_host";

typedef struct {
    os_mpy_app_info_t *apps;
    size_t max_apps;
    size_t count;
} scan_ctx_t;

static bool ends_with(const char *s, const char *suffix)
{
    size_t slen = strlen(s);
    size_t xlen = strlen(suffix);
    return (slen >= xlen) && (strcmp(s + slen - xlen, suffix) == 0);
}

static void on_app_entry(const char *name, bool is_dir, size_t size, void *user_ctx)
{
    scan_ctx_t *ctx = (scan_ctx_t *)user_ctx;
    if (is_dir || !ctx || ctx->count >= ctx->max_apps) {
        return;
    }
    bool is_mpy = ends_with(name, ".mpy");
    bool is_py = ends_with(name, ".py");
    if (!is_mpy && !is_py) {
        return;
    }

    os_mpy_app_info_t *dst = &ctx->apps[ctx->count++];
    strncpy(dst->name, name, sizeof(dst->name) - 1);
    dst->name[sizeof(dst->name) - 1] = '\0';
    dst->file_size = size;
    dst->is_bytecode = is_mpy;
}

esp_err_t os_mpy_host_init(void)
{
    ESP_LOGI(TAG, "MicroPython app host ready (dir=%s, arena cap=%u KiB)",
             OS_SD_APPS_DIR,
             (unsigned)(OS_MPY_HEAP_BUDGET_BYTES / 1024U));
    return ESP_OK;
}

size_t os_mpy_host_scan_apps(os_mpy_app_info_t *out_apps, size_t max_apps)
{
    if (!out_apps || max_apps == 0 || !os_storage_is_mounted()) {
        return 0;
    }
    scan_ctx_t ctx = {
        .apps = out_apps,
        .max_apps = max_apps,
        .count = 0,
    };
    if (os_storage_list_dir(OS_SD_APPS_DIR, on_app_entry, &ctx) != ESP_OK) {
        return 0;
    }
    return ctx.count;
}

size_t os_mpy_host_get_heap_budget(void)
{
    return OS_MPY_HEAP_BUDGET_BYTES;
}
