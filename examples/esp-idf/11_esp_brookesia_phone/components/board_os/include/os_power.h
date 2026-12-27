// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OS_POWER_PROFILE_SAVING = 0,   // Low clock/dimmed UI (SSH idle / standby)
    OS_POWER_PROFILE_BALANCED = 1, // Normal Brookesia UI (30 FPS)
    OS_POWER_PROFILE_PERF = 2,     // Active AI camera / motion vector processing
} os_power_profile_t;

esp_err_t os_power_init(void);
esp_err_t os_power_set_profile(os_power_profile_t profile);
os_power_profile_t os_power_get_profile(void);
void os_power_notify_activity(void);
bool os_power_check_idle(void);
bool os_power_check_psram_budget(size_t *used_bytes, size_t *total_bytes, bool *within_budget);

// Runtime ESP32-P4 silicon revision helpers (works on both v1.x and v3.x builds)
void os_hw_get_revision_info(uint16_t *rev_full, uint8_t *major, uint8_t *minor);
bool os_hw_is_rev_less_v3(void);
const char *os_hw_get_revision_profile(void);

#ifdef __cplusplus
}
#endif
