// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/display/look.h"

#include <algorithm>
#include <functional>
#include <string_view>

LV_FONT_DECLARE(lgal_font_16);
LV_FONT_DECLARE(lgal_font_20);
LV_FONT_DECLARE(lgal_font_26);
LV_FONT_DECLARE(lgal_font_44);
LV_FONT_DECLARE(lgal_font_120);

namespace lgal::display {
namespace {

constexpr int kPill = 176, kPillHeight = 36;
constexpr int kCorner = 140, kState = kMargin + 22, kStateWidth = kWidth - kMargin - kCorner - 4 - kState;  // the top

lv_color_t rgb(uint32_t c) { return lv_color_hex(c); }

// LVGL shortens a text that is too long in its place, so that it cannot be compared with the next one
void* mark(const char* text) { return reinterpret_cast<void*>(std::hash<std::string_view>{}(text)); }

void write(lv_obj_t* l, const char* text) {
    lv_label_set_text(l, text);
    lv_obj_set_user_data(l, mark(text));
}

}  // namespace

const lv_font_t* font(Font f) {
    switch (f) {
        case Font::Small: return &lgal_font_16;
        case Font::Text: return &lgal_font_20;
        case Font::Title: return &lgal_font_26;
        case Font::Value: return &lgal_font_44;
        default: return &lgal_font_120;
    }
}

lv_obj_t* label(lv_obj_t* parent, int x, int y, Font f, uint32_t colour, const char* text) {
    lv_obj_t* l = lv_label_create(parent);
    write(l, text);
    lv_obj_set_style_text_font(l, font(f), 0);
    lv_obj_set_style_text_color(l, rgb(colour), 0);
    lv_obj_set_pos(l, x, y);
    return l;
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t colour, int radius) {
    lv_obj_t* b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_scrollable(b, false);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, rgb(colour), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, radius, 0);
    return b;
}

void place(lv_obj_t* l, int x, int w, lv_text_align_t align) {
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_x(l, x);
    lv_obj_set_size(l, w, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
    lv_obj_set_style_text_align(l, align, 0);
}

void wrap(lv_obj_t* l, int x, int w, int lines) {
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_x(l, x);
    lv_obj_set_style_text_line_space(l, 4, 0);
    lv_obj_set_size(l, w, lines * (lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)) + 4) - 4);
}

int width(Font f, const std::string& text) {
    lv_point_t size;
    lv_text_get_size(&size, text.c_str(), font(f), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

void set_text(lv_obj_t* l, const char* text) {
    if (lv_obj_get_user_data(l) != mark(text)) write(l, text);
}

void set_colour(lv_obj_t* l, uint32_t colour) {
    if (!lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), rgb(colour))) lv_obj_set_style_text_color(l, rgb(colour), 0);
}

void set_fill(lv_obj_t* b, uint32_t colour) {
    if (!lv_color_eq(lv_obj_get_style_bg_color(b, LV_PART_MAIN), rgb(colour))) lv_obj_set_style_bg_color(b, rgb(colour), 0);
}

void set_width(lv_obj_t* b, int w) {
    if (lv_obj_get_style_width(b, LV_PART_MAIN) != w) lv_obj_set_width(b, w);
}

void show(lv_obj_t* obj, bool shown) {
    if (lv_obj_is_hidden(obj) == shown) lv_obj_set_hidden(obj, !shown);
}

Frame::Frame(lv_obj_t* screen, Place keys) {
    lv_obj_clean(screen);
    lv_obj_remove_style_all(screen);
    lv_obj_set_style_bg_color(screen, rgb(kBack), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    dot_ = box(screen, kMargin, 17, 12, 12, kMuted, 6);
    state_ = label(screen, 0, 11, Font::Text, kText);
    place(state_, kState, kStateWidth);
    corner_ = label(screen, 0, 11, Font::Text, kMuted);
    place(corner_, kWidth - kMargin - kCorner, kCorner, LV_TEXT_ALIGN_RIGHT);
    area_ = box(screen, 0, kHead, kWidth, kHeight - kHead - kFoot, kBack);
    left_ = pill(screen, keys.left);
    right_ = pill(screen, keys.right);
}

Frame::Pill Frame::pill(lv_obj_t* screen, int x) {
    Pill p;
    p.box = box(screen, x - kPill / 2, kHeight - kPillHeight - 8, kPill, kPillHeight, kCard, kPillHeight / 2);
    lv_obj_set_style_border_width(p.box, 1, 0);
    lv_obj_set_style_border_color(p.box, rgb(kField), 0);
    lv_obj_set_style_clip_corner(p.box, true, 0);
    p.bar = box(p.box, -1, -1, 0, kPillHeight, kAccent);
    p.text = label(p.box, 0, 5, Font::Text, kText);
    place(p.text, 6, kPill - 14, LV_TEXT_ALIGN_CENTER);
    return p;
}

void Frame::state(uint32_t colour, const char* text) {
    set_fill(dot_, colour);
    set_colour(state_, colour == kOk ? static_cast<uint32_t>(kText) : colour);
    if (lv_obj_get_user_data(state_) == mark(text)) return;
    const bool small = width(Font::Text, text) > kStateWidth;  // rather than cut off
    lv_obj_set_style_text_font(state_, font(small ? Font::Small : Font::Text), 0);
    lv_obj_set_y(state_, small ? 13 : 11);
    place(state_, kState, kStateWidth);
    write(state_, text);
}

void Frame::corner(const char* text, uint32_t colour) {
    set_colour(corner_, colour);
    set_text(corner_, text);
}

void Frame::set(Pill& p, const Button& b) {
    show(p.box, b.text != nullptr);
    if (!b.text) return;
    set_text(p.text, b.text);
    p.hold = b.hold;
    p.active = b.active;
}

void Frame::buttons(const Button& left, const Button& right) {
    set(left_, left);
    set(right_, right);
}

void Frame::pressed(int key, float progress) {
    for (Pill* p : {&left_, &right_}) {
        const bool down = p->active && key == (p == &left_ ? 1 : 2);
        const bool full = down && (!p->hold || progress >= 1);
        set_fill(p->box, full ? kAccent : kCard);
        set_width(p->bar, down && p->hold ? static_cast<int>(progress * kPill) : 0);
        set_colour(p->text, !p->active ? kField : full || (down && progress > 0.6f) ? kAccentInk : kText);
    }
}

}  // namespace lgal::display
