// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests of the display (optional/lgal_display), the parts without LVGL: its two buttons, its brightness and
// its numbers and dates in every language
#include <cmath>
#include <cstdio>
#include <string>

#include "lgal/display/keys.h"
#include "lgal/display/language.h"
#include "lgal/display/light.h"

using namespace lgal::display;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

// ---------------------------------------------------------------------------
// The buttons as the task reads them, every 20 ms
struct Hand {
    Keys keys;
    uint32_t now = 1000;
    Hand() { keys.update(false, false, now); }
    void both(bool left, bool right, uint32_t ms) {
        for (const uint32_t end = now + ms; now != end;) now += 20, keys.update(left, right, now);
    }
    void left(uint32_t ms) { both(true, false, ms); }
    void right(uint32_t ms) { both(false, true, ms); }
    void none(uint32_t ms = 200) { both(false, false, ms); }
};

static void test_press() {
    std::printf("Buttons: press and hold\n");
    Hand h;
    h.left(100);
    CHECK(h.keys.down() == Key::Left && h.keys.pressed() == Key::None);  // only when it is released
    h.none();
    CHECK(h.keys.pressed() == Key::Left && h.keys.pressed() == Key::None && h.keys.down() == Key::None);
    h.right(1500);
    CHECK(std::fabs(h.keys.progress() - 0.5f) < 0.03f && h.keys.held() == Key::None);
    h.none();
    CHECK(h.keys.pressed() == Key::Right);  // not long enough for a hold
    h.right(3100);
    CHECK(h.keys.held() == Key::Right && h.keys.held() == Key::None && h.keys.progress() == 1);
    h.right(4000);
    h.none();
    CHECK(h.keys.held() == Key::None && h.keys.pressed() == Key::None);  // a hold is no press as well

    // a contact that bounces, and one that is down for a moment only
    for (int i = 0; i < 4; ++i) h.left(20), h.none(20);
    h.left(100);
    for (int i = 0; i < 4; ++i) h.none(20), h.left(20);
    h.none();
    CHECK(h.keys.pressed() == Key::Left && h.keys.pressed() == Key::None);
    h.right(20);
    h.none();
    CHECK(h.keys.pressed() == Key::None);
}

static void test_together() {
    std::printf("Buttons: both together\n");
    Hand h;
    h.left(100);
    h.both(true, true, 4900);
    CHECK(!h.keys.restart() && h.keys.down() == Key::None);
    h.both(true, true, 300);
    CHECK(h.keys.restart() && !h.keys.restart());
    h.both(true, true, 6000);
    CHECK(!h.keys.restart());  // only once
    h.right(100);  // released one after the other
    h.none();
    CHECK(h.keys.pressed() == Key::None && h.keys.held() == Key::None);
    h.both(true, true, 200);
    h.left(200);
    h.none();
    CHECK(h.keys.pressed() == Key::None && !h.keys.restart());
    h.none(1000);
    h.left(100);
    h.none();
    CHECK(h.keys.pressed() == Key::Left);
}

static void test_no_effect() {
    std::printf("Buttons: without an effect\n");
    Keys k;  // down when the device starts
    k.update(true, false, 0);
    for (uint32_t t = 20; t < 5000; t += 20) k.update(true, false, t);
    CHECK(k.held() == Key::None && k.down() == Key::None);
    for (uint32_t t = 5000; t < 5200; t += 20) k.update(false, false, t);
    CHECK(k.pressed() == Key::None);

    Hand h;  // pressed to switch on the display
    h.left(60);
    h.keys.ignore();
    h.left(4000);
    h.none();
    CHECK(h.keys.pressed() == Key::None && h.keys.held() == Key::None);
    h.keys.ignore();  // nothing is down
    h.left(100);
    h.none();
    CHECK(h.keys.pressed() == Key::Left);

    CHECK(h.keys.idle_ms(h.now) > 0 && h.keys.idle_ms(h.now) < 300);
    // a counter that starts again from 0 after 49 days is no press
    for (uint32_t day = 0; day < 120; ++day) {
        h.now += 24 * 3600 * 1000;
        h.keys.update(false, false, h.now);
        CHECK(h.keys.idle_ms(h.now) >= 24 * 3600 * 1000);
    }
}

// ---------------------------------------------------------------------------
static void test_brightness() {
    std::printf("Brightness\n");
    Brightness b;
    CHECK(valid(b) && b.normal == 25 && !b.night.enabled && b.night.brightness == 5);
    constexpr uint32_t kIdle = 3600 * 1000;
    CHECK(percent(b, {.idle_ms = 0}) == 100 && percent(b, {.idle_ms = kBrightMs - 1}) == 100 && percent(b, {.idle_ms = kBrightMs}) == 25);
    CHECK(percent(b, {.idle_ms = kIdle, .alarm = true}) == 100 && percent(b, {.idle_ms = kIdle, .busy = true}) == 100);
    b.night.enabled = true;
    CHECK(percent(b, {.idle_ms = kIdle, .minute = 23 * 60}) == 5 && percent(b, {.idle_ms = kIdle, .minute = 12 * 60}) == 25);
    CHECK(percent(b, {.idle_ms = kIdle, .minute = -1}) == 25);  // no valid time: it is never night
    b.night.brightness = 0;
    CHECK(percent(b, {.idle_ms = kIdle, .minute = 60}) == 0 && percent(b, {.idle_ms = 0, .minute = 60}) == 100);
    CHECK(percent(b, {.idle_ms = kIdle, .alarm = true, .minute = 60}) == 100);
    b.normal = kLowest - 1;
    CHECK(!valid(b));
    b.normal = 101;
    CHECK(!valid(b));
    b = {.normal = 100, .night = {.enabled = true, .start_min = 1440}};
    CHECK(!valid(b));

    CHECK(duty(0) == 0 && std::fabs(duty(100) - 1) < 1e-6f && duty(5) > 0 && duty(5) < 0.01f);
    float light = 0;
    int up = 0, down = 0;
    while (light < 1 && up < 100) light = fade(light, 1), ++up;
    CHECK(light == 1 && up <= 11);
    while (light > duty(25) && down < 100) light = fade(light, duty(25)), ++down;
    CHECK(light == duty(25) && down > 40 && down < 60);
}

// ---------------------------------------------------------------------------
static void test_language() {
    std::printf("Numbers and dates\n");
    struct {
        const char *code, *number, *date;
    } const kAll[] = {
        {"en", "8.21", "2026-07-03"}, {"de", "8,21", "03.07.2026"}, {"fr", "8,21", "03/07/2026"},
        {"es", "8,21", "03/07/2026"}, {"it", "8,21", "03/07/2026"}, {"nl", "8,21", "03/07/2026"},
        {"pl", "8,21", "03.07.2026"}, {"tr", "8,21", "03.07.2026"}, {"zh", "8.21", "2026-07-03"},
    };
    int n = 0;
    for (const auto& l : kAll) {
        set_language(l.code);
        CHECK(language() == n++ && number(8.214f, 2) == l.number && date(2026, 7, 3) == l.date);
    }
    set_language("de-AT");
    CHECK(language() == 1);
    set_language("xx");
    CHECK(language() == 0);
    set_language("");
    CHECK(language() == 0 && number(NAN, 1) == "–" && number(1413, 0) == "1413");
    CHECK(number(-0.4f, 0) == "0" && number(-0.04f, 1) == "0.0" && number(-0.6f, 0) == "-1");  // no "-0"
    CHECK(fill("{v} of {n}: {v}", {{"v", "1"}, {"n", "3"}, {"x", "?"}}) == "1 of 3: {v}");  // each place once
    CHECK(fill("{a}", {{"a", "{b}"}, {"b", "c"}}) == "c");
}

int main() {
    test_press();
    test_together();
    test_no_effect();
    test_brightness();
    test_language();
    std::printf("Display: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
