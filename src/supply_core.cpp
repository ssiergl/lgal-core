// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/supply_core.h"

namespace lgal::supply {
namespace {
uint32_t minus(uint32_t mv, uint32_t hysteresis) { return mv > hysteresis ? mv - hysteresis : 0; }
}  // namespace

State classify(uint32_t mv, const Limits& limits, State prev) {
    uint32_t missing = limits.missing_mv, low = limits.low_mv;
    switch (prev) {
        case State::Missing:  // has to rise clearly above a threshold to leave
            missing += limits.hysteresis_mv;
            low += limits.hysteresis_mv;
            break;
        case State::Low:
            missing = minus(missing, limits.hysteresis_mv);
            low += limits.hysteresis_mv;
            break;
        case State::Ok:  // has to fall clearly below a threshold to leave
            missing = minus(missing, limits.hysteresis_mv);
            low = minus(low, limits.hysteresis_mv);
            break;
        case State::None:
            break;
    }
    if (mv < missing) return State::Missing;
    if (mv < low) return State::Low;
    return State::Ok;
}

const char* state_name(State s) {
    switch (s) {
        case State::None: return "none";
        case State::Ok: return "ok";
        case State::Low: return "low";
        case State::Missing: return "missing";
    }
    return "none";
}

bool Tracker::update(uint32_t mv) {
    if (state_ == State::None) return false;
    const State c = classify(mv, limits_, state_);
    if (c == state_) {
        count_ = 0;
        return false;
    }
    if (c != pending_) {
        pending_ = c;
        count_ = 0;
    }
    if (++count_ < kConfirm) return false;
    if (state_ == State::Missing) returned_ = true;
    state_ = c;
    count_ = 0;
    return true;
}

}  // namespace lgal::supply
