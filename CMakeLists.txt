# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The flags of the language picker, the style sheet and the background reef are the
# shared web design in the brand repository (web/ is GPL-3.0-or-later), which also
# holds the logo (not GPL, see its TRADEMARKS.md). The device repository has it as
# Git submodule brand/; another place: set LGAL_BRAND_DIR before project() or with
# idf.py -DLGAL_BRAND_DIR=<path>.
if(NOT DEFINED LGAL_BRAND_DIR)
    idf_build_get_property(project_dir PROJECT_DIR)
    set(LGAL_BRAND_DIR "${project_dir}/brand")
endif()
set(flags_js "${LGAL_BRAND_DIR}/web/flags.js")
# the early requirements pass does not see the device's variables: check only in the build
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT EXISTS "${flags_js}")
    message(FATAL_ERROR "${LGAL_BRAND_DIR} is empty: run 'git submodule update --init' (or clone with --recursive)")
endif()

idf_component_register(
    SRCS
        "src/led.cpp"
        "src/button.cpp"
        "src/device.cpp"
        "src/device_name.cpp"
        "src/settings.cpp"
        "src/logbuf.cpp"
        "src/net.cpp"
        "src/http.cpp"
        "src/query.cpp"
        "src/sysapi.cpp"
        "src/ota.cpp"
        "src/ota_manifest.cpp"
        "src/ota_image.cpp"
        "src/json.cpp"
        "src/json_reader.cpp"
        "src/sha256.cpp"
        "src/entropy.cpp"
        "src/events.cpp"
        "src/auth_core.cpp"
        "src/auth.cpp"
        "src/net_config.cpp"
        "src/mqtt_config.cpp"
        "src/mqtt.cpp"
        "src/ha_core.cpp"
        "src/ha.cpp"
        "src/netapi.cpp"
        "src/dns_reply.cpp"
        "src/captive.cpp"
        "src/setup.cpp"
        "src/ws_core.cpp"
        "src/ws.cpp"
        "src/posix_tz.cpp"
        "src/timesync.cpp"
        "src/i2c_bus.cpp"
        "src/rtc_core.cpp"
        "src/rtc.cpp"
        "src/rtc_trim_core.cpp"
        "src/rtc_trim.cpp"
        "src/supply_core.cpp"
        "src/supply.cpp"
        "src/emergency.cpp"
        "src/start.cpp"
        "src/webfiles_core.cpp"
        "src/webfiles.cpp"
    INCLUDE_DIRS "include"
    EMBED_TXTFILES "www/recovery.html" "www/i18n.js" "${flags_js}" "www/login.html" "www/setup.html"
    REQUIRES
        bootloader_support
        esp_adc
        esp_bootloader_format
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        esp_driver_spi
        esp_eth
        esp_netif
        esp_event
        esp_wifi
        esp_http_server
        esp_http_client
        esp_app_format
        app_update
        esp_partition
        espcoredump
        nvs_flash
        mbedtls
        esp-tls
        mqtt
        esp_timer
        spi_flash
        log
        lwip
)

# Files of the web pages (lgal/webfiles.h), packed into one block: the shared design, the icons and
# the time zones of the setup wizard, for a device with a web UI (CONFIG_LGAL_WEB_UI_DIR) also the
# start page and the shared modules (www/ui, served as core/) with those of the optional parts it uses
# (LGAL_OPTIONAL, see cmake/device.cmake), its own files and the license texts it shows
idf_build_get_property(python PYTHON)
idf_build_get_property(project_dir PROJECT_DIR)
set(pack "${COMPONENT_DIR}/tools/pack_web.py")
get_filename_component(brand "${LGAL_BRAND_DIR}" ABSOLUTE BASE_DIR "${COMPONENT_DIR}")
set(css "${brand}/web/lgal.css")
set(reef "${brand}/web/reef.js")
set(logo "${brand}/logo/lgal-plaque.svg")
set(icon "${COMPONENT_DIR}/www/icon.svg")
set(touch_icon "${COMPONENT_DIR}/www/apple-touch-icon.png")
set(zones "${COMPONENT_DIR}/www/ui/lib/zones.js")
set(web_files "lgal.css=${css}" "lib/reef.js=${reef}" "logo.svg=${logo}" "icon.svg=${icon}"
              "apple-touch-icon.png=${touch_icon}" "core/lib/zones.js=${zones}")
set(web_sources "${css}" "${reef}" "${logo}" "${icon}" "${touch_icon}" "${zones}")
if(CONFIG_LGAL_WEB_UI_DIR)
    get_filename_component(web_ui "${CONFIG_LGAL_WEB_UI_DIR}" ABSOLUTE BASE_DIR "${project_dir}")
    set(gpl "${COMPONENT_DIR}/LICENSE")
    set(notices "${project_dir}/THIRD-PARTY-NOTICES.txt")
    foreach(file app.js style.css)
        if(NOT EXISTS "${web_ui}/${file}")
            message(FATAL_ERROR "CONFIG_LGAL_WEB_UI_DIR: there is no ${web_ui}/${file}")
        endif()
    endforeach()
    if(NOT EXISTS "${notices}")
        message(FATAL_ERROR "${notices} is missing: write it with tools/third_party_notices.py")
    endif()
    set(index "${COMPONENT_DIR}/www/index.html")
    set(web_core "${COMPONENT_DIR}/www/ui")
    file(GLOB_RECURSE web_ui_files CONFIGURE_DEPENDS "${web_core}/*" "${web_ui}/*")
    list(APPEND web_files "index.html=${index}" "core/=${web_core}" "licenses/gpl-3.0.txt=${gpl}"
                          "licenses/third-party.txt=${notices}" "./=${web_ui}")
    list(APPEND web_sources "${index}" "${gpl}" "${notices}" ${web_ui_files})
    foreach(part IN LISTS LGAL_OPTIONAL)
        set(web_part "${COMPONENT_DIR}/optional/${part}/www")
        if(IS_DIRECTORY "${web_part}")
            file(GLOB_RECURSE web_part_files CONFIGURE_DEPENDS "${web_part}/*")
            list(APPEND web_files "core/=${web_part}")
            list(APPEND web_sources ${web_part_files})
        endif()
    endforeach()
endif()
set(web_bin "${CMAKE_CURRENT_BINARY_DIR}/web_files.bin")
# the list changes when a file is removed, which no time stamp shows
file(GENERATE OUTPUT "${web_bin}.txt" CONTENT "${web_sources}")
add_custom_command(
    OUTPUT "${web_bin}"
    COMMAND "${python}" "${pack}" "${web_bin}" ${web_files}
    DEPENDS "${pack}" "${web_bin}.txt" ${web_sources}
    VERBATIM)
target_add_binary_data(${COMPONENT_LIB} "${web_bin}" BINARY)

# Content Security Policy of the pages (http::page_headers) with the hashes of the scripts in them
set(csp "${COMPONENT_DIR}/tools/csp.py")
set(csp_h "${CMAKE_CURRENT_BINARY_DIR}/lgal_csp.h")
set(pages index login recovery setup)
list(TRANSFORM pages PREPEND "${COMPONENT_DIR}/www/")
list(TRANSFORM pages APPEND ".html")
add_custom_command(
    OUTPUT "${csp_h}"
    COMMAND "${python}" "${csp}" "${csp_h}" ${pages}
    DEPENDS "${csp}" ${pages}
    VERBATIM)
target_sources(${COMPONENT_LIB} PRIVATE "${csp_h}")
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

# Board descriptor in the image (lgal/ota_image.h): keep it although nothing
# references it
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u lgal_board_desc")

# Temporary, until espressif/mdns answers the question for an IPv6 address itself
include("${COMPONENT_DIR}/patches/mdns.cmake")
