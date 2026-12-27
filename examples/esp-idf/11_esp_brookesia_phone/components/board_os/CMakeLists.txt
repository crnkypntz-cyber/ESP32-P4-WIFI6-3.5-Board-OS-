idf_component_register(
    SRCS
        "os_storage.c"
        "os_power.c"
        "os_input.c"
        "os_camera.c"
        "os_camera_ai.c"
        "os_mpy_host.c"
        "os_ssh.c"
    INCLUDE_DIRS "include"
    REQUIRES lcd35 esp_timer freertos esp_driver_i2c esp_board_manager espressif__esp_video espressif__esp_new_jpeg
)
