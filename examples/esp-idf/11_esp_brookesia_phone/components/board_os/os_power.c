// SPDX-License-Identifier: Apache-2.0
#include "os_power.h"
#include "os_config.h"
#include "lcd35.h"
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "os_power";
static os_power_profile_t s_profile = OS_POWER_PROFILE_BALANCED;
static int64_t s_last_activity_us = 0;
static bool s_screen_on = true;

esp_err_t os_power_init(void)
{
    uint16_t rev_full = 0;
    uint8_t major = 0;
    uint8_t minor = 0;
    os_hw_get_revision_info(&rev_full, &major, &minor);

    s_profile = OS_POWER_PROFILE_BALANCED;
    s_last_activity_us = esp_timer_get_time();
    s_screen_on = true;
    ESP_LOGI(TAG, "Power manager initialized (silicon=v%u.%u [%s], profile=BALANCED, PSRAM budget=%u KiB)",
             (unsigned)major, (unsigned)minor, os_hw_get_revision_profile(),
             (unsigned)(OS_PSRAM_BUDGET_BYTES / 1024U));
    return ESP_OK;
}

esp_err_t os_power_set_profile(os_power_profile_t profile)
{
    if (profile == s_profile) {
        return ESP_OK;
    }
    s_profile = profile;
    const char *name = (profile == OS_POWER_PROFILE_PERF) ? "PERF" :
                       (profile == OS_POWER_PROFILE_SAVING) ? "SAVING" : "BALANCED";
    ESP_LOGI(TAG, "Switched power profile -> %s", name);
    return ESP_OK;
}

os_power_profile_t os_power_get_profile(void)
{
    return s_profile;
}

void os_power_notify_activity(void)
{
    s_last_activity_us = esp_timer_get_time();
    if (!s_screen_on) {
        if (lcd35_backlight(true) == ESP_OK) {
            s_screen_on = true;
        }
    }
}

bool os_power_check_idle(void)
{
    int64_t idle_ms = (esp_timer_get_time() - s_last_activity_us) / 1000;
    if (s_screen_on && idle_ms >= (int64_t)OS_IDLE_OFF_TIMEOUT_MS) {
        if (lcd35_backlight(false) == ESP_OK) {
            s_screen_on = false;
            ESP_LOGI(TAG, "Screen backlight off after %lld ms idle", (long long)idle_ms);
        }
        return true;
    }
    return !s_screen_on;
}

bool os_power_check_psram_budget(size_t *used_bytes, size_t *total_bytes, bool *within_budget)
{
    size_t total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    size_t free_b = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t used = (total >= free_b) ? (total - free_b) : 0;
    bool ok = (used <= OS_PSRAM_BUDGET_BYTES);

    if (used_bytes) {
        *used_bytes = used;
    }
    if (total_bytes) {
        *total_bytes = total;
    }
    if (within_budget) {
        *within_budget = ok;
    }

    if (!ok) {
        ESP_LOGW(TAG, "PSRAM budget exceeded: %u / %u KiB (cap=%u KiB)",
                 (unsigned)(used / 1024U),
                 (unsigned)(total / 1024U),
                 (unsigned)(OS_PSRAM_BUDGET_BYTES / 1024U));
    }
    return ok;
}

void os_hw_get_revision_info(uint16_t *rev_full, uint8_t *major, uint8_t *minor)
{
    esp_chip_info_t info = {0};
    esp_chip_info(&info);
    if (rev_full) {
        *rev_full = info.revision;
    }
    if (major) {
        *major = (uint8_t)(info.revision / 100U);
    }
    if (minor) {
        *minor = (uint8_t)(info.revision % 100U);
    }
}

bool os_hw_is_rev_less_v3(void)
{
#if defined(CONFIG_ESP32P4_SELECTS_REV_LESS_V3) && CONFIG_ESP32P4_SELECTS_REV_LESS_V3
    return true;
#else
    uint16_t rev_full = 0;
    os_hw_get_revision_info(&rev_full, NULL, NULL);
    return rev_full < 300U;
#endif
}

const char *os_hw_get_revision_profile(void)
{
    return os_hw_is_rev_less_v3() ? "rev1_3 (v1.x)" : "rev3_x (v3.x)";
}
