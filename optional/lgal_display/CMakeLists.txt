# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

idf_component_register(
    SRCS
        "src/display.cpp"
        "src/panel.cpp"
        "src/keys.cpp"
        "src/light.cpp"
        "src/language.cpp"
        "src/look.cpp"
        "src/pictures.cpp"
        "src/fonts/lgal_font_16.c"
        "src/fonts/lgal_font_20.c"
        "src/fonts/lgal_font_26.c"
        "src/fonts/lgal_font_44.c"
        "src/fonts/lgal_font_120.c"
        "src/fonts/lgal_font_zh_16.c"
        "src/fonts/lgal_font_zh_20.c"
        "src/fonts/lgal_font_zh_26.c"
    INCLUDE_DIRS "include"
    REQUIRES lgal_core lvgl esp_driver_gpio esp_driver_spi esp_http_server
    PRIV_REQUIRES esp_app_format esp_driver_ledc esp_lcd esp_lcd_st7796 esp_netif esp_timer
)

lgal_display_texts("${COMPONENT_DIR}/lang" "lgal::display" "display_texts")

# The logo of the first picture comes from the brand repository (LGAL_BRAND_DIR, see lgal_core)
idf_build_get_property(python PYTHON)
if(NOT DEFINED LGAL_BRAND_DIR)
    idf_build_get_property(project_dir PROJECT_DIR)
    set(LGAL_BRAND_DIR "${project_dir}/brand")
endif()
set(logo "${LGAL_BRAND_DIR}/export/lgal-plaque-256.png")
set(logo_c "${CMAKE_CURRENT_BINARY_DIR}/logo.c")
add_custom_command(
    OUTPUT "${logo_c}"
    COMMAND "${python}" "${COMPONENT_DIR}/tools/logo.py" "${logo}" 160 08131c "${logo_c}"
    DEPENDS "${COMPONENT_DIR}/tools/logo.py" "${logo}"
    VERBATIM)
target_sources(${COMPONENT_LIB} PRIVATE "${logo_c}")
