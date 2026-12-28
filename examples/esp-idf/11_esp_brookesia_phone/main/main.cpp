/*
 * SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "lcd35_gui.h"
#include "esp_brookesia.hpp"
#include "os_config.h"
#include "os_input.h"
#include "os_mpy_host.h"
#include "os_power.h"
#include "os_ssh.h"
#include "os_storage.h"
#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "Main"
#include "esp_lib_utils.h"

using namespace esp_brookesia;
using namespace esp_brookesia::gui;
using namespace esp_brookesia::systems::phone;

constexpr bool EXAMPLE_SHOW_MEM_INFO = true;

extern "C" void app_main(void)
{
    ESP_UTILS_LOGI("Starting ESP32-P4 Board OS (ESP-Brookesia)");

    ESP_UTILS_CHECK_ERROR_EXIT(os_power_init(), "Init power manager failed");
    ESP_UTILS_CHECK_ERROR_EXIT(os_mpy_host_init(), "Init MicroPython host failed");
    ESP_UTILS_CHECK_ERROR_EXIT(os_ssh_init(), "Init SSH buffer failed");

    // Initialize LCD & touch reset BEFORE probing shared I2C devices (CardKB2) or SD card
    lcd35_gui_start();
    ESP_UTILS_CHECK_ERROR_EXIT(lcd35_backlight(true), "Turn on display backlight failed");

    if (os_input_init() != ESP_OK)
    {
        ESP_UTILS_LOGW("Input layer init returned warning; continuing in touch-only mode");
    }
    os_storage_mount();

    /* Configure GUI lock */
    LvLock::registerCallbacks([](int timeout_ms)
                              {
        esp_err_t ret = esp_lv_adapter_lock(timeout_ms);
        ESP_UTILS_CHECK_FALSE_RETURN(ret == ESP_OK, false, "Lock failed (timeout_ms: %d)", timeout_ms);

        return true; }, []()
                              {
        esp_lv_adapter_unlock();
        return true; });
    /* Create a phone object */
    Phone *phone = new (std::nothrow) Phone();
    ESP_UTILS_CHECK_NULL_EXIT(phone, "Create phone failed");

    /* Try using a stylesheet that corresponds to the resolution */
    Stylesheet *stylesheet = nullptr;
    if ((LCD35_WIDTH == 1024) && (LCD35_HEIGHT == 600))
    {
        stylesheet = new (std::nothrow) Stylesheet(STYLESHEET_1024_600_DARK);
        ESP_UTILS_CHECK_NULL_EXIT(stylesheet, "Create stylesheet failed");
    }
    else if ((LCD35_WIDTH == 320) && (LCD35_HEIGHT == 480))
    {
        stylesheet = new (std::nothrow) Stylesheet(STYLESHEET_320_480_DARK);
        ESP_UTILS_CHECK_NULL_EXIT(stylesheet, "Create stylesheet failed");
    }
    else if ((LCD35_WIDTH == 800) && (LCD35_HEIGHT == 1280))
    {
        stylesheet = new (std::nothrow) Stylesheet(STYLESHEET_800_1280_DARK);
        ESP_UTILS_CHECK_NULL_EXIT(stylesheet, "Create stylesheet failed");
    }
    if (stylesheet)
    {
        ESP_UTILS_LOGI("Using stylesheet (%s)", stylesheet->core.name);
        ESP_UTILS_CHECK_FALSE_EXIT(phone->addStylesheet(stylesheet), "Add stylesheet failed");
        ESP_UTILS_CHECK_FALSE_EXIT(phone->activateStylesheet(stylesheet), "Activate stylesheet failed");
        delete stylesheet;
    }

    {
        // When operating on non-GUI tasks, should acquire a lock before operating on LVGL
        LvLockGuard gui_guard;

        /* Begin the phone */
        ESP_UTILS_CHECK_FALSE_EXIT(phone->begin(), "Begin failed");

        /* Init and install apps from registry */
        std::vector<systems::base::Manager::RegistryAppInfo> inited_apps;
        ESP_UTILS_CHECK_FALSE_EXIT(phone->initAppFromRegistry(inited_apps), "Init app registry failed");
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installAppFromRegistry(inited_apps), "Install app registry failed");

        /* Create a timer to update the clock */
        lv_timer_create([](lv_timer_t *t)
                        {
            time_t now;
            struct tm timeinfo;
            Phone *phone = (Phone *)t->user_data;
            if (!phone) return;

            time(&now);
            localtime_r(&now, &timeinfo);

            auto *status_bar = phone->getDisplay().getStatusBar();
            if (status_bar) {
                status_bar->setClock(timeinfo.tm_hour, timeinfo.tm_min);
            } }, 1000, phone);

        /* Poll CardKB2 over I2C and sync global LVGL touch activity to power manager */
        lv_timer_create([](lv_timer_t *t)
                        {
            (void)t;
            os_input_poll();
            if (lv_display_get_inactive_time(NULL) < OS_IDLE_OFF_TIMEOUT_MS) {
                os_power_notify_activity();
            } }, 25, nullptr);
    }

    if constexpr (EXAMPLE_SHOW_MEM_INFO)
    {
        LvLockGuard gui_guard;
        lv_timer_create([](lv_timer_t *t)
                        {
            Phone *phone = (Phone *)t->user_data;
            if (!phone) return;
            size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
            size_t internal_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
            size_t external_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
            size_t external_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
            size_t psram_used = 0;
            size_t psram_cap_total = 0;
            bool within_budget = true;

            os_power_check_psram_budget(&psram_used, &psram_cap_total, &within_budget);
            if (lv_display_get_inactive_time(NULL) < OS_IDLE_OFF_TIMEOUT_MS) {
                os_power_notify_activity();
            } else {
                os_power_check_idle();
            }

            ESP_UTILS_LOGI(
                "\n\t  SRAM : [%8u / %8u / %8u]\n"
                "\t PSRAM : [%8u / %8u / %8u]\n"
                "\t Budget: %u / %u KiB (%s)",
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                (unsigned)internal_free,
                (unsigned)internal_total,
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                (unsigned)external_free,
                (unsigned)external_total,
                (unsigned)(psram_used / 1024U),
                (unsigned)(OS_PSRAM_BUDGET_BYTES / 1024U),
                within_budget ? "OK" : "OVER"
            );

            auto *recents = phone->getDisplay().getRecentsScreen();
            if (recents) {
                recents->setMemoryLabel(
                    internal_free / 1024, internal_total / 1024, external_free / 1024, external_total / 1024
                );
            } }, 5000, phone);
    }
}
