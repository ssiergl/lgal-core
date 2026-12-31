// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// What all pictures are made of: colours, fonts, texts and boxes, and the frame with the state at the top and what
// the two buttons do at the bottom. Only LVGL, no ESP-IDF: the same code draws the preview on a computer.
// All of this belongs to the task of the display.

#include <cstdint>
#include <string>

#include "lvgl.h"

namespace lgal::display {

constexpr int kWidth = 480, kHeight = 320;
constexpr int kHead = 44, kFoot = 52;  // heights of the frame
constexpr int kMargin = 20;

// Those of the web pages in the dark (web/lgal.css of the brand)
enum Colour : uint32_t {
    kBack = 0x08131c,
    kCard = 0x0f2130,
    kLine = 0x1e384c,
    kField = 0x54768f,
    kText = 0xe2edf4,
    kMuted = 0x86a1b4,
    kAccent = 0x38c6d9,
    kAccentInk = 0x04222a,
    kOk = 0x3ccf91,
    kWarn = 0xf2b545,
    kAlarm = 0xff6b6b,
    kAlarmFill = 0xb32626,
    kService = 0xa78bfa,
};

// 16, 20 and 26 px have all characters, 44 and 120 px only those of values
enum class Font : uint8_t { Small, Text, Title, Value, Large };
const lv_font_t* font(Font f);

// Everything is placed by its upper left corner in the parent, a label by its baseline-independent box
lv_obj_t* label(lv_obj_t* parent, int x, int y, Font f, uint32_t colour, const char* text = "");
lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t colour, int radius = 0);
// Within a width: at its left edge, in its middle or at its right edge. A text that is too long ends in "…"
void place(lv_obj_t* label, int x, int w, lv_text_align_t align = LV_TEXT_ALIGN_LEFT);
void wrap(lv_obj_t* label, int x, int w, int lines);  // over so many lines
int width(Font f, const std::string& text);             // of a line, in pixels

// These only draw again when something changed
void set_text(lv_obj_t* label, const char* text);
inline void set_text(lv_obj_t* label, const std::string& text) { set_text(label, text.c_str()); }
void set_colour(lv_obj_t* label, uint32_t colour);
void set_fill(lv_obj_t* box, uint32_t colour);
void set_width(lv_obj_t* box, int w);
void show(lv_obj_t* obj, bool shown);

class Frame {
public:
    // key_x: where the buttons are, in pixels from the left
    struct Place {
        int left = 103, right = 377;
    };
    Frame(lv_obj_t* screen, Place keys);

    void state(uint32_t colour, const char* text);  // a long text in smaller letters
    void corner(const char* text, uint32_t colour = kMuted);  // on the right: network and time

    struct Button {
        const char* text = nullptr;  // nullptr: does nothing here
        bool active = true;
        bool hold = false;  // has to be held, a bar shows for how long
    };
    void buttons(const Button& left, const Button& right);
    void pressed(int key, float progress);  // key: 0 none, 1 left, 2 right

    lv_obj_t* area() const { return area_; }  // between top and bottom

private:
    struct Pill {
        lv_obj_t *box, *bar, *text;
        bool hold = false, active = true;
    };
    Pill pill(lv_obj_t* screen, int x);
    static void set(Pill& p, const Button& b);

    lv_obj_t *area_, *dot_, *state_, *corner_;
    Pill left_, right_;
};

}  // namespace lgal::display
