// SPDX-License-Identifier: Apache-2.0
#include "os_camera.h"
#include "os_config.h"
#include "os_storage.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_board_manager_includes.h"
#include "esp_heap_caps.h"
#include "esp_jpeg_enc.h"
#include "esp_log.h"
#include "linux/videodev2.h"

static const char *TAG = "os_camera";

#define OS_CAM_BUF_COUNT   2U

typedef struct {
    void *ptr;
    size_t len;
} cam_mmap_buf_t;

static bool s_board_cam_inited = false;
static bool s_streaming = false;
static int s_fd = -1;
static uint16_t s_width = 0;
static uint16_t s_height = 0;
static uint32_t s_pixfmt = 0;
static cam_mmap_buf_t s_bufs[OS_CAM_BUF_COUNT] = {};
static uint32_t s_buf_count = 0;

static inline uint8_t rgb565_to_luma(uint16_t px)
{
    uint32_t r = ((px >> 11) & 0x1FU) * 255U / 31U;
    uint32_t g = ((px >> 5) & 0x3FU) * 255U / 63U;
    uint32_t b = (px & 0x1FU) * 255U / 31U;
    return (uint8_t)((77U * r + 150U * g + 29U * b) >> 8);
}

static void release_v4l2(void)
{
    if (s_fd >= 0) {
        if (s_streaming) {
            int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            ioctl(s_fd, VIDIOC_STREAMOFF, &type);
            s_streaming = false;
        }
        for (uint32_t i = 0; i < s_buf_count; i++) {
            if (s_bufs[i].ptr && s_bufs[i].ptr != MAP_FAILED) {
                munmap(s_bufs[i].ptr, s_bufs[i].len);
            }
            s_bufs[i].ptr = NULL;
            s_bufs[i].len = 0;
        }
        s_buf_count = 0;
        close(s_fd);
        s_fd = -1;
    }
    if (s_board_cam_inited) {
        esp_board_manager_deinit_device_by_name(ESP_BOARD_DEVICE_NAME_CAMERA);
        s_board_cam_inited = false;
    }
    s_width = 0;
    s_height = 0;
    s_pixfmt = 0;
}

esp_err_t os_camera_start(void)
{
    if (s_streaming) {
        return ESP_OK;
    }

    esp_err_t ret = esp_board_manager_init_device_by_name(ESP_BOARD_DEVICE_NAME_CAMERA);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "OV5647 camera init failed (%s) - falling back to demo pattern", esp_err_to_name(ret));
        return ret;
    }
    s_board_cam_inited = true;

    dev_camera_handle_t *cam_handle = NULL;
    ret = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_CAMERA, (void **)&cam_handle);
    if (ret != ESP_OK || !cam_handle || !cam_handle->dev_path) {
        ESP_LOGW(TAG, "Failed to get camera device handle");
        release_v4l2();
        return ESP_FAIL;
    }

    s_fd = open(cam_handle->dev_path, O_RDWR | O_NONBLOCK);
    if (s_fd < 0) {
        ESP_LOGW(TAG, "open(%s) failed: errno=%d", cam_handle->dev_path, errno);
        release_v4l2();
        return ESP_FAIL;
    }

    // Negotiate RGB565 (little-endian) at sensor's default resolution (e.g., 800x640)
    struct v4l2_format fmt = {};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(s_fd, VIDIOC_G_FMT, &fmt) != 0) {
        ESP_LOGW(TAG, "VIDIOC_G_FMT failed: errno=%d", errno);
        release_v4l2();
        return ESP_FAIL;
    }
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_RGB565;
    if (ioctl(s_fd, VIDIOC_S_FMT, &fmt) != 0) {
        ESP_LOGW(TAG, "VIDIOC_S_FMT RGB565 failed: errno=%d", errno);
        release_v4l2();
        return ESP_FAIL;
    }

    s_width = (uint16_t)fmt.fmt.pix.width;
    s_height = (uint16_t)fmt.fmt.pix.height;
    s_pixfmt = fmt.fmt.pix.pixelformat;

    // Request exactly 2 mmap buffers to stay comfortably under 4 MiB PSRAM budget
    struct v4l2_requestbuffers req = {};
    req.count = OS_CAM_BUF_COUNT;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (ioctl(s_fd, VIDIOC_REQBUFS, &req) != 0 || req.count == 0) {
        ESP_LOGW(TAG, "VIDIOC_REQBUFS failed: errno=%d count=%u", errno, (unsigned)req.count);
        release_v4l2();
        return ESP_FAIL;
    }
    s_buf_count = (req.count > OS_CAM_BUF_COUNT) ? OS_CAM_BUF_COUNT : req.count;

    for (uint32_t i = 0; i < s_buf_count; i++) {
        struct v4l2_buffer buf = {};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (ioctl(s_fd, VIDIOC_QUERYBUF, &buf) != 0) {
            ESP_LOGW(TAG, "VIDIOC_QUERYBUF(%u) failed: errno=%d", (unsigned)i, errno);
            release_v4l2();
            return ESP_FAIL;
        }
        s_bufs[i].ptr = mmap(NULL, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, s_fd, buf.m.offset);
        s_bufs[i].len = buf.length;
        if (s_bufs[i].ptr == MAP_FAILED) {
            ESP_LOGW(TAG, "mmap(%u) failed: errno=%d", (unsigned)i, errno);
            release_v4l2();
            return ESP_FAIL;
        }
        if (ioctl(s_fd, VIDIOC_QBUF, &buf) != 0) {
            ESP_LOGW(TAG, "VIDIOC_QBUF(%u) failed: errno=%d", (unsigned)i, errno);
            release_v4l2();
            return ESP_FAIL;
        }
    }

    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(s_fd, VIDIOC_STREAMON, &type) != 0) {
        ESP_LOGW(TAG, "VIDIOC_STREAMON failed: errno=%d", errno);
        release_v4l2();
        return ESP_FAIL;
    }

    s_streaming = true;
    ESP_LOGI(TAG, "OV5647 MIPI-CSI live: %ux%u RGB565 (%u mmap bufs, %u KiB total)",
             (unsigned)s_width, (unsigned)s_height,
             (unsigned)s_buf_count,
             (unsigned)((s_bufs[0].len * s_buf_count) / 1024U));
    return ESP_OK;
}

void os_camera_stop(void)
{
    if (!s_streaming && !s_board_cam_inited && s_fd < 0) {
        return;
    }
    release_v4l2();
    ESP_LOGI(TAG, "OV5647 MIPI-CSI stopped");
}

bool os_camera_is_live(void)
{
    return s_streaming;
}

void os_camera_get_resolution(uint16_t *width, uint16_t *height)
{
    if (width) *width = s_width;
    if (height) *height = s_height;
}

bool os_camera_grab_frame(uint16_t *preview_rgb565,
                          uint16_t prev_w,
                          uint16_t prev_h,
                          uint8_t *luma_out,
                          uint16_t luma_w,
                          uint16_t luma_h)
{
    if (!s_streaming || s_fd < 0 || s_width == 0 || s_height == 0) {
        return false;
    }

    struct v4l2_buffer buf = {};
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    if (ioctl(s_fd, VIDIOC_DQBUF, &buf) != 0) {
        return false;
    }

    if (buf.index < s_buf_count && s_bufs[buf.index].ptr) {
        const uint16_t *src = (const uint16_t *)s_bufs[buf.index].ptr;

        if (preview_rgb565 && prev_w > 0 && prev_h > 0) {
            for (uint16_t dy = 0; dy < prev_h; dy++) {
                uint32_t sy = ((uint32_t)dy * s_height) / prev_h;
                const uint16_t *srow = src + sy * s_width;
                uint16_t *drow = preview_rgb565 + (uint32_t)dy * prev_w;
                for (uint16_t dx = 0; dx < prev_w; dx++) {
                    uint32_t sx = ((uint32_t)dx * s_width) / prev_w;
                    drow[dx] = srow[sx];
                }
            }
        }

        if (luma_out && luma_w > 0 && luma_h > 0) {
            for (uint16_t dy = 0; dy < luma_h; dy++) {
                uint32_t sy = ((uint32_t)dy * s_height) / luma_h;
                const uint16_t *srow = src + sy * s_width;
                uint8_t *drow = luma_out + (uint32_t)dy * luma_w;
                for (uint16_t dx = 0; dx < luma_w; dx++) {
                    uint32_t sx = ((uint32_t)dx * s_width) / luma_w;
                    drow[dx] = rgb565_to_luma(srow[sx]);
                }
            }
        }
    }

    // Re-queue immediately so hardware capture continues uninterrupted
    ioctl(s_fd, VIDIOC_QBUF, &buf);
    return true;
}

esp_err_t os_camera_save_jpeg(const char *path,
                              uint8_t quality,
                              size_t *out_bytes)
{
    if (out_bytes) *out_bytes = 0;
    if (!path || path[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    if (!os_storage_is_mounted()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_streaming || s_fd < 0 || s_width == 0 || s_height == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    // Hold a dequeued buffer across JPEG encode so DMA cannot overwrite it mid-encode
    struct v4l2_buffer buf = {};
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    bool dequeued = false;
    for (int retry = 0; retry < 10; retry++) {
        if (ioctl(s_fd, VIDIOC_DQBUF, &buf) == 0) {
            dequeued = true;
            break;
        }
        if (errno != EAGAIN) {
            break;
        }
        usleep(5000);
    }
    if (!dequeued || buf.index >= s_buf_count || !s_bufs[buf.index].ptr) {
        ESP_LOGW(TAG, "Failed to dequeue frame for JPEG capture");
        if (dequeued) {
            ioctl(s_fd, VIDIOC_QBUF, &buf);
        }
        return ESP_ERR_INVALID_STATE;
    }

    const uint8_t *in_buf = (const uint8_t *)s_bufs[buf.index].ptr;
    const int in_size = (int)(s_width * s_height * 2U);
    uint32_t bytesused = buf.bytesused ? buf.bytesused : (uint32_t)s_bufs[buf.index].len;
    if (bytesused < (uint32_t)in_size) {
        ioctl(s_fd, VIDIOC_QBUF, &buf);
        return ESP_ERR_INVALID_SIZE;
    }

    // Transient JPEG output buffer (freed immediately after writing to SD)
    const int out_cap = 160 * 1024;
    uint8_t *out_buf = (uint8_t *)heap_caps_malloc((size_t)out_cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!out_buf) {
        out_buf = (uint8_t *)malloc((size_t)out_cap);
    }
    if (!out_buf) {
        ESP_LOGE(TAG, "Failed to allocate %d byte JPEG output buffer", out_cap);
        ioctl(s_fd, VIDIOC_QBUF, &buf);
        return ESP_ERR_NO_MEM;
    }

    jpeg_enc_config_t cfg = DEFAULT_JPEG_ENC_CONFIG();
    cfg.width = s_width;
    cfg.height = s_height;
    cfg.src_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    cfg.subsampling = JPEG_SUBSAMPLE_420;
    cfg.quality = (quality < 10) ? 10 : ((quality > 95) ? 95 : quality);
    cfg.rotate = JPEG_ROTATE_0D;
    cfg.task_enable = false;

    jpeg_enc_handle_t enc = NULL;
    jpeg_error_t jerr = jpeg_enc_open(&cfg, &enc);
    if (jerr != JPEG_ERR_OK || !enc) {
        ESP_LOGE(TAG, "jpeg_enc_open failed: %d", (int)jerr);
        free(out_buf);
        ioctl(s_fd, VIDIOC_QBUF, &buf);
        return ESP_FAIL;
    }

    int jpeg_len = 0;
    jerr = jpeg_enc_process(enc, in_buf, in_size, out_buf, out_cap, &jpeg_len);
    jpeg_enc_close(enc);
    // Frame bytes are now encoded in out_buf; immediately return buffer to V4L2 ring
    ioctl(s_fd, VIDIOC_QBUF, &buf);

    if (jerr != JPEG_ERR_OK || jpeg_len <= 0) {
        ESP_LOGE(TAG, "jpeg_enc_process failed: %d len=%d", (int)jerr, jpeg_len);
        free(out_buf);
        return ESP_FAIL;
    }

    os_storage_ensure_dirs();
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        ESP_LOGE(TAG, "fopen(%s) failed: errno=%d", path, errno);
        free(out_buf);
        return ESP_FAIL;
    }
    size_t written = fwrite(out_buf, 1, (size_t)jpeg_len, fp);
    int ferr = ferror(fp);
    int cerr = fclose(fp);
    free(out_buf);

    if (written != (size_t)jpeg_len || ferr != 0 || cerr != 0) {
        ESP_LOGE(TAG, "Write error to %s (%u/%d, ferr=%d, cerr=%d)",
                 path, (unsigned)written, jpeg_len, ferr, cerr);
        return ESP_FAIL;
    }

    if (out_bytes) *out_bytes = written;
    ESP_LOGI(TAG, "Saved JPEG %s (%u bytes, %ux%u q=%u)",
             path, (unsigned)written, (unsigned)s_width, (unsigned)s_height, (unsigned)cfg.quality);
    return ESP_OK;
}

esp_err_t os_camera_next_dcim_path(char *out_path, size_t out_size, uint32_t *seq_inout)
{
    if (!out_path || out_size < 32 || !seq_inout) {
        return ESP_ERR_INVALID_ARG;
    }
    struct stat st = {};
    for (uint32_t tries = 0; tries < 9999; tries++) {
        uint32_t n = (*seq_inout)++;
        snprintf(out_path, out_size, OS_SD_DCIM_DIR "/IMG_%04u.jpg", (unsigned)n);
        if (stat(out_path, &st) != 0) {
            return ESP_OK;
        }
    }
    return ESP_ERR_NOT_FOUND;
}
