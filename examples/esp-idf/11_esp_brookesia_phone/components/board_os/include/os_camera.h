// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize and start streaming from the onboard OV5647 MIPI-CSI camera via
 * esp_board_manager + esp_video V4L2 (2 mmap RGB565 buffers, tuned for <4 MiB PSRAM).
 * Returns ESP_OK if live camera started; returns error gracefully if sensor is absent.
 */
esp_err_t os_camera_start(void);

/**
 * Stop streaming and release camera V4L2 buffers & board device.
 */
void os_camera_stop(void);

/**
 * True if OV5647 MIPI-CSI stream is active.
 */
bool os_camera_is_live(void);

/**
 * Native negotiated capture dimensions (e.g. 800x640).
 */
void os_camera_get_resolution(uint16_t *width, uint16_t *height);

/**
 * Dequeue the latest RGB565 frame from V4L2 (non-blocking / short wait),
 * optionally nearest-neighbor downscale it into `preview_rgb565` (prev_w x prev_h),
 * and extract BT.601 8-bit luma into `luma_out` (luma_w x luma_h) for AI AF & motion vectors.
 * Returns true if a real camera frame was grabbed.
 */
bool os_camera_grab_frame(uint16_t *preview_rgb565,
                          uint16_t prev_w,
                          uint16_t prev_h,
                          uint8_t *luma_out,
                          uint16_t luma_w,
                          uint16_t luma_h);

/**
 * Capture the next real frame (or encode the most recently buffered RGB565 frame)
 * as JPEG using espressif/esp_new_jpeg and write it to `path` (e.g. /sdcard/dcim/IMG_0001.jpg).
 * Output JPEG buffer is transiently allocated and freed immediately after saving.
 */
esp_err_t os_camera_save_jpeg(const char *path,
                              uint8_t quality,
                              size_t *out_bytes);

/**
 * Build the next sequential JPEG path in /sdcard/dcim/IMG_XXXX.jpg.
 */
esp_err_t os_camera_next_dcim_path(char *out_path, size_t out_size, uint32_t *seq_inout);

#ifdef __cplusplus
}
#endif
