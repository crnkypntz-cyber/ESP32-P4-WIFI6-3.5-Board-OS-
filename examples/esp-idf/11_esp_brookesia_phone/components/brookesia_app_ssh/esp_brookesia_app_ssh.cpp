// SPDX-License-Identifier: Apache-2.0
#include "esp_brookesia_app_ssh.hpp"

#include <cstdio>
#include <cstring>

#include "esp_brookesia.hpp"
#include "os_config.h"
#include "os_input.h"
#include "os_power.h"
#include "os_ssh.h"
#include "os_storage.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:SSH"
#include "esp_lib_utils.h"

#define APP_NAME "SSH"

LV_IMG_DECLARE(icon_ssh_64);

namespace esp_brookesia::apps {

SshClientApp *SshClientApp::_instance = nullptr;

SshClientApp *SshClientApp::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new SshClientApp(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

SshClientApp::SshClientApp(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &icon_ssh_64, true, use_status_bar, use_navigation_bar)
{
}

void SshClientApp::appendTerminal(const char *text, size_t len)
{
    if (!text || len == 0) {
        return;
    }
    os_ssh_term_write(text, len);

    size_t cur_len = std::strlen(_term_buf);
    const size_t cap = sizeof(_term_buf) - 1;
    if (cur_len + len > cap) {
        size_t drop = (cur_len + len) - cap;
        if (drop >= cur_len) {
            cur_len = 0;
        } else {
            std::memmove(_term_buf, _term_buf + drop, cur_len - drop);
            cur_len -= drop;
        }
    }
    size_t copy_len = (len > cap) ? cap : len;
    std::memcpy(_term_buf + cur_len, text, copy_len);
    _term_buf[cur_len + copy_len] = '\0';

    if (_term_label) {
        lv_label_set_text(_term_label, _term_buf);
    }
}

void SshClientApp::applyInputModeUi()
{
    bool is_cardkb = (os_input_get_mode() == OS_INPUT_MODE_CARDKB2);
    if (_mode_btn_label) {
        lv_label_set_text(_mode_btn_label, is_cardkb ? "KB2" : "TCH");
    }
    // In CardKB2 mode auto-hide touch keyboard for max terminal area; in touch-only show it
    _kb_visible = !is_cardkb;
    if (_kb) {
        if (_kb_visible) {
            lv_obj_clear_flag(_kb, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(_kb, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (_quick_bar) {
        lv_obj_set_y(_quick_bar, _kb_visible ? 228 : 374);
    }
    if (_term_label) {
        lv_obj_t *parent = lv_obj_get_parent(_term_label);
        if (parent) {
            lv_obj_set_height(parent, _kb_visible ? 148 : 292);
        }
    }
}

void SshClientApp::toggleKeyboard()
{
    _kb_visible = !_kb_visible;
    if (_kb) {
        if (_kb_visible) {
            lv_obj_clear_flag(_kb, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(_kb, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (_quick_bar) {
        lv_obj_set_y(_quick_bar, _kb_visible ? 228 : 374);
    }
    if (_term_label) {
        lv_obj_t *parent = lv_obj_get_parent(_term_label);
        if (parent) {
            lv_obj_set_height(parent, _kb_visible ? 148 : 292);
        }
    }
}

void SshClientApp::toggleConnect()
{
    _connected = !_connected;
    const char *host = _host_ta ? lv_textarea_get_text(_host_ta) : "root@192.168.1.1";
    if (_connected) {
        os_power_set_profile(OS_POWER_PROFILE_SAVING);
        if (_status_label) {
            lv_label_set_text(_status_label, "READY");
            lv_obj_set_style_text_color(_status_label, lv_color_hex(0x34D399), 0);
        }
        char line[160];
        int n = std::snprintf(line, sizeof(line),
                              "\n[ssh] target: %s\n[ssh] transport: ESP32-C6 Wi-Fi 6 pending\n$ ", host);
        if (n > 0) {
            appendTerminal(line, (size_t)n);
        }
    } else {
        os_power_set_profile(OS_POWER_PROFILE_BALANCED);
        if (_status_label) {
            lv_label_set_text(_status_label, "IDLE");
            lv_obj_set_style_text_color(_status_label, lv_color_hex(0x94A3B8), 0);
        }
        const char *msg = "\n[ssh] disconnected\n";
        appendTerminal(msg, std::strlen(msg));
    }
}

void SshClientApp::drainCardKb()
{
    uint8_t key = 0;
    while ((key = os_input_pop_key()) != OS_KEY_NONE) {
        os_power_notify_activity();
        if (key == OS_KEY_ESC) {
            back();
            return;
        }
        if (key == OS_KEY_ENTER) {
            appendTerminal("\n$ ", 3);
        } else if (key == OS_KEY_BS || key == OS_KEY_DEL) {
            size_t len = std::strlen(_term_buf);
            if (len > 0) {
                _term_buf[len - 1] = '\0';
                if (_term_label) {
                    lv_label_set_text(_term_label, _term_buf);
                }
            }
        } else {
            char seq[4] = {};
            int n = os_input_key_to_ansi(key, seq);
            if (n > 0) {
                appendTerminal(seq, (size_t)n);
            }
        }
    }
}

bool SshClientApp::run()
{
    ESP_UTILS_LOGD("Run SSH Client");
    os_power_notify_activity();

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0B1220), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    // Header bar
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
    lv_label_set_text(title, ">_ SSH");
    lv_obj_set_style_text_color(title, lv_color_hex(0x34D399), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 6, 0);

    _status_label = lv_label_create(hdr);
    lv_label_set_text(_status_label, os_storage_is_mounted() ? "SD OK" : "IDLE");
    lv_obj_set_style_text_color(_status_label, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(_status_label, LV_ALIGN_CENTER, 10, 0);

    // Input mode toggle chip (TCH / KB2)
    lv_obj_t *mode_btn = lv_btn_create(hdr);
    lv_obj_set_size(mode_btn, 52, 26);
    lv_obj_align(mode_btn, LV_ALIGN_RIGHT_MID, -2, 0);
    lv_obj_set_style_bg_color(mode_btn, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_radius(mode_btn, 8, 0);
    _mode_btn_label = lv_label_create(mode_btn);
    lv_label_set_text(_mode_btn_label, os_input_get_mode() == OS_INPUT_MODE_CARDKB2 ? "KB2" : "TCH");
    lv_obj_center(_mode_btn_label);
    lv_obj_add_event_cb(mode_btn, [](lv_event_t *e) {
        auto *self = static_cast<SshClientApp *>(lv_event_get_user_data(e));
        os_power_notify_activity();
        os_input_set_mode(os_input_get_mode() == OS_INPUT_MODE_CARDKB2
                              ? OS_INPUT_MODE_TOUCH_ONLY
                              : OS_INPUT_MODE_CARDKB2);
        self->applyInputModeUi();
    }, LV_EVENT_CLICKED, this);

    // Host bar
    _host_ta = lv_textarea_create(scr);
    lv_obj_set_size(_host_ta, 224, 32);
    lv_obj_set_pos(_host_ta, 6, 46);
    lv_textarea_set_one_line(_host_ta, true);
    lv_textarea_set_text(_host_ta, "user@192.168.1.1:22");
    lv_obj_set_style_bg_color(_host_ta, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_text_color(_host_ta, lv_color_hex(0xE2E8F0), 0);
    lv_obj_set_style_border_color(_host_ta, lv_color_hex(0x334155), 0);
    lv_obj_set_style_radius(_host_ta, 8, 0);

    lv_obj_t *conn_btn = lv_btn_create(scr);
    lv_obj_set_size(conn_btn, 78, 32);
    lv_obj_set_pos(conn_btn, 236, 46);
    lv_obj_set_style_bg_color(conn_btn, lv_color_hex(0x059669), 0);
    lv_obj_set_style_radius(conn_btn, 8, 0);
    lv_obj_t *conn_lbl = lv_label_create(conn_btn);
    lv_label_set_text(conn_lbl, "CONN");
    lv_obj_center(conn_lbl);
    lv_obj_add_event_cb(conn_btn, [](lv_event_t *e) {
        auto *self = static_cast<SshClientApp *>(lv_event_get_user_data(e));
        os_power_notify_activity();
        self->toggleConnect();
    }, LV_EVENT_CLICKED, this);

    // Terminal output container
    lv_obj_t *term_box = lv_obj_create(scr);
    lv_obj_set_size(term_box, 308, 148);
    lv_obj_set_pos(term_box, 6, 82);
    lv_obj_set_style_bg_color(term_box, lv_color_hex(0x060B14), 0);
    lv_obj_set_style_border_color(term_box, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(term_box, 1, 0);
    lv_obj_set_style_radius(term_box, 10, 0);
    lv_obj_set_style_pad_all(term_box, 6, 0);

    _term_label = lv_label_create(term_box);
    lv_obj_set_width(_term_label, 290);
    lv_label_set_long_mode(_term_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(_term_label, lv_color_hex(0xA7F3D0), 0);
    std::snprintf(_term_buf, sizeof(_term_buf),
                  "ESP32-P4 OS SSH Terminal\nMode: %s | Profiles: %s\nPSRAM cap: %u KiB\n$ ",
                  os_input_get_mode_name(),
                  OS_SD_SSH_DIR,
                  (unsigned)(OS_PSRAM_BUDGET_BYTES / 1024U));
    lv_label_set_text(_term_label, _term_buf);

    // Compact quick-key toolbar (ESC, TAB, ^C, KB, EXIT)
    _quick_bar = lv_obj_create(scr);
    lv_obj_set_size(_quick_bar, 308, 34);
    lv_obj_set_pos(_quick_bar, 6, 228);
    lv_obj_set_style_bg_color(_quick_bar, lv_color_hex(0x111827), 0);
    lv_obj_set_style_border_width(_quick_bar, 0, 0);
    lv_obj_set_style_pad_all(_quick_bar, 0, 0);
    lv_obj_set_flex_flow(_quick_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(_quick_bar, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const char *keys[] = {"ESC", "TAB", "^C", "KB", "CLR"};
    for (int i = 0; i < 5; i++) {
        lv_obj_t *b = lv_btn_create(_quick_bar);
        lv_obj_set_size(b, 56, 26);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x1F2937), 0);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, keys[i]);
        lv_obj_center(l);
        lv_obj_add_event_cb(b, [](lv_event_t *e) {
            auto *self = static_cast<SshClientApp *>(lv_event_get_user_data(e));
            auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
            auto *child = target ? lv_obj_get_child(target, 0) : nullptr;
            const char *txt = child ? lv_label_get_text(child) : nullptr;
            if (!self || !txt) return;
            os_power_notify_activity();
            if (std::strcmp(txt, "KB") == 0) {
                self->toggleKeyboard();
            } else if (std::strcmp(txt, "CLR") == 0) {
                os_ssh_term_clear();
                std::strcpy(self->_term_buf, "$ ");
                if (self->_term_label) lv_label_set_text(self->_term_label, self->_term_buf);
            } else if (std::strcmp(txt, "^C") == 0) {
                self->appendTerminal("^C\n$ ", 5);
            } else if (std::strcmp(txt, "TAB") == 0) {
                self->appendTerminal("  ", 2);
            } else if (std::strcmp(txt, "ESC") == 0) {
                self->back();
            }
        }, LV_EVENT_CLICKED, this);
    }

    // Touch-only on-screen keyboard
    _kb = lv_keyboard_create(scr);
    lv_obj_set_size(_kb, 316, 150);
    lv_obj_align(_kb, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_keyboard_set_textarea(_kb, _host_ta);

    applyInputModeUi();

    _poll_timer = lv_timer_create([](lv_timer_t *t) {
        auto *self = static_cast<SshClientApp *>(t->user_data);
        self->drainCardKb();
    }, 33, this);

    return true;
}

bool SshClientApp::back()
{
    return notifyCoreClosed();
}

bool SshClientApp::close()
{
    if (_poll_timer) {
        lv_timer_delete(_poll_timer);
        _poll_timer = nullptr;
    }
    _term_label = nullptr;
    _host_ta = nullptr;
    _mode_btn_label = nullptr;
    _status_label = nullptr;
    _kb = nullptr;
    _quick_bar = nullptr;
    os_power_set_profile(OS_POWER_PROFILE_BALANCED);
    return true;
}

ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, SshClientApp, APP_NAME, []() {
    return std::shared_ptr<SshClientApp>(SshClientApp::requestInstance(), [](SshClientApp *) {});
})

} // namespace esp_brookesia::apps
