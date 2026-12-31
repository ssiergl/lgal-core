// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The panel ST7796S as display of LVGL, and its backlight. Only for the task of the display.

#include "esp_lcd_panel_ops.h"
#include "lgal/display/display.h"

namespace lgal::display {

class Panel {
public:
    esp_err_t begin(const Pins& pins);  // stays dark
    void restart();                     // resets it, then everything has to be drawn again; dark until light()
    void light(float duty);             // 0 to 1

private:
    esp_err_t wake();
    static void flush(lv_display_t* d, const lv_area_t* area, uint8_t* pixels);

    esp_lcd_panel_handle_t panel_ = nullptr;
    bool turned_ = false;
};

}  // namespace lgal::display
