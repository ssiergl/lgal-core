#!/bin/bash
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Makes the fonts of the display (src/fonts/) out of the typefaces Inter and, for Chinese, Noto Sans CJK:
#   tools/fonts.sh <folder with Inter_18pt-Medium.ttf and the others> <NotoSansCJK-Regular.ttc> <folder of LVGL>
# Both are free (OFL-1.1, src/fonts/OFL-*.txt): https://fonts.google.com/specimen/Inter,
# https://github.com/notofonts/noto-cjk. There are only the Chinese characters of src/fonts/characters_zh.txt: when a
# text needs another one, add it there and run this again.
set -euo pipefail
cd "$(dirname "$0")/.."
ttf=$1 noto=$2 lvgl=$3
tool=$(mktemp -d)
trap 'rm -rf "$tool"' EXIT
c++ -std=c++17 -O2 -w -I "$lvgl/src/libs/tiny_ttf" -o "$tool/font" tools/font.cpp

ascii=$(printf '%b' "$(printf '\\x%02x' $(seq 32 126))")
# the languages of the web UI except Chinese, units and signs
more='°µΩ·×±–—‘’“”„…•←→≤≥§¡¿«»ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÑÒÓÔÕÖØÙÚÛÜÝßàáâãäåæçèéêëìíîïñòóôõöøùúûüýÿĄąĆćĘęŁłŃńŚśŹźŻżĞğİıŞşŒœ'

chinese=$(grep -v '^#' src/fonts/characters_zh.txt | tr -d '\n')

# <name> <file> <size> <characters> [<font for all others>]
make() { "$tool/font" "$2" "$3" "$1" "$copyright" "$4" ${5:+"$5"} > "src/fonts/$1.c"; }

copyright='2016 The Inter Project Authors (https://github.com/rsms/inter)'
make lgal_font_16 "$ttf/Inter_18pt-Medium.ttf" 16 "$ascii$more" lgal_font_zh_16
make lgal_font_20 "$ttf/Inter_18pt-Medium.ttf" 20 "$ascii$more" lgal_font_zh_20
make lgal_font_26 "$ttf/Inter_24pt-SemiBold.ttf" 26 "$ascii$more" lgal_font_zh_26
make lgal_font_44 "$ttf/Inter_28pt-SemiBold.ttf" 44 '0123456789.,-–+°CpHPSUmS/µc% '
make lgal_font_120 "$ttf/Inter_28pt-SemiBold.ttf" 120 '0123456789.,-–'

copyright='2014-2019 Adobe (http://www.adobe.com/)'  # the font #2 of the file is the one for simplified Chinese
for size in 16 20 26; do make "lgal_font_zh_$size" "$noto#2" "$size" "$chinese"; done
