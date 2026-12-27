// SPDX-License-Identifier: Apache-2.0
#include "os_storage.h"
#include "os_config.h"
#include "lcd35.h"
#include "esp_log.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>

static const char *TAG = "os_storage";
static bool s_mounted = false;

static esp_err_t ensure_dir(const char *path)
{
    struct stat st = {0};
    if (stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode) ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        ESP_LOGW(TAG, "mkdir(%s) failed: errno=%d", path, errno);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t os_storage_mount(void)
{
    if (s_mounted) {
        return ESP_OK;
    }
    esp_err_t err = lcd35_mount();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "MicroSD not mounted (%s) - continuing without SD", esp_err_to_name(err));
        return err;
    }
    s_mounted = true;
    ESP_LOGI(TAG, "MicroSD mounted at %s", OS_SD_MOUNT_POINT);
    return os_storage_ensure_dirs();
}

esp_err_t os_storage_unmount(void)
{
    if (!s_mounted) {
        return ESP_OK;
    }
    esp_err_t err = lcd35_unmount();
    if (err == ESP_OK) {
        s_mounted = false;
        ESP_LOGI(TAG, "MicroSD unmounted");
    }
    return err;
}

bool os_storage_is_mounted(void)
{
    return s_mounted;
}

esp_err_t os_storage_ensure_dirs(void)
{
    if (!s_mounted) {
        return ESP_ERR_INVALID_STATE;
    }
    const char *dirs[] = {
        OS_SD_APPS_DIR,
        OS_SD_DCIM_DIR,
        OS_SD_SSH_DIR,
        OS_SD_CONFIG_DIR,
    };
    esp_err_t last_err = ESP_OK;
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        esp_err_t err = ensure_dir(dirs[i]);
        if (err != ESP_OK) {
            last_err = err;
        }
    }
    return last_err;
}

esp_err_t os_storage_list_dir(const char *path, os_storage_dir_cb_t cb, void *user_ctx)
{
    if (!s_mounted) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!path || !cb) {
        return ESP_ERR_INVALID_ARG;
    }

    DIR *dir = opendir(path);
    if (!dir) {
        ESP_LOGW(TAG, "opendir(%s) failed: errno=%d", path, errno);
        return ESP_ERR_NOT_FOUND;
    }

    struct dirent *entry;
    char full_path[256];
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.' &&
            (entry->d_name[1] == '\0' || (entry->d_name[1] == '.' && entry->d_name[2] == '\0'))) {
            continue;
        }
        int n = snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);
        bool is_dir = (entry->d_type == DT_DIR);
        size_t size = 0;
        if (n > 0 && (size_t)n < sizeof(full_path)) {
            struct stat st;
            if (stat(full_path, &st) == 0) {
                is_dir = S_ISDIR(st.st_mode);
                size = is_dir ? 0 : (size_t)st.st_size;
            }
        }
        cb(entry->d_name, is_dir, size, user_ctx);
    }

    closedir(dir);
    return ESP_OK;
}
