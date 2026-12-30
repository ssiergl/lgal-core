#!/bin/sh
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the parser fuzzer of the core with AddressSanitizer and UndefinedBehaviorSanitizer
# and runs it (no ESP-IDF needed).
#   tests/fuzz/run.sh [rounds per target] [seed]   (HOST_CXX=clang++: other compiler)
set -e
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/lgal_core_fuzz"
mkdir -p "$OUT"
${HOST_CXX:-c++} -std=c++20 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Wall -Wextra -Werror \
    -I include \
    tests/fuzz/fuzz_core.cpp \
    src/auth_core.cpp \
    src/sha256.cpp \
    src/device_name.cpp \
    src/dns_reply.cpp \
    src/ha_core.cpp \
    src/json.cpp \
    src/json_reader.cpp \
    src/mqtt_config.cpp \
    src/net_config.cpp \
    src/ota_manifest.cpp \
    src/ota_image.cpp \
    src/posix_tz.cpp \
    src/query.cpp \
    src/ws_core.cpp \
    -o "$OUT/fuzz_core"
ASAN_OPTIONS=detect_leaks=0 "$OUT/fuzz_core" "$@"
