// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int8_t dx;
    int8_t dy;
    uint16_t sad;
} os_motion_vec_t;

typedef struct {
    int16_t global_dx;
    int16_t global_dy;
    uint32_t energy;
    bool motion_detected;
    uint16_t cols;
    uint16_t rows;
} os_motion_summary_t;

typedef struct {
    uint16_t lens_pos;      // 0..1023 logical actuator position
    int16_t step_size;
    int8_t direction;       // +1 or -1
    float best_score;
    float last_score;
    bool locked;
} os_af_state_t;

/**
 * Initialize autofocus controller state.
 */
void os_cam_af_init(os_af_state_t *af, uint16_t start_pos);

/**
 * Compute discrete Laplacian sharpness variance over an ROI of an 8-bit luma frame.
 * Pure fixed-memory math, zero dynamic allocation.
 */
float os_cam_compute_sharpness(const uint8_t *luma,
                               uint16_t width,
                               uint16_t height,
                               uint16_t roi_x,
                               uint16_t roi_y,
                               uint16_t roi_w,
                               uint16_t roi_h);

/**
 * Advance the AI/contrast hill-climbing autofocus loop by one frame score.
 * Returns the next target lens position (0..1023).
 */
uint16_t os_cam_af_step(os_af_state_t *af, float score);

/**
 * Compute block-matching motion vectors (SAD) between prev and curr 8-bit luma frames.
 * If vectors != NULL, writes (width / block_size) * (height / block_size) entries.
 */
void os_cam_compute_motion_vectors(const uint8_t *prev_luma,
                                   const uint8_t *curr_luma,
                                   uint16_t width,
                                   uint16_t height,
                                   uint16_t block_size,
                                   int8_t search_radius,
                                   os_motion_vec_t *vectors,
                                   os_motion_summary_t *summary);

#ifdef __cplusplus
}
#endif
