// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "os_camera_ai.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

class CameraAiApp : public systems::phone::App {
public:
    static CameraAiApp *requestInstance(bool use_status_bar = true, bool use_navigation_bar = true);
    ~CameraAiApp() override = default;

protected:
    CameraAiApp(bool use_status_bar, bool use_navigation_bar);

    bool run() override;
    bool back() override;
    bool close() override;

private:
    static CameraAiApp *_instance;

    // Compact 80x60 luma buffers (< 10 KiB total — keeps PSRAM usage near zero)
    static constexpr uint16_t FRAME_W = 80;
    static constexpr uint16_t FRAME_H = 60;
    static constexpr uint16_t PREV_W = 240;
    static constexpr uint16_t PREV_H = 192;
    static constexpr uint16_t BLOCK_SZ = 16;
    static constexpr uint16_t MV_COLS = FRAME_W / BLOCK_SZ; // 5
    static constexpr uint16_t MV_ROWS = FRAME_H / BLOCK_SZ; // 3

    uint8_t _prev_luma[FRAME_W * FRAME_H] = {};
    uint8_t _curr_luma[FRAME_W * FRAME_H] = {};
    uint16_t *_preview_buf = nullptr; // Allocated on run() (92 KiB), freed on close()
    lv_image_dsc_t _preview_dsc = {};
    os_motion_vec_t _vectors[MV_COLS * MV_ROWS] = {};
    os_motion_summary_t _mv_summary = {};
    os_af_state_t _af = {};

    lv_obj_t *_viewfinder = nullptr;
    lv_obj_t *_preview_img = nullptr;
    lv_obj_t *_reticle = nullptr;
    lv_obj_t *_mv_labels[MV_COLS * MV_ROWS] = {};
    lv_obj_t *_af_lbl = nullptr;
    lv_obj_t *_mv_lbl = nullptr;
    lv_obj_t *_mode_lbl = nullptr;
    lv_obj_t *_sd_lbl = nullptr;
    lv_timer_t *_tick_timer = nullptr;

    uint16_t _roi_cx = 154;
    uint16_t _roi_cy = 128;
    uint32_t _frame_seq = 0;
    uint32_t _shot_count = 0;
    bool _af_enabled = true;
    bool _mv_enabled = true;
    bool _live_cam = false;

    void stepFrame();
    void updateOverlayUi(float sharpness, uint16_t lens_pos);
    void captureShot();
    void drainCardKb();
    void clampReticle(int16_t dx, int16_t dy);
};

} // namespace esp_brookesia::apps
