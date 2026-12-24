// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the values of query parameters: decoding, numbers and the range named in the
// error answer.
#include <cstdio>
#include <cstring>
#include <string>

#include "lgal/query.h"

using namespace lgal;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

static bool decodes(const char* raw, const char* want) {
    char b[24];
    return query::decode(raw, b, sizeof(b)) && std::strcmp(b, want) == 0;
}

static void test_decode() {
    CHECK(decodes("", ""));
    CHECK(decodes("Reef", "Reef"));
    CHECK(decodes("Riff+Becken%201", "Riff Becken 1"));
    CHECK(decodes("%C3%A4%c3%b6", "\xC3\xA4\xC3\xB6"));
    // no escape: stays as it is
    CHECK(decodes("50%", "50%"));
    CHECK(decodes("%4", "%4"));
    CHECK(decodes("%zz1", "%zz1"));
    char b[24];
    CHECK(!query::decode("a%00b", b, sizeof(b)));  // would be cut short
    // the buffer: 23 characters and the terminator, counted after decoding
    CHECK(query::decode(std::string(23, 'a').c_str(), b, sizeof(b)) && std::strlen(b) == 23);
    CHECK(!query::decode(std::string(24, 'a').c_str(), b, sizeof(b)));
    std::string esc;
    for (int i = 0; i < 23; ++i) esc += "%41";
    CHECK(query::decode(esc.c_str(), b, sizeof(b)) && std::strlen(b) == 23);
    CHECK(!query::decode("a", b, 1) && query::decode("", b, 1) && b[0] == '\0');
    CHECK(!query::decode("a", b, 0) && !query::decode(nullptr, b, sizeof(b)) && !query::decode("a", nullptr, 4));
}

static bool is_int(const char* s, int64_t want) {
    int64_t v = 4711;
    return query::parse_int(s, &v) && v == want;
}

static bool no_int(const char* s) {
    int64_t v = 4711;
    return !query::parse_int(s, &v) && v == 4711;  // unchanged
}

static void test_int() {
    CHECK(is_int("0", 0) && is_int("7", 7) && is_int("-3", -3) && is_int("007", 7));
    CHECK(is_int(" 5", 5));  // "+5" in the address: "+" is a space there
    CHECK(is_int("9223372036854775807", INT64_MAX) && is_int("-9223372036854775808", INT64_MIN));
    for (const char* s : {"", " ", "x", "5x", "5 ", "1.5", "1e3", "0x10", "-", "--1", "9223372036854775808",
                          "-9223372036854775809", "99999999999999999999999"})
        CHECK(no_int(s));
    CHECK(no_int(nullptr));
}

static bool is_dec(const char* s, int64_t scale, int64_t want) {
    int64_t v = 4711;
    return query::parse_decimal(s, scale, &v) && v == want;
}

static bool no_dec(const char* s, int64_t scale) {
    int64_t v = 4711;
    return !query::parse_decimal(s, scale, &v) && v == 4711;
}

static void test_decimal() {
    CHECK(is_dec("1.25", 1000, 1250) && is_dec("0.001", 1000, 1) && is_dec("-2.5", 1000, -2500));
    CHECK(is_dec("0.0005", 1000, 1) && is_dec("0.0004", 1000, 0) && is_dec("-0.0005", 1000, -1));  // rounded
    CHECK(is_dec("3", 1, 3) && is_dec("2.5e3", 1000, 2500000));
    CHECK(is_dec("9000000000000", 1000, 9000000000000000));
    for (const char* s : {"", "x", "1,5", "1.5ml", "1.2.3", "nan", "inf", "-inf", "9100000000000", "1e300", "-1e300"})
        CHECK(no_dec(s, 1000));
    CHECK(no_dec(nullptr, 1000));
}

static std::string range(int64_t scale, int64_t min, int64_t max) {
    char b[64];
    query::describe_range("k", scale, min, max, b, sizeof(b));
    return b;
}

static void test_range() {
    CHECK(range(1, 0, 60) == "k=0..60");
    CHECK(range(1, -128, 127) == "k=-128..127");
    CHECK(range(1, 0, UINT32_MAX) == "k=0..4294967295");
    CHECK(range(1, INT64_MIN, INT64_MAX) == "k=-9223372036854775808..9223372036854775807");
    CHECK(range(1000, 1000, 200000) == "k=1..200");
    CHECK(range(1000, 1, 10000) == "k=0.001..10");
    CHECK(range(1000, -2500, 1050) == "k=-2.5..1.05");
    CHECK(range(1000, 0, 100) == "k=0..0.1");
    char b[8];
    query::describe_range("remaining_ml", 1000, 0, 5000, b, sizeof(b));  // cut off, never beyond the buffer
    CHECK(std::strcmp(b, "remaini") == 0);
}

int main() {
    test_decode();
    test_int();
    test_decimal();
    test_range();
    std::printf("Query parameters: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
