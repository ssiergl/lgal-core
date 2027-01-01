#!/bin/sh
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds and runs the host tests of the core (no ESP-IDF needed): each suite with the
# sources it tests, the parts of the core without ESP-IDF calls. Only the common start, the
# settings and Home Assistant have some; tests/host/stubs stands in for them.
#   tests/host/run.sh        tests
#   SAN=1 tests/host/run.sh  under AddressSanitizer and UndefinedBehaviorSanitizer
#   HOST_CXX=clang++ …       other compiler (default c++)
set -e
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/lgal_core_host_tests"
mkdir -p "$OUT"
CXX="${HOST_CXX:-c++} -std=c++20 -O1 -Wall -Wextra -Werror"
if [ -n "$SAN" ]; then
    CXX="$CXX -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
    export ASAN_OPTIONS=detect_leaks=0  # LeakSanitizer is not available on macOS
fi

# suite NAME SOURCE…: builds tests/host/test_NAME.cpp with the named files of src/ and runs it
suite() {
    name=$1
    shift
    srcs=""
    for s in "$@"; do srcs="$srcs src/$s"; done
    echo
    # shellcheck disable=SC2086  # $CXX and $srcs are word lists
    $CXX -I include -I optional/lgal_display/include -I tests/host/stubs "tests/host/test_$name.cpp" $srcs -o "$OUT/$name"
    "$OUT/$name"
}

suite json json.cpp json_reader.cpp
suite auth sha256.cpp auth_core.cpp
suite net_config net_config.cpp json.cpp json_reader.cpp
suite mqtt_config mqtt_config.cpp net_config.cpp json.cpp json_reader.cpp
suite ha ha_core.cpp ws_core.cpp json.cpp json_reader.cpp
suite query query.cpp
suite dns dns_reply.cpp
suite device_name device_name.cpp
suite ws ws_core.cpp json.cpp json_reader.cpp
suite ota_manifest ota_manifest.cpp ota_image.cpp json_reader.cpp
suite posix_tz posix_tz.cpp
suite rtc rtc_core.cpp
suite rtc_trim rtc_trim_core.cpp
suite supply supply_core.cpp
suite emergency emergency.cpp
suite settings settings.cpp
suite start start.cpp emergency.cpp supply_core.cpp json.cpp
suite webfiles webfiles_core.cpp
suite entropy
suite display ../optional/lgal_display/src/keys.cpp ../optional/lgal_display/src/light.cpp \
    ../optional/lgal_display/src/language.cpp
