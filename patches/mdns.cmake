# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# TEMPORARY: goes as soon as espressif/mdns can do this itself.
#
# Browsers and Home Assistant ask for the IPv4 and for the IPv6 address of a .local name. The
# devices have IPv4 only, and espressif/mdns 1.16.1 leaves the second question open. Chrome, curl
# and Python on a Mac then wait 5 s. mdns-nsec.patch adds the missing answer "only IPv4". It is pull
# request 1245 of Espressif's repository, https://github.com/espressif/esp-protocols/pull/1245;
# 1248 there is a more general version.
#
# To remove it, once a release of espressif/mdns has one of the two:
#   1. ask for that release in idf_component.yml,
#   2. delete the folder patches/ and the lines at the end of CMakeLists.txt that include this file,
#   3. run idf.py update-dependencies in each device.
# The build reminds of it: it stops as soon as the patch does not fit the component any more. The
# devices still get no IPv6 address then, the reason is in include/lgal/net.h.
#
# The component manager checks the files in managed_components/, so they stay as they are: the build
# compiles a patched copy of the one file instead.

find_package(Git REQUIRED QUIET)
idf_component_get_property(mdns_dir espressif__mdns COMPONENT_DIR)
idf_component_get_property(mdns_lib espressif__mdns COMPONENT_LIB)
idf_component_get_property(mdns_version espressif__mdns COMPONENT_VERSION)
set(mdns_patch "${CMAKE_CURRENT_LIST_DIR}/mdns-nsec.patch")
set(mdns_original "${mdns_dir}/mdns_send.c")
set(mdns_build "${CMAKE_CURRENT_BINARY_DIR}/mdns")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mdns_patch}" "${mdns_original}")

file(MAKE_DIRECTORY "${mdns_build}/new")
file(COPY_FILE "${mdns_original}" "${mdns_build}/new/mdns_send.c")
# Without the ceiling, Git takes the paths from the repository around the build folder, finds
# nothing to change there and still reports success. The check sums make sure of it.
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${mdns_build}"
            "${GIT_EXECUTABLE}" apply -p3 "${mdns_patch}"
    WORKING_DIRECTORY "${mdns_build}/new"
    RESULT_VARIABLE mdns_result
    ERROR_VARIABLE mdns_error)
file(SHA256 "${mdns_original}" mdns_before)
file(SHA256 "${mdns_build}/new/mdns_send.c" mdns_after)
get_target_property(mdns_sources ${mdns_lib} SOURCES)
if(NOT mdns_result EQUAL 0 OR mdns_before STREQUAL mdns_after OR NOT mdns_original IN_LIST mdns_sources)
    message(FATAL_ERROR
        "patches/mdns-nsec.patch does not fit espressif/mdns ${mdns_version}. If this release answers "
        "the question for an IPv6 address itself (pull request 1245 or 1248 of espressif/esp-protocols), "
        "the patch can go, otherwise it needs an update from there: see ${CMAKE_CURRENT_LIST_FILE}\n"
        "${mdns_error}")
endif()

file(COPY_FILE "${mdns_build}/new/mdns_send.c" "${mdns_build}/mdns_send.c" ONLY_IF_DIFFERENT)
list(REMOVE_ITEM mdns_sources "${mdns_original}")
set_property(TARGET ${mdns_lib} PROPERTY SOURCES ${mdns_sources} "${mdns_build}/mdns_send.c")
