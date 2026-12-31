// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/display/light.h"

#include <algorithm>
#include <cmath>

namespace lgal::display {

uint8_t percent(const Brightness& b, const Moment& m) {
    if (m.alarm || m.busy || m.idle_ms < kBrightMs) return kBright;
    const bool night = b.night.enabled && led::in_window(b.night.start_min, b.night.end_min, m.minute);
    return night ? b.night.brightness : b.normal;
}

float duty(uint8_t percent) { return percent ? std::pow(static_cast<float>(percent) / 100, 1.8f) : 0; }

float fade(float now, float wanted) { return now + std::clamp(wanted - now, -0.02f, 0.1f); }

}  // namespace lgal::display
