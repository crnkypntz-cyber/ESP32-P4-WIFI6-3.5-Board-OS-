// SPDX-License-Identifier: Apache-2.0
#include "os_camera_ai.h"
#include <stdlib.h>

void os_cam_af_init(os_af_state_t *af, uint16_t start_pos)
{
    if (!af) {
        return;
    }
    af->lens_pos = (start_pos > 1023U) ? 1023U : start_pos;
    af->step_size = 64;
    af->direction = 1;
    af->best_score = 0.0f;
    af->last_score = 0.0f;
    af->locked = false;
}

float os_cam_compute_sharpness(const uint8_t *luma,
                               uint16_t width,
                               uint16_t height,
                               uint16_t roi_x,
                               uint16_t roi_y,
                               uint16_t roi_w,
                               uint16_t roi_h)
{
    if (!luma || width < 3 || height < 3 || roi_w < 3 || roi_h < 3) {
        return 0.0f;
    }

    uint16_t x0 = (roi_x < 1) ? 1 : roi_x;
    uint16_t y0 = (roi_y < 1) ? 1 : roi_y;
    uint16_t x1 = (uint16_t)(roi_x + roi_w);
    uint16_t y1 = (uint16_t)(roi_y + roi_h);
    if (x1 >= width) {
        x1 = (uint16_t)(width - 1);
    }
    if (y1 >= height) {
        y1 = (uint16_t)(height - 1);
    }
    if (x1 <= x0 || y1 <= y0) {
        return 0.0f;
    }

    double sum = 0.0;
    double sum_sq = 0.0;
    uint32_t count = 0;

    // 4-neighbor discrete Laplacian: 4*C - U - D - L - R
    for (uint16_t y = y0; y < y1; y++) {
        const uint32_t row = (uint32_t)y * width;
        for (uint16_t x = x0; x < x1; x++) {
            const uint32_t idx = row + x;
            int32_t lap = 4 * (int32_t)luma[idx]
                        - (int32_t)luma[idx - width]
                        - (int32_t)luma[idx + width]
                        - (int32_t)luma[idx - 1]
                        - (int32_t)luma[idx + 1];
            sum += (double)lap;
            sum_sq += (double)lap * (double)lap;
            count++;
        }
    }

    if (count == 0) {
        return 0.0f;
    }
    double mean = sum / (double)count;
    double var = (sum_sq / (double)count) - (mean * mean);
    return (var > 0.0) ? (float)var : 0.0f;
}

uint16_t os_cam_af_step(os_af_state_t *af, float score)
{
    if (!af) {
        return 0;
    }
    if (af->locked) {
        // Re-unlock if scene sharpness drops significantly
        if (af->best_score > 1.0f && score < af->best_score * 0.85f) {
            af->locked = false;
            af->step_size = 32;
        } else {
            af->last_score = score;
            return af->lens_pos;
        }
    }

    if (score >= af->best_score) {
        af->best_score = score;
    } else if (score < af->last_score * 0.96f) {
        // Passed peak: reverse direction and halve step size
        af->direction = (int8_t)(-af->direction);
        af->step_size = (int16_t)(af->step_size / 2);
        if (af->step_size < 4) {
            af->locked = true;
            af->last_score = score;
            return af->lens_pos;
        }
    }

    int32_t next_pos = (int32_t)af->lens_pos + (int32_t)af->direction * (int32_t)af->step_size;
    if (next_pos < 0) {
        next_pos = 0;
        af->direction = 1;
        af->step_size = (int16_t)(af->step_size / 2);
    } else if (next_pos > 1023) {
        next_pos = 1023;
        af->direction = -1;
        af->step_size = (int16_t)(af->step_size / 2);
    }
    if (af->step_size < 4) {
        af->locked = true;
    }

    af->lens_pos = (uint16_t)next_pos;
    af->last_score = score;
    return af->lens_pos;
}

void os_cam_compute_motion_vectors(const uint8_t *prev_luma,
                                   const uint8_t *curr_luma,
                                   uint16_t width,
                                   uint16_t height,
                                   uint16_t block_size,
                                   int8_t search_radius,
                                   os_motion_vec_t *vectors,
                                   os_motion_summary_t *summary)
{
    if (!summary) {
        return;
    }
    summary->global_dx = 0;
    summary->global_dy = 0;
    summary->energy = 0;
    summary->motion_detected = false;
    summary->cols = 0;
    summary->rows = 0;

    if (!prev_luma || !curr_luma || block_size == 0 || width < block_size || height < block_size) {
        return;
    }

    const uint16_t cols = (uint16_t)(width / block_size);
    const uint16_t rows = (uint16_t)(height / block_size);
    summary->cols = cols;
    summary->rows = rows;

    int32_t sum_dx = 0;
    int32_t sum_dy = 0;
    uint32_t total_energy = 0;
    uint32_t block_count = 0;

    for (uint16_t by = 0; by < rows; by++) {
        const uint16_t y0 = (uint16_t)(by * block_size);
        for (uint16_t bx = 0; bx < cols; bx++) {
            const uint16_t x0 = (uint16_t)(bx * block_size);

            int8_t best_dx = 0;
            int8_t best_dy = 0;
            uint32_t best_sad = 0;
            for (uint16_t py = 0; py < block_size; py++) {
                const uint8_t *curr_row = &curr_luma[(uint32_t)(y0 + py) * width + x0];
                const uint8_t *prev_row = &prev_luma[(uint32_t)(y0 + py) * width + x0];
                for (uint16_t px = 0; px < block_size; px++) {
                    best_sad += (uint32_t)abs((int)curr_row[px] - (int)prev_row[px]);
                }
            }

            if (best_sad > 0) {
                for (int8_t dy = (int8_t)(-search_radius); dy <= search_radius; dy++) {
                    int32_t ref_y0 = (int32_t)y0 + dy;
                    if (ref_y0 < 0 || (ref_y0 + block_size) > height) {
                        continue;
                    }
                    for (int8_t dx = (int8_t)(-search_radius); dx <= search_radius; dx++) {
                        if (dx == 0 && dy == 0) {
                            continue;
                        }
                        int32_t ref_x0 = (int32_t)x0 + dx;
                        if (ref_x0 < 0 || (ref_x0 + block_size) > width) {
                            continue;
                        }
                        uint32_t sad = 0;
                        for (uint16_t py = 0; py < block_size; py++) {
                            const uint8_t *curr_row = &curr_luma[(uint32_t)(y0 + py) * width + x0];
                            const uint8_t *prev_row = &prev_luma[(uint32_t)(ref_y0 + py) * width + ref_x0];
                            for (uint16_t px = 0; px < block_size; px++) {
                                sad += (uint32_t)abs((int)curr_row[px] - (int)prev_row[px]);
                            }
                            if (sad >= best_sad) {
                                break;
                            }
                        }
                        if (sad < best_sad) {
                            best_sad = sad;
                            best_dx = dx;
                            best_dy = dy;
                        }
                    }
                }
            }

            if (vectors) {
                const uint32_t vidx = (uint32_t)by * cols + bx;
                vectors[vidx].dx = best_dx;
                vectors[vidx].dy = best_dy;
                vectors[vidx].sad = (best_sad > UINT16_MAX) ? UINT16_MAX : (uint16_t)best_sad;
            }
            sum_dx += best_dx;
            sum_dy += best_dy;
            total_energy += (uint32_t)(abs(best_dx) + abs(best_dy));
            block_count++;
        }
    }

    if (block_count > 0) {
        summary->global_dx = (int16_t)(sum_dx / (int32_t)block_count);
        summary->global_dy = (int16_t)(sum_dy / (int32_t)block_count);
        summary->energy = total_energy;
        summary->motion_detected = (total_energy >= (block_count * 2U));
    }
}
