// SPDX-License-Identifier: Apache-2.0
#include "os_input.h"
#include "lcd35.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "os_input";

static os_input_mode_t s_mode = OS_INPUT_MODE_TOUCH_ONLY;
static i2c_master_dev_handle_t s_cardkb_dev = NULL;
static uint8_t s_queue[OS_INPUT_QUEUE_LEN];
static uint8_t s_head = 0;
static uint8_t s_tail = 0;

static void queue_push(uint8_t key)
{
    uint8_t next = (uint8_t)((s_head + 1U) % OS_INPUT_QUEUE_LEN);
    if (next == s_tail) {
        s_tail = (uint8_t)((s_tail + 1U) % OS_INPUT_QUEUE_LEN);
    }
    s_queue[s_head] = key;
    s_head = next;
}

bool os_input_probe_cardkb2(void)
{
    i2c_master_bus_handle_t bus = lcd35_i2c();
    if (!bus) {
        return false;
    }

    esp_err_t err = i2c_master_probe(bus, OS_CARDKB2_I2C_ADDR, 50);
    if (err != ESP_OK) {
        return false;
    }

    if (!s_cardkb_dev) {
        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = OS_CARDKB2_I2C_ADDR,
            .scl_speed_hz = 100000,
        };
        if (i2c_master_bus_add_device(bus, &dev_cfg, &s_cardkb_dev) != ESP_OK) {
            ESP_LOGW(TAG, "CardKB2 detected at 0x%02X but add_device failed", OS_CARDKB2_I2C_ADDR);
            return false;
        }
    }

    s_mode = OS_INPUT_MODE_CARDKB2;
    ESP_LOGI(TAG, "CardKB2 detected at I2C 0x%02X -> hybrid keyboard+touch mode", OS_CARDKB2_I2C_ADDR);
    return true;
}

esp_err_t os_input_init(void)
{
    s_head = 0;
    s_tail = 0;
    if (!os_input_probe_cardkb2()) {
        s_mode = OS_INPUT_MODE_TOUCH_ONLY;
        ESP_LOGI(TAG, "No CardKB2 on I2C 0x%02X -> touch-only mode", OS_CARDKB2_I2C_ADDR);
    }
    return ESP_OK;
}

os_input_mode_t os_input_get_mode(void)
{
    return s_mode;
}

void os_input_set_mode(os_input_mode_t mode)
{
    s_mode = mode;
    ESP_LOGI(TAG, "Input mode switched -> %s", os_input_get_mode_name());
}

const char *os_input_get_mode_name(void)
{
    return (s_mode == OS_INPUT_MODE_CARDKB2) ? "CARDKB2" : "TOUCH";
}

void os_input_poll(void)
{
    if (!s_cardkb_dev || s_mode != OS_INPUT_MODE_CARDKB2) {
        return;
    }
    uint8_t key = 0;
    if (i2c_master_receive(s_cardkb_dev, &key, 1, 5) == ESP_OK && key != OS_KEY_NONE) {
        queue_push(key);
    }
}

uint8_t os_input_pop_key(void)
{
    if (s_tail == s_head) {
        return OS_KEY_NONE;
    }
    uint8_t key = s_queue[s_tail];
    s_tail = (uint8_t)((s_tail + 1U) % OS_INPUT_QUEUE_LEN);
    return key;
}

int os_input_key_to_ansi(uint8_t key, char out[4])
{
    if (!out || key == OS_KEY_NONE) {
        return 0;
    }
    switch (key) {
    case OS_KEY_UP:
        out[0] = '\x1b'; out[1] = '['; out[2] = 'A'; return 3;
    case OS_KEY_DOWN:
        out[0] = '\x1b'; out[1] = '['; out[2] = 'B'; return 3;
    case OS_KEY_RIGHT:
        out[0] = '\x1b'; out[1] = '['; out[2] = 'C'; return 3;
    case OS_KEY_LEFT:
        out[0] = '\x1b'; out[1] = '['; out[2] = 'D'; return 3;
    default:
        out[0] = (char)key;
        return 1;
    }
}
