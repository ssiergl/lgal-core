// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the states of the supply voltage (lgal/supply_core.h).
#include <cstdio>
#include <cstring>

#include "lgal/supply_core.h"

using namespace lgal::supply;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

constexpr Limits kLimits{12000, 20000};  // a board with 24 V supply

static State classify(uint32_t mv, State prev = State::None) { return classify(mv, kLimits, prev); }

static void test_classify() {
    // boot measurement: plain thresholds
    CHECK(classify(0) == State::Missing);
    CHECK(classify(3300) == State::Missing);  // rail back-fed through the I/O pins
    CHECK(classify(11999) == State::Missing);
    CHECK(classify(12000) == State::Low);
    CHECK(classify(19999) == State::Low);
    CHECK(classify(20000) == State::Ok);
    CHECK(classify(24000) == State::Ok);
    CHECK(classify(34000) == State::Ok);
    // hysteresis: leaving a state needs 0.5 V beyond the threshold
    CHECK(classify(12400, State::Missing) == State::Missing);
    CHECK(classify(12500, State::Missing) == State::Low);
    CHECK(classify(20400, State::Missing) == State::Low);
    CHECK(classify(20500, State::Missing) == State::Ok);
    CHECK(classify(11600, State::Low) == State::Low);
    CHECK(classify(11499, State::Low) == State::Missing);
    CHECK(classify(20400, State::Low) == State::Low);
    CHECK(classify(20500, State::Low) == State::Ok);
    CHECK(classify(19600, State::Ok) == State::Ok);
    CHECK(classify(19499, State::Ok) == State::Low);
    CHECK(classify(11499, State::Ok) == State::Missing);
    // thresholds below the hysteresis: down to 0 V, no wrap-around
    constexpr Limits low{300, 400};
    CHECK(classify(0, low, State::Ok) == State::Ok && classify(0, low, State::Low) == State::Low);
    CHECK(classify(0, low) == State::Missing && classify(799, low, State::Missing) == State::Missing);
    CHECK(std::strcmp(state_name(State::Missing), "missing") == 0);
    CHECK(std::strcmp(state_name(State::Low), "low") == 0);
    CHECK(std::strcmp(state_name(State::Ok), "ok") == 0);
    CHECK(std::strcmp(state_name(State::None), "none") == 0);
}

static void test_tracker() {
    // no sense input: never changes
    Tracker none;
    CHECK(!none.update(0) && none.state() == State::None && !none.returned());

    // 24 V lost while running: kConfirm readings in a row
    Tracker t(kLimits, State::Ok);
    CHECK(!t.update(0) && !t.update(0) && t.state() == State::Ok);
    CHECK(t.update(0) && t.state() == State::Missing && !t.returned());
    // one good reading in between starts the count again
    Tracker u(kLimits, State::Ok);
    CHECK(!u.update(0) && !u.update(0) && !u.update(24000) && !u.update(0) && !u.update(0));
    CHECK(u.update(0) && u.state() == State::Missing);
    // back: Missing -> Ok, returned stays set
    CHECK(!t.update(24000) && !t.update(24000));
    CHECK(t.update(24000) && t.state() == State::Ok && t.returned());
    CHECK(!t.update(24000) && t.returned());

    // missing at boot, then undervoltage: returned too (restart with peripherals)
    Tracker b(kLimits, State::Missing);
    for (int i = 0; i < kConfirm - 1; ++i) CHECK(!b.update(15000));
    CHECK(b.update(15000) && b.state() == State::Low && b.returned());

    // noise around a threshold does not toggle
    Tracker n(kLimits, State::Ok);
    for (int i = 0; i < 10; ++i) CHECK(!n.update(i % 2 ? 19600 : 20400));
    CHECK(n.state() == State::Ok);
    // a sagging supply: Ok -> Low, not returned
    for (int i = 0; i < kConfirm - 1; ++i) CHECK(!n.update(18000));
    CHECK(n.update(18000) && n.state() == State::Low && !n.returned());
    // Low -> Missing needs the same count, a change of the pending state restarts it
    CHECK(!n.update(0) && !n.update(24000) && !n.update(0) && !n.update(0) && n.state() == State::Low);
    CHECK(n.update(0) && n.state() == State::Missing);
}

int main() {
    test_classify();
    test_tracker();
    std::printf("Supply voltage: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
