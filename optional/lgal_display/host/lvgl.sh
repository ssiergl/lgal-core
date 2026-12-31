#!/bin/bash
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds LVGL with the settings of the display for this computer: host/lvgl.sh <folder of LVGL> <output folder>
# The result is <output folder>/liblvgl.a, only built again after a change of LVGL or of its settings.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
lvgl=$(cd "$1" && pwd) out=$2
mkdir -p "$out"
stamp=$(cat "$lvgl/idf_component.yml" "$here/conf/lv_conf.h" "$0" | cksum)
[ -f "$out/liblvgl.a" ] && [ "$(cat "$out/liblvgl.stamp" 2>/dev/null)" = "$stamp" ] && exit 0
rm -rf "$out/lvgl" && mkdir "$out/lvgl"
export OUT="$(cd "$out" && pwd)/lvgl"
cd "$lvgl/src"
find * -name '*.c' | sort | xargs -P "$(getconf _NPROCESSORS_ONLN)" -n 12 bash -c '
    for f in "$@"; do
        ${CC:-cc} -O1 -w -DLV_CONF_INCLUDE_SIMPLE -I "$0/conf" -I .. -I . -I ../include -c "$f" -o "$OUT/$(echo "$f" | tr / _).o"
    done' "$here"
ar rcs "$OUT/../liblvgl.a" "$OUT"/*.o 2>/dev/null
echo "$stamp" > "$OUT/../liblvgl.stamp"
