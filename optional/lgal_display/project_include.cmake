# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# LVGL takes its settings from conf/lv_conf.h, the same as on a computer (host/), not from Kconfig
idf_build_set_property(COMPILE_OPTIONS "-I${CMAKE_CURRENT_LIST_DIR}/conf" APPEND)

# Texts of pictures, for the CMakeLists.txt of a component after its idf_component_register(): the files
# <code>.json in the folder lang become <name>.h with text() in the C++ namespace space (tools/texts.py).
# Those that every device has are in display_texts.h, for the pictures of the device as well.
function(lgal_display_texts lang space name)
    idf_build_get_property(python PYTHON)
    set(tools "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tools")
    set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    file(GLOB files CONFIGURE_DEPENDS "${lang}/*.json")
    add_custom_command(
        OUTPUT "${out}.h" "${out}.cpp"
        COMMAND "${python}" "${tools}/texts.py" "${lang}" "${space}" "${out}.h" "${out}.cpp"
        DEPENDS "${tools}/texts.py" "${tools}/fonts.sh" ${files}
        VERBATIM)
    target_sources(${COMPONENT_LIB} PRIVATE "${out}.h" "${out}.cpp")
    target_include_directories(${COMPONENT_LIB} PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
endfunction()
