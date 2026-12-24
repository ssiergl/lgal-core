// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/query.h"

#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>

namespace lgal::query {

namespace {

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// v / scale without trailing zeros
void write_scaled(int64_t v, int64_t scale, char* out, size_t len) {
    const char* sign = v < 0 ? "-" : "";
    const uint64_t u = v < 0 ? uint64_t{0} - static_cast<uint64_t>(v) : static_cast<uint64_t>(v);
    const uint64_t s = scale > 1 ? static_cast<uint64_t>(scale) : 1;
    int n = std::snprintf(out, len, "%s%" PRIu64, sign, u / s);
    uint64_t rest = u % s, unit = s;
    if (rest == 0 || n < 0 || static_cast<size_t>(n) + 1 >= len) return;
    out[n++] = '.';
    while (rest != 0 && unit >= 10 && static_cast<size_t>(n) + 1 < len) {
        unit /= 10;
        out[n++] = static_cast<char>('0' + rest / unit);
        rest %= unit;
    }
    out[n] = '\0';
}

}  // namespace

bool decode(const char* raw, char* out, size_t len) {
    if (!raw || !out || len == 0) return false;
    size_t o = 0;
    for (size_t i = 0; raw[i]; ++i) {
        char c = raw[i];
        if (c == '+') {
            c = ' ';
        } else if (c == '%' && hex_value(raw[i + 1]) >= 0 && hex_value(raw[i + 2]) >= 0) {
            c = static_cast<char>(hex_value(raw[i + 1]) * 16 + hex_value(raw[i + 2]));
            i += 2;
            if (c == '\0') return false;
        }
        if (o + 1 >= len) return false;
        out[o++] = c;
    }
    out[o] = '\0';
    return true;
}

bool parse_int(const char* s, int64_t* out) {
    if (!s || !s[0]) return false;
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(s, &end, 10);
    if (end == s || *end != '\0' || errno == ERANGE) return false;
    *out = v;
    return true;
}

bool parse_decimal(const char* s, int64_t scale, int64_t* out) {
    if (!s || !s[0]) return false;
    char* end = nullptr;
    const double v = std::strtod(s, &end);
    const double limit = 9.0e15 / static_cast<double>(scale);
    if (end == s || *end != '\0' || !(v <= limit && v >= -limit)) return false;  // also refuses NaN
    const double scaled = v * static_cast<double>(scale);
    *out = static_cast<int64_t>(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
    return true;
}

void describe_range(const char* key, int64_t scale, int64_t min, int64_t max, char* out, size_t len) {
    char lo[24], hi[24];
    write_scaled(min, scale, lo, sizeof(lo));
    write_scaled(max, scale, hi, sizeof(hi));
    std::snprintf(out, len, "%s=%s..%s", key, lo, hi);
}

}  // namespace lgal::query
