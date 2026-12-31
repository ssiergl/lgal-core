// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "computer.h"

#include <algorithm>
#include <cstring>

namespace lgal::display {
namespace {

uint32_t now = 0;

}  // namespace

Computer::Computer() : buffer_(kWidth * kHeight), pixels_(kWidth * kHeight) {
    lv_init();
    lv_tick_set_cb([] { return now; });
    lv_display_t* d = lv_display_create(kWidth, kHeight);
    lv_display_set_buffers(d, buffer_.data(), nullptr, buffer_.size() * sizeof(uint16_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    lv_display_set_user_data(d, this);
}

void Computer::flush(lv_display_t* d, const lv_area_t* a, uint8_t* pixels) {
    auto& self = *static_cast<Computer*>(lv_display_get_user_data(d));
    const int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; ++y, pixels += w * 2) {
        uint16_t* to = &self.pixels_[y * kWidth + a->x1];
        if (std::memcmp(to, pixels, w * 2) == 0) continue;
        std::memcpy(to, pixels, w * 2);
        self.changed_ = true;
    }
    lv_display_flush_ready(d);
}

bool Computer::run(uint32_t now_ms) {
    now = now_ms;
    changed_ = false;
    lv_timer_handler();
    lv_refr_now(nullptr);
    return changed_;
}

std::vector<uint8_t> Computer::picture() const {
    std::vector<uint8_t> out;
    out.reserve(kHeight * (1 + kWidth * 3));
    for (int y = 0; y < kHeight; ++y) {
        out.push_back(0);
        for (int x = 0; x < kWidth; ++x) {
            const uint16_t p = pixels_[y * kWidth + x];
            const int r = p >> 11, g = p >> 5 & 63, b = p & 31;
            out.push_back(r << 3 | r >> 2);
            out.push_back(g << 2 | g >> 4);
            out.push_back(b << 3 | b >> 2);
        }
    }
    return out;
}

}  // namespace lgal::display
