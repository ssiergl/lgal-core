// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/display/language.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace lgal::display {
namespace {

constexpr const char* kLanguages[] = {"en", "de", "fr", "es", "it", "nl", "pl", "tr", "zh"};  // as in tools/texts.py
int current = 0;

}  // namespace

void set_language(const char* code) {
    current = 0;
    for (int i = 0; i < static_cast<int>(std::size(kLanguages)); ++i) {
        if (std::strncmp(code, kLanguages[i], 2) == 0) current = i;
    }
}

int language() { return current; }

std::string fill(const char* text, std::initializer_list<std::pair<const char*, std::string>> values) {
    std::string out = text;
    for (const auto& [name, value] : values) {
        const std::string place = std::string("{") + name + "}";
        if (const size_t at = out.find(place); at != std::string::npos) out.replace(at, place.size(), value);
    }
    return out;
}

std::string number(float value, int digits) {
    char out[24];
    if (std::isnan(value)) return "–";
    std::snprintf(out, sizeof(out), "%.*f", digits, static_cast<double>(value));
    const bool point = current == 0 || current == 8;  // English and Chinese
    const bool zero = out[0] == '-' && !out[1 + std::strspn(out + 1, "0.")];
    if (char* p = std::strchr(out, '.'); p && !point) *p = ',';
    return out + zero;  // "0" instead of "-0"
}

std::string date(int year, int month, int day) {
    // year first in English and Chinese, points in German, Polish and Turkish, otherwise slashes
    constexpr const char* kFormats[] = {"%1$04d-%2$02d-%3$02d", "%3$02d.%2$02d.%1$04d", "%3$02d/%2$02d/%1$04d"};
    constexpr int kFormat[] = {0, 1, 2, 2, 2, 2, 1, 1, 0};
    char out[24];
    std::snprintf(out, sizeof(out), kFormats[kFormat[current]], year, month, day);
    return out;
}

}  // namespace lgal::display
