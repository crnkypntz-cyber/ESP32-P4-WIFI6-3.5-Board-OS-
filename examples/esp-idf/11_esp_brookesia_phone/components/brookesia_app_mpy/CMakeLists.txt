idf_component_register(
    SRCS
        "esp_brookesia_app_mpy.cpp"
        "assets/icon_mpy_64.c"
    INCLUDE_DIRS "."
    REQUIRES brookesia_core board_os lvgl
    WHOLE_ARCHIVE
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
