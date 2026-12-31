// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// How bright the display is. Its LEDs age with the light they give, and the devices run all year: it is dimmed
// until somebody presses a button or an alarm wants to be seen. Without ESP-IDF, for the host tests.

#include <cstdint>

#include "lgal/led_night.h"

namespace lgal::display {

struct Brightness {
    uint8_t normal = 25;  // percent
    // the same as for the status light, except that a display is not off unless somebody wants that
    led::NightMode night{.brightness = 5};
};
inline constexpr uint8_t kLowest = 5;  // of the normal brightness: there is something to see
inline bool valid(const Brightness& b) { return b.normal >= kLowest && b.normal <= 100 && led::valid(b.night); }

inline constexpr uint8_t kBright = 100;
inline constexpr uint32_t kBrightMs = 60 * 1000;  // after the last press

struct Moment {
    uint32_t idle_ms = 0;  // since the last press
    bool alarm = false;    // one that nobody has acknowledged
    bool busy = false;     // somebody works at the display, for example calibrates
    int minute = -1;       // of the day, -1: the time is not known, then it is never night
};
uint8_t percent(const Brightness& b, const Moment& m);

// The eye sees steps of the duty cycle by their ratio: percent to duty cycle, 0 to 1
float duty(uint8_t percent);
// From one duty cycle to another, once per picture: quickly up, slowly down
float fade(float now, float wanted);

}  // namespace lgal::display
