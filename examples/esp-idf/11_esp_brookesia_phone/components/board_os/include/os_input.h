// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// M5Stack CardKB / CardKB2 standard I2C 7-bit address
#define OS_CARDKB2_I2C_ADDR    0x5FU
#define OS_INPUT_QUEUE_LEN     32U

typedef enum {
    OS_INPUT_MODE_TOUCH_ONLY = 0, // Touch screen only (show on-screen keyboard / large buttons)
    OS_INPUT_MODE_CARDKB2 = 1,    // Physical CardKB2 over shared I2C + touch hybrid
} os_input_mode_t;

// Normalized key codes from CardKB2
#define OS_KEY_NONE            0x00U
#define OS_KEY_BS              0x08U
#define OS_KEY_TAB             0x09U
#define OS_KEY_ENTER           0x0DU
#define OS_KEY_ESC             0x1BU
#define OS_KEY_DEL             0x7FU
#define OS_KEY_LEFT            0xB4U
#define OS_KEY_UP              0xB5U
#define OS_KEY_DOWN            0xB6U
#define OS_KEY_RIGHT           0xB7U

/**
 * Probe shared I2C bus for CardKB2 (0x5F) and initialize the input queue.
 * Safe to call even if CardKB2 is not connected (falls back to touch-only mode).
 */
esp_err_t os_input_init(void);

/**
 * Re-probe I2C bus for hot-plugged CardKB2. Returns true if detected.
 */
bool os_input_probe_cardkb2(void);

os_input_mode_t os_input_get_mode(void);
void os_input_set_mode(os_input_mode_t mode);
const char *os_input_get_mode_name(void);

/**
 * Poll CardKB2 over I2C (non-blocking) and enqueue any received byte.
 * Intended to be called from a lightweight LVGL timer (~20-33 ms) — zero extra task stack.
 */
void os_input_poll(void);

/**
 * Pop next key byte from the input queue. Returns 0 (OS_KEY_NONE) if empty.
 */
uint8_t os_input_pop_key(void);

/**
 * Convert a CardKB2 key code to ANSI terminal bytes (for SSH).
 * Returns number of bytes written to `out` (0..4).
 */
int os_input_key_to_ansi(uint8_t key, char out[4]);

#ifdef __cplusplus
}
#endif
