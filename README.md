# ESP32-P4-WIFI6-3.5 Board OS

Custom lightweight OS built on **ESP-Brookesia Phone** and **ESP-IDF v6.1.1** for the **ESP32-P4-WIFI6-Touch-LCD-3.5** development board (320 × 480 ST7796 SPI LCD, FT6336 touch, OV5647 MIPI-CSI camera, ES8311 audio, AXP2101 PMIC, ESP32-C6 Wi-Fi 6 / BLE over SDIO, MicroSD via SDIO 3.0).

## Repository Layout

- [`hardware/schematic/ESP32-P4-WIFI6-Touch-LCD-3.5-schematic.pdf`](hardware/schematic/ESP32-P4-WIFI6-Touch-LCD-3.5-schematic.pdf) — Board schematic.
- [`examples/esp-idf/11_esp_brookesia_phone/`](examples/esp-idf/11_esp_brookesia_phone/) — Active ESP-Brookesia phone OS starter project.
- [`examples/esp-idf/common/`](examples/esp-idf/common/) — Shared board (`lcd35`) and LVGL display/touch adapter (`lcd35_gui`) components required by the starter.
- [`examples/esp-idf/config/revision_profiles.cmake`](examples/esp-idf/config/revision_profiles.cmake) — ESP32-P4 silicon revision defaults (`rev3_x` default, `rev1_3` supported).

## Target Architecture & Constraints

- **Kernel**: Simplified FreeRTOS configuration tuned for low overhead and battery efficiency.
- **Memory budget**: **< 4 MB PSRAM** runtime target (with live heap/PSRAM telemetry).
- **UI**: ESP-Brookesia phone shell with LVGL 9 stylish dark theme, smooth transitions, and battery-aware refresh.
- **Storage**: MicroSD card support mounted at `/sdcard` (SDMMC / FATFS).
- **Camera App**: OV5647 capture pipeline design with **AI autofocus** (sharpness/contrast metric + lens/ISP focus loop) and **block-matching motion vector** calculations.
- **Apps**:
  - **MicroPython App Host** — sandboxed script runner loading apps from `/sdcard/apps`.
  - **SSH Client** — lightweight terminal client over Wi-Fi 6 (ESP32-C6 hosted SDIO).
- **Power**: Battery-efficient idle, tickless/dynamic frequency hooks, and backlight dimming.

## Build (ESP-IDF v6.1.1)

```bash
cd examples/esp-idf/11_esp_brookesia_phone
idf.py set-target esp32p4
idf.py build
```

For rev1.x silicon, pass `-DWAVESHARE_REVISION_PROFILE=rev1_3` to `idf.py`.
