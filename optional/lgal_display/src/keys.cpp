// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/display/keys.h"

#include <algorithm>
#include <utility>

namespace lgal::display {

void Keys::update(bool left, bool right, uint32_t now_ms) {
    now_ms_ = now_ms;
    const bool in[2] = {left, right};
    if (!started_) {
        // a button that is down at the start does not count until it was released
        started_ = true;
        touched_ms_ = now_ms;
        done_ = left || right;
        for (int i = 0; i < 2; ++i) raw_[i] = now_[i] = in[i], raw_ms_[i] = now_ms;
        return;
    }
    for (int i = 0; i < 2; ++i) {
        if (in[i] != raw_[i]) raw_[i] = in[i], raw_ms_[i] = now_ms;
        if (raw_[i] != now_[i] && now_ms - raw_ms_[i] >= kDebounceMs) now_[i] = raw_[i];
    }

    const bool any = now_[0] || now_[1], both = now_[0] && now_[1];
    if (any) touched_ms_ = now_ms;
    if (now_ms - touched_ms_ > kLongMs) touched_ms_ = now_ms - kLongMs;  // so that it never starts again from 0
    if (both && !both_) both_ms_ = now_ms, done_ = false;
    both_ = both;
    if (both) {
        down_ = Key::None;
        if (!done_ && now_ms - both_ms_ >= kRestartMs) restart_ = done_ = true;
        return;
    }
    if (!any) {
        if (down_ != Key::None && !done_) pressed_ = down_;
        down_ = Key::None;
        done_ = false;
        return;
    }
    const Key key = now_[0] ? Key::Left : Key::Right;
    if (down_ == Key::None) {
        // the second one of two that were released one after the other is no press
        if (both_ms_ && now_ms - both_ms_ < 1000) done_ = true;
        if (!done_) down_ = key, since_ms_ = now_ms;
    } else if (!done_ && now_ms - since_ms_ >= kHoldMs) {
        held_ = down_;
        done_ = true;
    }
}

Key Keys::pressed() { return std::exchange(pressed_, Key::None); }
Key Keys::held() { return std::exchange(held_, Key::None); }
bool Keys::restart() { return std::exchange(restart_, false); }

float Keys::progress() const {
    if (down_ == Key::None) return 0;
    return done_ ? 1.0f : std::min(1.0f, static_cast<float>(now_ms_ - since_ms_) / kHoldMs);
}

}  // namespace lgal::display
