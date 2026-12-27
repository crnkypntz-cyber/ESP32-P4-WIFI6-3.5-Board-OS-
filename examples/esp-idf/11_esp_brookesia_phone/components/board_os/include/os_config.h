// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stddef.h>
#include <stdint.h>

// Hard runtime PSRAM ceiling required by OS design constraints (4 MiB)
#define OS_PSRAM_BUDGET_BYTES      (4U * 1024U * 1024U)
#define OS_MPY_HEAP_BUDGET_BYTES   (512U * 1024U)
#define OS_SSH_TERM_RING_BYTES     (8U * 1024U)

// MicroSD directory layout
#define OS_SD_MOUNT_POINT          "/sdcard"
#define OS_SD_APPS_DIR             OS_SD_MOUNT_POINT "/apps"
#define OS_SD_DCIM_DIR             OS_SD_MOUNT_POINT "/dcim"
#define OS_SD_SSH_DIR              OS_SD_MOUNT_POINT "/ssh"
#define OS_SD_CONFIG_DIR           OS_SD_MOUNT_POINT "/config"

// Battery & UI timing defaults
#define OS_UI_REFR_PERIOD_MS       33U
#define OS_IDLE_DIM_TIMEOUT_MS     30000U
#define OS_IDLE_OFF_TIMEOUT_MS     120000U

// Camera AI defaults (downsampled luma frame = 160x120 = 19.2 KiB)
#define OS_CAM_AI_WIDTH            160U
#define OS_CAM_AI_HEIGHT           120U
#define OS_CAM_AI_BLOCK_SIZE       16U
#define OS_CAM_AI_SEARCH_RADIUS    4
