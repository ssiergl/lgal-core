// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the emergency mode after crashes in a row (lgal/emergency.h).
#include <cstdint>
#include <cstdio>
#include <initializer_list>

#include "lgal/emergency.h"

using namespace lgal::emergency;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

static void test_count() {
    // The memory holds anything after power on: that counts as nothing
    for (const Memory& odd : {Memory{0, 0}, Memory{3, 0}, Memory{4, 4}, Memory{0xFFFFFFFF, 0xFFFFFFFF}}) {
        Memory m = odd;
        CHECK(!begin(m, Start::Crash));  // the first crash it knows of
        CHECK(!begin(m, Start::Crash));
        CHECK(begin(m, Start::Crash));
    }

    // Three crashes: emergency mode. A restart on purpose changes nothing, a power cut ends it
    Memory m{};
    CHECK(!begin(m, Start::Other));
    CHECK(!begin(m, Start::Crash));
    CHECK(!begin(m, Start::Restart));
    CHECK(!begin(m, Start::Crash));
    CHECK(!begin(m, Start::Restart));
    CHECK(begin(m, Start::Crash));
    CHECK(begin(m, Start::Restart));
    CHECK(!begin(m, Start::Other));
    CHECK(!begin(m, Start::Crash));  // counts from the start again

    // Crashes with a longer time in between are none in a row
    clear(m);
    for (int i = 0; i < 10; ++i) {
        CHECK(!begin(m, Start::Crash));
        CHECK(!poll(m, false, kStableS - 1, false));
        CHECK(!poll(m, false, kStableS, true));
    }
    // … a moment less, and they are
    clear(m);
    for (int i = 1; i <= 3; ++i) {
        CHECK(begin(m, Start::Crash) == (i == 3));
        if (i < 3) CHECK(!poll(m, false, kStableS - 1, false));
    }

    // After an hour it tries the network again, but not while the device is at work
    CHECK(!poll(m, true, kStableS, false));
    CHECK(!poll(m, true, kRetryS - 1, false));
    CHECK(!poll(m, true, kRetryS, true));
    CHECK(poll(m, true, kRetryS + 5, false));
    CHECK(!begin(m, Start::Restart));
    CHECK(begin(m, Start::Crash));  // still the same: back at once
    CHECK(poll(m, true, kRetryS, false));
    CHECK(!begin(m, Start::Restart));
    CHECK(!poll(m, false, kStableS, false));  // this time it holds: all is forgotten
    CHECK(!begin(m, Start::Crash));
    CHECK(!begin(m, Start::Crash));
    CHECK(begin(m, Start::Crash));

    // Three more crashes without the network: that was not the cause
    CHECK(begin(m, Start::Crash));
    CHECK(begin(m, Start::Crash));
    CHECK(!begin(m, Start::Crash));
    CHECK(!begin(m, Start::Crash));
    CHECK(!begin(m, Start::Crash));
    CHECK(begin(m, Start::Crash));

    // The button and a factory reset: a normal start
    clear(m);
    CHECK(!begin(m, Start::Restart));
}

// A device that crashes after net_s seconds with the network and after off_s without it (0 = never)
struct Life {
    int crashes = 0;
    int64_t net_s = 0, off_s = 0;  // time spent in each mode
};
static Life live(int net_s, int off_s, int64_t total_s) {
    Memory m{};
    Life l;
    Start start = Start::Other;
    for (int64_t t = 0; t < total_s;) {
        const bool em = begin(m, start);
        const int crash = em ? off_s : net_s;
        for (int64_t up = 0;; ++up, ++t) {
            ++(em ? l.off_s : l.net_s);
            start = Start::Crash;
            if (crash && up >= crash) break;
            start = Start::Restart;
            if (poll(m, em, up, false) || t >= total_s) break;
        }
        if (start == Start::Crash) ++l.crashes;
    }
    return l;
}

static void test_day() {
    constexpr int64_t kDay = 24 * 3600;
    // Nothing wrong: always with the network
    Life l = live(0, 0, kDay);
    CHECK(l.crashes == 0 && l.off_s == 0);
    // The network brings it down after 20 s: without it nearly all day, one try per hour
    l = live(20, 0, kDay);
    CHECK(l.crashes >= 24 && l.crashes <= 27);
    CHECK(l.off_s > kDay * 99 / 100);
    // Crashes that have nothing to do with the network: it stays reachable for half of the time
    l = live(20, 20, kDay);
    CHECK(l.net_s > kDay * 49 / 100 && l.off_s > kDay * 49 / 100);
    // A crash now and then changes nothing
    l = live(3600, 0, kDay);
    CHECK(l.off_s == 0 && l.crashes >= 23);
}

int main() {
    test_count();
    test_day();
    std::printf("Emergency mode: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
