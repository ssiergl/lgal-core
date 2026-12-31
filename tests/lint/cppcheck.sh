#!/bin/sh
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Static analysis of the core sources with cppcheck (warnings, performance, portability).
# ESP-IDF itself is not given to it; the board macros are those of the build check in
# tests/firmware. Findings checked and found false are listed with their reason in
# cppcheck-suppressions.txt.
#   tests/lint/cppcheck.sh
set -eu
cd "$(dirname "$0")/../.."
cppcheck --version
cppcheck -q -j4 --std=c++20 --enable=warning,performance,portability --error-exitcode=1 \
    --inline-suppr --suppressions-list=tests/lint/cppcheck-suppressions.txt \
    --template='{file}:{line}: {severity} {id}: {message}' \
    '-Dasm(x)=' -DLGAL_BOARD_ID='"x1v1"' -DLGAL_BOARD_MODEL='"LGAL Test"' -DCONFIG_LWIP_SO_LINGER=1 \
    -Iinclude -Ioptional/lgal_display/include \
    -i optional/lgal_display/src/fonts \
    src optional
