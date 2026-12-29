// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the time registers of the DS3231 and the watch over the module (lgal/rtc_core.h).
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "lgal/civil_time.h"
#include "lgal/rtc_core.h"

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

static bool is(const uint8_t (&regs)[rtc::kTimeRegs], int64_t want) {
    int64_t utc = -1;
    return rtc::decode_time(regs, &utc) && utc == want;
}

static bool refused(const uint8_t (&regs)[rtc::kTimeRegs]) {
    int64_t utc = 4711;
    return !rtc::decode_time(regs, &utc) && utc == 4711;  // unchanged
}

static void test_encode() {
    // Friday, 6 November 2026, 12:30:15 UTC
    uint8_t r[rtc::kTimeRegs];
    const uint8_t want[rtc::kTimeRegs] = {0x15, 0x30, 0x12, 5, 0x06, 0x11, 0x26};
    CHECK(rtc::encode_time(1793968215, r) && std::memcmp(r, want, sizeof(r)) == 0);
    CHECK(is(r, 1793968215));
    // every hour of a day, the ends of the months and the century bit come back unchanged
    for (int64_t t = 1793923200; t < 1793923200 + 86400; t += 1799) CHECK(rtc::encode_time(t, r) && is(r, t));
    for (int year : {2000, 2024, 2099, 2100, 2199}) {
        for (int month = 1; month <= 12; ++month) {
            const int64_t t = civil::to_unix({year, month, 1, 0, 0, 0, 0}) + 27 * 86400 + 86399;
            CHECK(rtc::encode_time(t, r) && is(r, t));
            CHECK(((r[5] & 0x80) != 0) == (year >= 2100));
        }
    }
    // the chip has no other years
    std::memset(r, 0xAA, sizeof(r));
    CHECK(!rtc::encode_time(946684799, r) && r[0] == 0xAA);    // 1999-12-31T23:59:59Z
    CHECK(!rtc::encode_time(7258118400, r) && r[0] == 0xAA);   // 2200-01-01T00:00:00Z
}

static void test_decode() {
    CHECK(is({0x00, 0x00, 0x00, 1, 0x01, 0x01, 0x00}, 946684800));  // after power-on: 2000-01-01
    // 12 h mode: 12 AM is midnight, 12 PM noon
    CHECK(is({0x00, 0x00, 0x40 | 0x12, 1, 0x01, 0x01, 0x00}, 946684800));
    CHECK(is({0x00, 0x00, 0x40 | 0x20 | 0x12, 1, 0x01, 0x01, 0x00}, 946684800 + 12 * 3600));
    CHECK(is({0x00, 0x00, 0x40 | 0x20 | 0x11, 1, 0x01, 0x01, 0x00}, 946684800 + 23 * 3600));
    // a bus that reads as all ones or all zeros is no time
    CHECK(refused({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}));
    CHECK(refused({0, 0, 0, 0, 0, 0, 0}));
    CHECK(refused({0x60, 0x00, 0x00, 1, 0x01, 0x01, 0x26}));  // second 60
    CHECK(refused({0x00, 0x60, 0x00, 1, 0x01, 0x01, 0x26}));  // minute 60
    CHECK(refused({0x00, 0x00, 0x24, 1, 0x01, 0x01, 0x26}));  // hour 24
    CHECK(refused({0x00, 0x00, 0x00, 1, 0x32, 0x01, 0x26}));  // day 32
    CHECK(refused({0x00, 0x00, 0x00, 1, 0x01, 0x13, 0x26}));  // month 13
}

static void test_watch() {
    // two failed checks are none, the third in a row is a fault, reported once
    rtc::Watch w(true);
    CHECK(!w.update(false) && !w.update(false) && w.ok());
    CHECK(!w.update(true) && w.ok());  // it answered again: counted from the start
    CHECK(!w.update(false) && !w.update(false) && w.ok());
    CHECK(w.update(false) && !w.ok());
    for (int i = 0; i < 10; ++i) CHECK(!w.update(false) && !w.ok());
    // one good answer is enough
    CHECK(w.update(true) && w.ok() && !w.update(true));
    CHECK(!w.update(false) && !w.update(false) && w.ok());
    // a new module has no time until the first one is written
    rtc::Watch fresh;
    CHECK(!fresh.ok() && !fresh.update(false) && !fresh.ok());
    CHECK(fresh.update(true) && fresh.ok());
}

int main() {
    test_encode();
    test_decode();
    test_watch();
    std::printf("DS3231 registers: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
