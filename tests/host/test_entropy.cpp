// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the rule when the SAR ADC noise source may run.
#include <cstdio>

#include "lgal/entropy_core.h"

using namespace lgal::entropy;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

static void test_start() {
    Policy p;
    CHECK(!p.noise_source());  // not before init()
    p.adc_acquire();
    p.adc_release();
    CHECK(!p.noise_source());  // a lease before init() does not switch it on
    p.start();
    CHECK(p.noise_source());
}

static void test_radio() {
    Policy p;
    p.start();
    p.radio(true);
    CHECK(!p.noise_source());
    p.radio(false);
    CHECK(p.noise_source());
}

static void test_adc_lease() {
    Policy p;
    p.start();
    p.adc_acquire();
    CHECK(!p.noise_source());
    p.adc_acquire();  // nested or from a second task
    p.adc_release();
    CHECK(!p.noise_source());
    p.adc_release();
    CHECK(p.noise_source());
    p.adc_release();  // one release too many: stays on, no negative count
    CHECK(p.noise_source());
    p.adc_acquire();
    CHECK(!p.noise_source());
    p.adc_release();
    CHECK(p.noise_source());
}

static void test_radio_and_lease() {
    Policy p;
    p.start();
    p.radio(true);
    p.adc_acquire();
    CHECK(!p.noise_source());
    p.adc_release();
    CHECK(!p.noise_source());  // radio still on
    p.adc_acquire();
    p.radio(false);
    CHECK(!p.noise_source());  // lease still held
    p.adc_release();
    CHECK(p.noise_source());
}

int main() {
    test_start();
    test_radio();
    test_adc_lease();
    test_radio_and_lease();
    std::printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
