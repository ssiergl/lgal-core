// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// States of the supply voltage behind a sense input. Pure logic, host-tested
// (tests/host/test_supply.cpp); supply.cpp measures. The device gives the
// thresholds of its board:
//   Missing  below missing_mv: the board has no supply and runs from USB only.
//            Its 3.3 V rail is then back-fed through the I/O pins, so the
//            peripherals on it (LAN, clock module) are left alone
//   Low      from missing_mv to low_mv: undervoltage
//   Ok       from low_mv
// Both thresholds have a hysteresis; after the boot measurement a change needs
// kConfirm readings in a row.

#include <cstdint>

namespace lgal::supply {

enum class State : uint8_t {
    None,  // board without sense input
    Ok,
    Low,
    Missing,
};

struct Limits {
    uint32_t missing_mv = 0;
    uint32_t low_mv = 0;  // not below missing_mv
    uint32_t hysteresis_mv = 500;
};

inline constexpr int kConfirm = 3;

// State of one reading in mV; prev (Ok, Low, Missing) shifts the thresholds
// by the hysteresis, None = plain thresholds (boot measurement)
State classify(uint32_t mv, const Limits& limits, State prev = State::None);

const char* state_name(State s);  // "none", "ok", "low", "missing"

// Debounced state after the boot measurement
class Tracker {
public:
    Tracker() = default;  // no sense input: stays None
    Tracker(const Limits& limits, State boot) : limits_(limits), state_(boot) {}
    // New reading in mV; true = the state changed
    bool update(uint32_t mv);
    State state() const { return state_; }
    // The supply came back after it was missing (at boot or later): the
    // peripherals of the rail have to start again. Stays set.
    bool returned() const { return returned_; }

private:
    Limits limits_;
    State state_ = State::None;
    State pending_ = State::None;
    int count_ = 0;
    bool returned_ = false;
};

}  // namespace lgal::supply
