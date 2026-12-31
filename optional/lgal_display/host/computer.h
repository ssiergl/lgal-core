// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The display on a computer: LVGL draws into memory. For the preview in the mock of a device and for its tests.

#include <cstdint>
#include <vector>

#include "lgal/display/look.h"

namespace lgal::display {

class Computer {
public:
    Computer();
    lv_obj_t* screen() const { return lv_screen_active(); }
    // Draws what has changed up to this time. true: the picture is another one
    bool run(uint32_t now_ms);
    // Rows from the top, for each pixel red, green and blue, 0 to 255; before each row a 0, as PNG wants it
    std::vector<uint8_t> picture() const;

private:
    static void flush(lv_display_t* d, const lv_area_t* a, uint8_t* pixels);
    std::vector<uint16_t> buffer_, pixels_;
    bool changed_ = false;
};

}  // namespace lgal::display
