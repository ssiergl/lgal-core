# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Settings, module variant and board of an LGAL device. Its CMakeLists.txt includes this file before the
# one of ESP-IDF, which reads the settings right away:
#
#   cmake_minimum_required(VERSION 3.22)
#   set(BOARD "x1v1" CACHE STRING "Board the firmware is built for, see boards/")
#   set(LGAL_OPTIONAL lgal_display)    # only with parts of the core that not every device has
#   include(components/lgal_core/cmake/device.cmake)
#   include($ENV{IDF_PATH}/tools/cmake/project.cmake)
#   project(lgal_example)

# Settings: those of all devices (sdkconfig.defaults of the core), those of its optional parts, then those of
# the device, then those of the module variant; what comes later wins.
#
# LGAL_OPTIONAL: folders in optional/ of the core that belong to this device. The others are not even built.
#
# Module variant (flash size): idf.py -B build-N8R8 -DVARIANT=N8R8 build adds variants/N8R8.defaults and
# keeps the sdkconfig of that build in its build directory. Without VARIANT: 16 MB flash and ./sdkconfig.
get_filename_component(lgal_defaults "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults" ABSOLUTE)
set(SDKCONFIG_DEFAULTS "${lgal_defaults}")
foreach(part IN LISTS LGAL_OPTIONAL)
    get_filename_component(part_dir "${CMAKE_CURRENT_LIST_DIR}/../optional/${part}" ABSOLUTE)
    if(NOT EXISTS "${part_dir}/CMakeLists.txt")
        message(FATAL_ERROR "Unknown LGAL_OPTIONAL '${part}', see optional/ in the core")
    endif()
    list(APPEND EXTRA_COMPONENT_DIRS "${part_dir}")
    if(EXISTS "${part_dir}/sdkconfig.defaults")
        list(APPEND SDKCONFIG_DEFAULTS "${part_dir}/sdkconfig.defaults")
    endif()
endforeach()
list(APPEND SDKCONFIG_DEFAULTS "sdkconfig.defaults")
if(DEFINED VARIANT)
    if(NOT EXISTS "${CMAKE_SOURCE_DIR}/variants/${VARIANT}.defaults")
        message(FATAL_ERROR "Unknown VARIANT '${VARIANT}', see variants/")
    endif()
    list(APPEND SDKCONFIG_DEFAULTS "variants/${VARIANT}.defaults")
    set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
endif()

# Board (circuit board with its pins): idf.py -DBOARD=x1v1 build reads boards/x1v1.cmake. It sets
# LGAL_BOARD_MODEL, the model name, and LGAL_BOARD_HEADER, the header with the pins of the device; the code
# gets both and LGAL_BOARD_ID. Board and module variant are independent:
# idf.py -B build-x1v1-N8R8 -DBOARD=x1v1 -DVARIANT=N8R8 build
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/boards/${BOARD}.cmake")
    message(FATAL_ERROR "Unknown BOARD '${BOARD}', see boards/")
endif()
unset(LGAL_BOARD_MODEL)
unset(LGAL_BOARD_HEADER)
include("${CMAKE_SOURCE_DIR}/boards/${BOARD}.cmake")
if(NOT LGAL_BOARD_MODEL)
    message(FATAL_ERROR "boards/${BOARD}.cmake does not set LGAL_BOARD_MODEL")
endif()
add_compile_definitions("LGAL_BOARD_ID=\"${BOARD}\"" "LGAL_BOARD_MODEL=\"${LGAL_BOARD_MODEL}\"")
if(LGAL_BOARD_HEADER)
    add_compile_definitions("LGAL_BOARD_HEADER=\"${LGAL_BOARD_HEADER}\"")
endif()
message(STATUS "Board ${BOARD} (${LGAL_BOARD_MODEL})")

# The brand repository must be there before ESP-IDF resolves the components: without it the component
# manager rewrites dependencies.lock and the build stops with an unclear error.
if(NOT DEFINED LGAL_BRAND_DIR AND NOT EXISTS "${CMAKE_SOURCE_DIR}/brand/logo/lgal-plaque.svg")
    message(FATAL_ERROR "brand/ is empty: the Git submodules are not checked out. Run 'git submodule update "
                        "--init' (or clone with --recursive); a ZIP download from GitHub has no submodules.")
endif()
