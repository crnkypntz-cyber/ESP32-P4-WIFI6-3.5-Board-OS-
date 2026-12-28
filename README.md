# ESP32-P4-WIFI6-3.5 Board OS

*Untested* Custom lightweight OS built on **ESP-Brookesia Phone** and **ESP-IDF v6.1.1** for the **ESP32-P4-WIFI6-Touch-LCD-3.5** development board (320 × 480 ST7796 SPI LCD, FT6336 touch, OV5647 MIPI-CSI camera, ES8311 audio, AXP2101 PMIC, ESP32-C6 Wi-Fi 6 / BLE over SDIO, MicroSD via SDIO 3.0). *Updates coming after I get the board*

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
- **Input (Touch-only / CardKB2)**: Auto-probes M5Stack CardKB2 on shared I2C (`0x5F`) at boot. Runs in **hybrid keyboard+touch** mode when present (auto-hides on-screen keyboard in SSH, enables camera shortcuts) or **touch-only** mode when absent (shows compact on-screen keyboard & large touch controls).
- **Apps**:
  - **Camera AI App** (`components/brookesia_app_camera/`) — live viewfinder with Laplacian AI autofocus reticle, tap-to-focus, block-matching motion vector overlay, MicroSD `/sdcard/dcim` capture counter, and CardKB2 shortcuts (`SPACE`/`ENTER` shoot, `A` toggle AF, `M` toggle MV, arrows move AF ROI, `ESC` exit).
  - **SSH Client App** (`components/brookesia_app_ssh/`) — ring-buffered terminal UI with adaptive CardKB2/touch keyboard, quick-key toolbar (`ESC`, `TAB`, `^C`, `KB`, `CLR`), host profile input, and `/sdcard/ssh` integration.
  - **MicroPython Apps (`PyApps`)** (`components/brookesia_app_mpy/`) — launcher/browser scanning `/sdcard/apps` for `.py`/`.mpy` scripts with 512 KiB VM arena budget and silicon/input status.
- **Power**: Battery-efficient `100 Hz` FreeRTOS tick, 30 FPS LVGL refresh, and idle backlight auto-off with global touch wake (`CONFIG_PM_ENABLE=n` / tickless idle deferred until post-bring-up wake locks).

## Alpha Release Flashing (`v0.1.0-alpha.1`)

Download the matching merged binary from [`firmware/alpha/`](firmware/alpha/) or the GitHub Releases page and flash at offset `0x0`:

```bash
# ESP32-P4 v3.x silicon (default)
python -m esptool --chip esp32p4 -b 460800 --before default-reset --after hard-reset \
  write-flash --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 ESP32-P4-WIFI6-3.5-OS-v0.1.0-alpha.1-rev3_x-merged.bin

# ESP32-P4 v1.x silicon (e.g. V1.3 boards)
python -m esptool --chip esp32p4 -b 460800 --before default-reset --after hard-reset \
  write-flash --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 ESP32-P4-WIFI6-3.5-OS-v0.1.0-alpha.1-rev1_3-merged.bin
```

## Build (ESP-IDF v6.1.1)

One-time board manager setup:

```bash
cd examples/esp-idf/11_esp_brookesia_phone
python -m pip install --upgrade esp-bmgr-assist
idf.py bmgr -b esp32_p4_wifi6_touch_lcd_3_5
```

Build for **v3.x silicon** (`rev3_x`, default):

```bash
idf.py -B build-rev3_x -DSDKCONFIG=sdkconfig.rev3_x -DWAVESHARE_REVISION_PROFILE=rev3_x build
```

Build for **v1.x silicon** (`rev1_3`, e.g. V1.3 boards):

```bash
idf.py -B build-rev1_3 -DSDKCONFIG=sdkconfig.rev1_3 -DWAVESHARE_REVISION_PROFILE=rev1_3 build
```

Both builds share the same codebase and automatically select the matching `CONFIG_ESP32P4_REV_MIN_*` and `CONFIG_ESP32P4_SELECTS_REV_LESS_V3` flags via [`examples/esp-idf/config/revision_profiles.cmake`](examples/esp-idf/config/revision_profiles.cmake).
