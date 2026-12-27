// SPDX-License-Identifier: Apache-2.0
#include "esp_brookesia_app_mpy.hpp"

#include <cstdio>
#include <cstring>

#include "esp_brookesia.hpp"
#include "os_config.h"
#include "os_input.h"
#include "os_mpy_host.h"
#include "os_power.h"
#include "os_storage.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:PyApps"
#include "esp_lib_utils.h"

#define APP_NAME "PyApps"

LV_IMG_DECLARE(icon_mpy_64);

namespace esp_brookesia::apps {

MpyAppsApp *MpyAppsApp::_instance = nullptr;

MpyAppsApp *MpyAppsApp::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new MpyAppsApp(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

MpyAppsApp::MpyAppsApp(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &icon_mpy_64, true, use_status_bar, use_navigation_bar)
{
}

void MpyAppsApp::refreshApps()
{
    if (!_list_label || !_status_label) {
        return;
    }

    if (!os_storage_is_mounted()) {
        lv_label_set_text(_status_label, "NO SD");
        lv_obj_set_style_text_color(_status_label, lv_color_hex(0xFBBF24), 0);
        lv_label_set_text(_list_label,
                          "Insert a MicroSD card formatted FAT32.\n"
                          "Place .py or .mpy scripts in:\n"
                          "  " OS_SD_APPS_DIR "\n\n"
                          "VM Arena Budget: 512 KiB PSRAM\n"
                          "Status: Ready for VM integration.");
        return;
    }

    os_mpy_app_info_t apps[OS_MPY_MAX_APPS] = {};
    size_t count = os_mpy_host_scan_apps(apps, OS_MPY_MAX_APPS);

    char hdr[40];
    std::snprintf(hdr, sizeof(hdr), "%u APP%s", (unsigned)count, (count == 1) ? "" : "S");
    lv_label_set_text(_status_label, hdr);
    lv_obj_set_style_text_color(_status_label, lv_color_hex(0x4ADE80), 0);

    if (count == 0) {
        lv_label_set_text(_list_label,
                          "No .py or .mpy apps found in:\n"
                          "  " OS_SD_APPS_DIR "\n\n"
                          "Copy MicroPython scripts to SD and tap REFRESH.");
        return;
    }

    char buf[768];
    size_t pos = 0;
    for (size_t i = 0; i < count && pos + 80 < sizeof(buf); i++) {
        int n = std::snprintf(buf + pos, sizeof(buf) - pos,
                              "%u. %s  (%u B, %s)\n",
                              (unsigned)(i + 1),
                              apps[i].name,
                              (unsigned)apps[i].file_size,
                              apps[i].is_bytecode ? "mpy" : "py");
        if (n > 0) pos += (size_t)n;
    }
    lv_label_set_text(_list_label, buf);
}

void MpyAppsApp::drainCardKb()
{
    uint8_t key = 0;
    while ((key = os_input_pop_key()) != OS_KEY_NONE) {
        os_power_notify_activity();
        if (key == OS_KEY_ESC) {
            back();
            return;
        }
        if (key == 'r' || key == 'R' || key == OS_KEY_ENTER) {
            refreshApps();
        }
    }
}

bool MpyAppsApp::run()
{
    ESP_UTILS_LOGD("Run PyApps");
    os_power_notify_activity();

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0B1220), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    // Header
    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, 308, 38);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x132033), 0);
    lv_obj_set_style_border_color(hdr, lv_color_hex(0x23354F), 0);
    lv_obj_set_style_border_width(hdr, 1, 0);
    lv_obj_set_style_radius(hdr, 10, 0);
    lv_obj_set_style_pad_all(hdr, 4, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(hdr);
    lv_label_set_text(title, "PyApps");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFACC15), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 6, 0);

    _status_label = lv_label_create(hdr);
    lv_label_set_text(_status_label, "SCAN");
    lv_obj_align(_status_label, LV_ALIGN_CENTER, 12, 0);

    _mode_label = lv_label_create(hdr);
    lv_label_set_text(_mode_label, os_input_get_mode_name());
    lv_obj_set_style_text_color(_mode_label, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(_mode_label, LV_ALIGN_RIGHT_MID, -6, 0);

    // App list card
    lv_obj_t *card = lv_obj_create(scr);
    lv_obj_set_size(card, 308, 252);
    lv_obj_set_pos(card, 6, 48);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x060B14), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 10, 0);

    _list_label = lv_label_create(card);
    lv_obj_set_width(_list_label, 282);
    lv_label_set_long_mode(_list_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(_list_label, lv_color_hex(0xE2E8F0), 0);

    // System info footer
    lv_obj_t *sys_lbl = lv_label_create(scr);
    lv_obj_set_pos(sys_lbl, 12, 308);
    lv_obj_set_style_text_color(sys_lbl, lv_color_hex(0x94A3B8), 0);
    char sys_buf[96];
    std::snprintf(sys_buf, sizeof(sys_buf),
                  "Silicon: %s  |  Arena: %u KiB",
                  os_hw_get_revision_profile(),
                  (unsigned)(os_mpy_host_get_heap_budget() / 1024U));
    lv_label_set_text(sys_lbl, sys_buf);

    // Bottom buttons
    lv_obj_t *dock = lv_obj_create(scr);
    lv_obj_set_size(dock, 308, 56);
    lv_obj_set_pos(dock, 6, 338);
    lv_obj_set_style_bg_color(dock, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_width(dock, 0, 0);
    lv_obj_set_style_radius(dock, 12, 0);
    lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *ref_btn = lv_btn_create(dock);
    lv_obj_set_size(ref_btn, 120, 38);
    lv_obj_set_style_bg_color(ref_btn, lv_color_hex(0x2563EB), 0);
    lv_obj_set_style_radius(ref_btn, 8, 0);
    lv_obj_t *ref_lbl = lv_label_create(ref_btn);
    lv_label_set_text(ref_lbl, "REFRESH");
    lv_obj_center(ref_lbl);
    lv_obj_add_event_cb(ref_btn, [](lv_event_t *e) {
        auto *self = static_cast<MpyAppsApp *>(lv_event_get_user_data(e));
        os_power_notify_activity();
        os_storage_mount();
        self->refreshApps();
    }, LV_EVENT_CLICKED, this);

    lv_obj_t *back_btn = lv_btn_create(dock);
    lv_obj_set_size(back_btn, 120, 38);
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_radius(back_btn, 8, 0);
    lv_obj_t *back_lbl = lv_label_create(back_btn);
    lv_label_set_text(back_lbl, "BACK");
    lv_obj_center(back_lbl);
    lv_obj_add_event_cb(back_btn, [](lv_event_t *e) {
        auto *self = static_cast<MpyAppsApp *>(lv_event_get_user_data(e));
        self->back();
    }, LV_EVENT_CLICKED, this);

    refreshApps();

    _kb_timer = lv_timer_create([](lv_timer_t *t) {
        auto *self = static_cast<MpyAppsApp *>(t->user_data);
        self->drainCardKb();
    }, 33, this);

    return true;
}

bool MpyAppsApp::back()
{
    return notifyCoreClosed();
}

bool MpyAppsApp::close()
{
    if (_kb_timer) {
        lv_timer_delete(_kb_timer);
        _kb_timer = nullptr;
    }
    _list_label = nullptr;
    _status_label = nullptr;
    _mode_label = nullptr;
    return true;
}

ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, MpyAppsApp, APP_NAME, []() {
    return std::shared_ptr<MpyAppsApp>(MpyAppsApp::requestInstance(), [](MpyAppsApp *) {});
})

} // namespace esp_brookesia::apps
