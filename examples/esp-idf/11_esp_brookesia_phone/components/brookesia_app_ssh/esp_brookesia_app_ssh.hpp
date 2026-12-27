// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

class SshClientApp : public systems::phone::App {
public:
    static SshClientApp *requestInstance(bool use_status_bar = true, bool use_navigation_bar = true);
    ~SshClientApp() override = default;

protected:
    SshClientApp(bool use_status_bar, bool use_navigation_bar);

    bool run() override;
    bool back() override;
    bool close() override;

private:
    static SshClientApp *_instance;

    lv_obj_t *_term_label = nullptr;
    lv_obj_t *_host_ta = nullptr;
    lv_obj_t *_mode_btn_label = nullptr;
    lv_obj_t *_status_label = nullptr;
    lv_obj_t *_kb = nullptr;
    lv_obj_t *_quick_bar = nullptr;
    lv_timer_t *_poll_timer = nullptr;
    bool _kb_visible = false;
    bool _connected = false;
    char _term_buf[1024] = {};

    void applyInputModeUi();
    void appendTerminal(const char *text, size_t len);
    void drainCardKb();
    void toggleKeyboard();
    void toggleConnect();
};

} // namespace esp_brookesia::apps
