idf_component_register(
    SRCS "waveshare_rgb_lcd_port.c" "main.c" "lvgl_port.c"
         "ui/ui_common.c"
         "ui/ui_fonts.c"
         "ui/ui_main_menu.c"
         "ui/ui_params.c"
         "ui/ui_experiment.c"
         "ui/ui_result.c"
         "ui/fonts/ui_cjk_16.c"
         "comm/rs485_comm.c"
    INCLUDE_DIRS "." "ui" "comm" "ui/fonts"
    REQUIRES nvs_flash)

idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
