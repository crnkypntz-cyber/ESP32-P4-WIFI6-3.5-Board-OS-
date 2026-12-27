// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

class MpyAppsApp : public systems::phone::App {
public:
    static MpyAppsApp *requestInstance(bool use_status_bar = true, bool use_navigation_bar = true);
    ~MpyAppsApp() override = default;

protected:
    MpyAppsApp(bool use_status_bar, bool use_navigation_bar);

    bool run() override;
    bool back() override;
    bool close() override;

private:
    static MpyAppsApp *_instance;

    lv_obj_t *_list_label = nullptr;
    lv_obj_t *_status_label = nullptr;
    lv_obj_t *_mode_label = nullptr;
    lv_timer_t *_kb_timer = nullptr;

    void refreshApps();
    void drainCardKb();
};

} // namespace esp_brookesia::apps
