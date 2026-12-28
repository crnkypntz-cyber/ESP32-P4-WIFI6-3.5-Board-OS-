// SPDX-License-Identifier: Apache-2.0
#include "esp_brookesia_app_camera.hpp"

#include <cstdio>
#include <cstring>

#include "esp_brookesia.hpp"
#include "esp_heap_caps.h"
#include "os_camera.h"
#include "os_config.h"
#include "os_input.h"
#include "os_power.h"
#include "os_storage.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:CameraAI"
#include "esp_lib_utils.h"

#define APP_NAME "Camera"

LV_IMG_DECLARE(icon_camera_64);

namespace esp_brookesia::apps {

CameraAiApp *CameraAiApp::_instance = nullptr;

CameraAiApp *CameraAiApp::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new CameraAiApp(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

CameraAiApp::CameraAiApp(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &icon_camera_64, true, use_status_bar, use_navigation_bar)
{
    os_cam_af_init(&_af, 512);
}

void CameraAiApp::clampReticle(int16_t dx, int16_t dy)
{
    int32_t nx = (int32_t)_roi_cx + dx;
    int32_t ny = (int32_t)_roi_cy + dy;
    if (nx < 34) nx = 34;
    if (nx > 274) nx = 274;
    if (ny < 34) ny = 34;
    if (ny > 224) ny = 224;
    _roi_cx = (uint16_t)nx;
    _roi_cy = (uint16_t)ny;
    if (_reticle) {
        lv_obj_set_pos(_reticle, _roi_cx - 28, _roi_cy - 28);
    }
}

void CameraAiApp::stepFrame()
{
    // Swap previous and current compact luma frames (zero dynamic allocation)
    std::memcpy(_prev_luma, _curr_luma, sizeof(_curr_luma));
    _frame_seq++;

    bool got_real = false;
    if (_live_cam) {
        got_real = os_camera_grab_frame(_preview_buf, PREV_W, PREV_H,
                                        _curr_luma, FRAME_W, FRAME_H);
    }

    if (got_real) {
        if (_preview_img) {
            lv_obj_invalidate(_preview_img);
        }
    } else if (!_live_cam) {
        // Generate live moving target pattern when OV5647 sensor is absent
        int16_t obj_x = (int16_t)(24 + ((_frame_seq * 2U) % 32U));
        int16_t obj_y = 20;
        for (uint16_t y = 0; y < FRAME_H; y++) {
            for (uint16_t x = 0; x < FRAME_W; x++) {
                uint8_t base = (uint8_t)(20 + ((x ^ y) & 0x0F));
                if (x >= (uint16_t)obj_x && x < (uint16_t)(obj_x + 16) &&
                    y >= (uint16_t)obj_y && y < (uint16_t)(obj_y + 16)) {
                    base = ((x + y) & 2U) ? 230 : 120;
                }
                _curr_luma[(uint32_t)y * FRAME_W + x] = base;
            }
        }
    }

    float sharpness = 0.0f;
    uint16_t lens_pos = _af.lens_pos;
    if (_af_enabled) {
        uint16_t rx = (uint16_t)((_roi_cx * FRAME_W) / 308U);
        uint16_t ry = (uint16_t)((_roi_cy * FRAME_H) / 258U);
        if (rx < 12) rx = 12;
        if (ry < 12) ry = 12;
        if (rx > FRAME_W - 12) rx = FRAME_W - 12;
        if (ry > FRAME_H - 12) ry = FRAME_H - 12;
        sharpness = os_cam_compute_sharpness(_curr_luma, FRAME_W, FRAME_H, rx - 10, ry - 10, 20, 20);
        lens_pos = os_cam_af_step(&_af, sharpness);
    }

    if (_mv_enabled) {
        os_cam_compute_motion_vectors(_prev_luma, _curr_luma, FRAME_W, FRAME_H,
                                      BLOCK_SZ, OS_CAM_AI_SEARCH_RADIUS, _vectors, &_mv_summary);
    }

    updateOverlayUi(sharpness, lens_pos);
}

void CameraAiApp::updateOverlayUi(float sharpness, uint16_t lens_pos)
{
    if (_reticle) {
        lv_color_t c = !_af_enabled ? lv_color_hex(0x64748B) :
                       (_af.locked ? lv_color_hex(0x4ADE80) : lv_color_hex(0x38BDF8));
        lv_obj_set_style_border_color(_reticle, c, 0);
    }
    if (_af_lbl) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "AF:%s S:%.0f L:%u",
                      !_af_enabled ? "OFF" : (_af.locked ? "LCK" : "SCN"),
                      (double)sharpness, (unsigned)lens_pos);
        lv_label_set_text(_af_lbl, buf);
    }
    if (_mv_lbl) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "MV:(%d,%d) E:%u %s",
                      (int)_mv_summary.global_dx,
                      (int)_mv_summary.global_dy,
                      (unsigned)_mv_summary.energy,
                      _mv_summary.motion_detected ? "MOT" : "STL");
        lv_label_set_text(_mv_lbl, buf);
    }
    if (_mode_lbl) {
        lv_label_set_text(_mode_lbl, os_input_get_mode_name());
    }

    for (uint16_t i = 0; i < MV_COLS * MV_ROWS; i++) {
        if (!_mv_labels[i]) continue;
        if (!_mv_enabled) {
            lv_obj_add_flag(_mv_labels[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(_mv_labels[i], LV_OBJ_FLAG_HIDDEN);
        int8_t dx = _vectors[i].dx;
        int8_t dy = _vectors[i].dy;
        const char *glyph = (dx == 0 && dy == 0) ? "." :
                            (dx > 0) ? ">" :
                            (dx < 0) ? "<" :
                            (dy > 0) ? "v" : "^";
        lv_label_set_text(_mv_labels[i], glyph);
        lv_obj_set_style_text_color(
            _mv_labels[i],
            (dx == 0 && dy == 0) ? lv_color_hex(0x334155) : lv_color_hex(0x38BDF8),
            0);
    }
}

void CameraAiApp::captureShot()
{
    os_power_notify_activity();
    if (!_sd_lbl) {
        return;
    }
    char buf[48];
    if (!os_storage_is_mounted()) {
        _shot_count++;
        std::snprintf(buf, sizeof(buf), "NO SD #%u", (unsigned)_shot_count);
        lv_obj_set_style_text_color(_sd_lbl, lv_color_hex(0xFBBF24), 0);
        lv_label_set_text(_sd_lbl, buf);
        return;
    }
    if (!_live_cam) {
        _shot_count++;
        std::snprintf(buf, sizeof(buf), "DEMO #%u", (unsigned)_shot_count);
        lv_obj_set_style_text_color(_sd_lbl, lv_color_hex(0x38BDF8), 0);
        lv_label_set_text(_sd_lbl, buf);
        return;
    }

    char path[64];
    size_t saved_bytes = 0;
    if (os_camera_next_dcim_path(path, sizeof(path), &_shot_count) == ESP_OK &&
        os_camera_save_jpeg(path, 75, &saved_bytes) == ESP_OK) {
        std::snprintf(buf, sizeof(buf), "JPG %uK", (unsigned)(saved_bytes / 1024U));
        lv_obj_set_style_text_color(_sd_lbl, lv_color_hex(0x4ADE80), 0);
    } else {
        std::snprintf(buf, sizeof(buf), "SAVE ERR");
        lv_obj_set_style_text_color(_sd_lbl, lv_color_hex(0xF87171), 0);
    }
    lv_label_set_text(_sd_lbl, buf);
}

void CameraAiApp::drainCardKb()
{
    uint8_t key = 0;
    while ((key = os_input_pop_key()) != OS_KEY_NONE) {
        os_power_notify_activity();
        switch (key) {
        case OS_KEY_ESC:
            back();
            return;
        case ' ':
        case OS_KEY_ENTER:
        case 'c':
        case 'C':
            captureShot();
            break;
        case 'a':
        case 'A':
            _af_enabled = !_af_enabled;
            break;
        case 'm':
        case 'M':
            _mv_enabled = !_mv_enabled;
            break;
        case OS_KEY_LEFT:
            clampReticle(-16, 0);
            break;
        case OS_KEY_RIGHT:
            clampReticle(16, 0);
            break;
        case OS_KEY_UP:
            clampReticle(0, -16);
            break;
        case OS_KEY_DOWN:
            clampReticle(0, 16);
            break;
        default:
            break;
        }
    }
}

bool CameraAiApp::run()
{
    ESP_UTILS_LOGD("Run AI Camera");
    os_power_notify_activity();
    os_power_set_profile(OS_POWER_PROFILE_PERF);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x070B12), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    // Top telemetry HUD
    lv_obj_t *hud = lv_obj_create(scr);
    lv_obj_set_size(hud, 308, 36);
    lv_obj_align(hud, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_bg_color(hud, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(hud, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(hud, 1, 0);
    lv_obj_set_style_radius(hud, 10, 0);
    lv_obj_set_style_pad_all(hud, 4, 0);
    lv_obj_clear_flag(hud, LV_OBJ_FLAG_SCROLLABLE);

    _af_lbl = lv_label_create(hud);
    lv_label_set_text(_af_lbl, "AF:SCN S:0 L:512");
    lv_obj_set_style_text_color(_af_lbl, lv_color_hex(0x4ADE80), 0);
    lv_obj_align(_af_lbl, LV_ALIGN_LEFT_MID, 4, 0);

    _mode_lbl = lv_label_create(hud);
    lv_label_set_text(_mode_lbl, os_input_get_mode_name());
    lv_obj_set_style_text_color(_mode_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(_mode_lbl, LV_ALIGN_RIGHT_MID, -4, 0);

    // Start OV5647 MIPI-CSI stream if sensor is connected
    if (!_preview_buf) {
        _preview_buf = (uint16_t *)heap_caps_calloc(PREV_W * PREV_H, sizeof(uint16_t),
                                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    _live_cam = (_preview_buf != nullptr) && (os_camera_start() == ESP_OK);

    // Viewfinder with tap-to-focus
    _viewfinder = lv_obj_create(scr);
    lv_obj_set_size(_viewfinder, 308, 258);
    lv_obj_set_pos(_viewfinder, 6, 44);
    lv_obj_set_style_bg_color(_viewfinder, lv_color_hex(0x0C1424), 0);
    lv_obj_set_style_border_color(
        _viewfinder, lv_color_hex(0x1E3A5F), 0);
    lv_obj_set_style_border_width(_viewfinder, 2, 0);
    lv_obj_set_style_radius(_viewfinder, 12, 0);
    lv_obj_set_style_pad_all(_viewfinder, 0, 0);
    lv_obj_clear_flag(_viewfinder, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(_viewfinder, LV_OBJ_FLAG_CLICKABLE);

    if (_live_cam && _preview_buf) {
        _preview_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        _preview_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        _preview_dsc.header.flags = 0;
        _preview_dsc.header.w = PREV_W;
        _preview_dsc.header.h = PREV_H;
        _preview_dsc.header.stride = PREV_W * 2U;
        _preview_dsc.data_size = PREV_W * PREV_H * 2U;
        _preview_dsc.data = (const uint8_t *)_preview_buf;

        _preview_img = lv_image_create(_viewfinder);
        lv_image_set_src(_preview_img, &_preview_dsc);
        lv_obj_center(_preview_img);
        lv_obj_clear_flag(_preview_img, LV_OBJ_FLAG_CLICKABLE);
    }

    lv_obj_add_event_cb(_viewfinder, [](lv_event_t *e) {
        auto *self = static_cast<CameraAiApp *>(lv_event_get_user_data(e));
        lv_indev_t *indev = lv_indev_active();
        if (!self || !indev) return;
        lv_point_t p = {};
        lv_indev_get_point(indev, &p);
        self->_roi_cx = (uint16_t)(p.x > 6 ? p.x - 6 : 34);
        self->_roi_cy = (uint16_t)(p.y > 44 ? p.y - 44 : 34);
        self->clampReticle(0, 0);
        os_cam_af_init(&self->_af, self->_af.lens_pos);
        os_power_notify_activity();
    }, LV_EVENT_CLICKED, this);

    // Motion vector grid markers
    for (uint16_t r = 0; r < MV_ROWS; r++) {
        for (uint16_t c = 0; c < MV_COLS; c++) {
            uint16_t idx = (uint16_t)(r * MV_COLS + c);
            lv_obj_t *lbl = lv_label_create(_viewfinder);
            lv_label_set_text(lbl, ".");
            lv_obj_set_pos(lbl, (int32_t)(28 + c * 60), (int32_t)(38 + r * 76));
            lv_obj_set_style_text_color(lbl, lv_color_hex(0x334155), 0);
            _mv_labels[idx] = lbl;
        }
    }

    // AI Autofocus reticle
    _reticle = lv_obj_create(_viewfinder);
    lv_obj_set_size(_reticle, 56, 56);
    lv_obj_set_pos(_reticle, _roi_cx - 28, _roi_cy - 28);
    lv_obj_set_style_bg_opa(_reticle, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(_reticle, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_border_width(_reticle, 2, 0);
    lv_obj_set_style_radius(_reticle, 8, 0);
    lv_obj_clear_flag(_reticle, LV_OBJ_FLAG_CLICKABLE);

    // Motion & SD strip
    lv_obj_t *info = lv_obj_create(scr);
    lv_obj_set_size(info, 308, 30);
    lv_obj_set_pos(info, 6, 306);
    lv_obj_set_style_bg_color(info, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_width(info, 0, 0);
    lv_obj_set_style_radius(info, 8, 0);
    lv_obj_set_style_pad_all(info, 4, 0);
    lv_obj_clear_flag(info, LV_OBJ_FLAG_SCROLLABLE);

    _mv_lbl = lv_label_create(info);
    lv_label_set_text(_mv_lbl, "MV:(0,0) E:0 STL");
    lv_obj_set_style_text_color(_mv_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(_mv_lbl, LV_ALIGN_LEFT_MID, 6, 0);

    _sd_lbl = lv_label_create(info);
    lv_label_set_text(_sd_lbl, os_storage_is_mounted() ? "SD READY" : "NO SD");
    lv_obj_set_style_text_color(_sd_lbl, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(_sd_lbl, LV_ALIGN_RIGHT_MID, -6, 0);

    // Large touch-friendly bottom control dock (also driven by CardKB2 A / M / SPACE / ESC)
    lv_obj_t *dock = lv_obj_create(scr);
    lv_obj_set_size(dock, 308, 72);
    lv_obj_set_pos(dock, 6, 342);
    lv_obj_set_style_bg_color(dock, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_width(dock, 0, 0);
    lv_obj_set_style_radius(dock, 14, 0);
    lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *af_btn = lv_btn_create(dock);
    lv_obj_set_size(af_btn, 72, 42);
    lv_obj_set_style_bg_color(af_btn, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_radius(af_btn, 10, 0);
    lv_obj_t *af_b_lbl = lv_label_create(af_btn);
    lv_label_set_text(af_b_lbl, "AF");
    lv_obj_center(af_b_lbl);
    lv_obj_add_event_cb(af_btn, [](lv_event_t *e) {
        auto *self = static_cast<CameraAiApp *>(lv_event_get_user_data(e));
        self->_af_enabled = !self->_af_enabled;
        os_power_notify_activity();
    }, LV_EVENT_CLICKED, this);

    lv_obj_t *shutter = lv_btn_create(dock);
    lv_obj_set_size(shutter, 62, 62);
    lv_obj_set_style_bg_color(shutter, lv_color_hex(0xE2E8F0), 0);
    lv_obj_set_style_border_color(shutter, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_border_width(shutter, 3, 0);
    lv_obj_set_style_radius(shutter, 31, 0);
    lv_obj_add_event_cb(shutter, [](lv_event_t *e) {
        auto *self = static_cast<CameraAiApp *>(lv_event_get_user_data(e));
        self->captureShot();
    }, LV_EVENT_CLICKED, this);

    lv_obj_t *mv_btn = lv_btn_create(dock);
    lv_obj_set_size(mv_btn, 72, 42);
    lv_obj_set_style_bg_color(mv_btn, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_radius(mv_btn, 10, 0);
    lv_obj_t *mv_b_lbl = lv_label_create(mv_btn);
    lv_label_set_text(mv_b_lbl, "MV");
    lv_obj_center(mv_b_lbl);
    lv_obj_add_event_cb(mv_btn, [](lv_event_t *e) {
        auto *self = static_cast<CameraAiApp *>(lv_event_get_user_data(e));
        self->_mv_enabled = !self->_mv_enabled;
        os_power_notify_activity();
    }, LV_EVENT_CLICKED, this);

    _tick_timer = lv_timer_create([](lv_timer_t *t) {
        auto *self = static_cast<CameraAiApp *>(t->user_data);
        self->drainCardKb();
        self->stepFrame();
    }, 100, this);

    return true;
}

bool CameraAiApp::back()
{
    return notifyCoreClosed();
}

bool CameraAiApp::close()
{
    if (_tick_timer) {
        lv_timer_delete(_tick_timer);
        _tick_timer = nullptr;
    }
    os_camera_stop();
    if (_preview_buf) {
        heap_caps_free(_preview_buf);
        _preview_buf = nullptr;
    }
    _live_cam = false;
    _preview_img = nullptr;
    _viewfinder = nullptr;
    _reticle = nullptr;
    for (uint16_t i = 0; i < MV_COLS * MV_ROWS; i++) {
        _mv_labels[i] = nullptr;
    }
    _af_lbl = nullptr;
    _mv_lbl = nullptr;
    _mode_lbl = nullptr;
    _sd_lbl = nullptr;
    os_power_set_profile(OS_POWER_PROFILE_BALANCED);
    return true;
}

ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, CameraAiApp, APP_NAME, []() {
    return std::shared_ptr<CameraAiApp>(CameraAiApp::requestInstance(), [](CameraAiApp *) {});
})

} // namespace esp_brookesia::apps
