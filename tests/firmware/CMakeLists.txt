# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Build check: a minimal firmware with the core and its optional parts alone, set up the way a device sets it
# up (cmake/device.cmake, sdkconfig.defaults, boards/, the brand repository). Needs a checkout of lgal-brand:
#   idf.py -C tests/firmware -DLGAL_BRAND_DIR=<lgal-brand> build
cmake_minimum_required(VERSION 3.22)

# ESP-IDF names a component after its folder: the core must sit in one named lgal_core
get_filename_component(core_dir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
get_filename_component(core_name "${core_dir}" NAME)
if(NOT core_name STREQUAL "lgal_core")
    message(FATAL_ERROR "The core must sit in a folder named lgal_core, not ${core_name}")
endif()
if(NOT DEFINED LGAL_BRAND_DIR)
    message(FATAL_ERROR "Set LGAL_BRAND_DIR to a checkout of lgal-brand: idf.py -DLGAL_BRAND_DIR=<path> build")
endif()
set(EXTRA_COMPONENT_DIRS "${core_dir}")

set(BOARD "x1v1" CACHE STRING "Board the firmware is built for, see boards/")
set(LGAL_OPTIONAL lgal_display)
include("${core_dir}/cmake/device.cmake")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lgal_core_test)
