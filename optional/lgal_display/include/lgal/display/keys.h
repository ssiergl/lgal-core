// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The two buttons below the display. Without ESP-IDF, for the host tests and the preview on a computer.

#include <cstdint>

namespace lgal::display {

enum class Key : uint8_t { None, Left, Right };

class Keys {
public:
    static constexpr uint32_t kDebounceMs = 30;
    static constexpr uint32_t kHoldMs = 3000;     // for what should not happen by accident
    static constexpr uint32_t kRestartMs = 5000;  // both together: the display starts again

    // Regularly, with what the buttons are like at the moment
    void update(bool left, bool right, uint32_t now_ms);

    // Each of them only once. A press counts when the button is released, a hold as soon as it was long
    // enough; what was held or pressed together with the other button is no press.
    Key pressed();
    Key held();
    bool restart();

    Key down() const { return down_; }  // the only one that is down
    float progress() const;             // of the hold: 0 to 1
    // How long nobody has touched a button, a day at most
    uint32_t idle_ms(uint32_t now_ms) const { return now_ms - touched_ms_; }
    // What is down now has no more effect: it was only pressed to switch on a display that was off
    void ignore() { done_ = down_ != Key::None || done_; }

private:
    static constexpr uint32_t kLongMs = 24 * 3600 * 1000;
    bool raw_[2] = {}, now_[2] = {};
    uint32_t raw_ms_[2] = {};
    bool started_ = false;
    Key down_ = Key::None, pressed_ = Key::None, held_ = Key::None;
    bool done_ = false;  // this touch has had its effect: nothing more until both are released
    bool restart_ = false;
    uint32_t since_ms_ = 0, both_ms_ = 0, now_ms_ = 0, touched_ms_ = 0;
    bool both_ = false;
};

}  // namespace lgal::display
