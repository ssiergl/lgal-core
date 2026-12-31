// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/display/pictures.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include "display_texts.h"

LV_IMAGE_DECLARE(lgal_logo);  // tools/logo.py

namespace lgal::display {
namespace {

constexpr int kRowHeight = 42, kRowGap = 4;
constexpr int kInside = kWidth - 2 * kMargin;

}  // namespace

std::string clock(int minute) {
    if (minute < 0) return "";
    char out[8];
    std::snprintf(out, sizeof(out), "%d:%02d", minute / 60 % 24, minute % 60);
    return out;
}

bool offline(const Device& d) { return d.configured && d.net == Device::Net::None; }

std::string corner(const Device& d) {
    std::string out = d.net == Device::Net::Lan ? "LAN" : d.net == Device::Net::Wifi ? text(Text::wifi) : "";
    if (const std::string now = clock(d.minute); !now.empty()) out += (out.empty() ? "" : " · ") + now;
    return out;
}

Menu::Menu(Frame& frame, const char* title, std::vector<Entry> entries, int selected)
    : entries_(std::move(entries)), selected_(std::min<int>(selected, entries_.size() - 1)) {
    lv_obj_t* area = frame.area();
    label(area, kMargin, 0, Font::Title, kText, title);
    for (int i = 0; i < kRows; ++i) {
        rows_[i] = box(area, kMargin, 40 + i * (kRowHeight + kRowGap), kInside - 12, kRowHeight, kCard, 10);
        texts_[i] = label(rows_[i], 0, 9, Font::Text, kText);
        place(texts_[i], 16, kInside - 44);
    }
    track_ = box(area, kWidth - kMargin - 4, 40, 4, kRows * (kRowHeight + kRowGap) - kRowGap, kCard, 2);
    thumb_ = box(track_, 0, 0, 4, 20, kField, 2);
    draw();
}

void Menu::next() {
    selected_ = (selected_ + 1) % static_cast<int>(entries_.size());
    draw();
}

void Menu::draw() {
    const int count = static_cast<int>(entries_.size());
    // the next entry is always seen, so that it is clear that there is more
    const int first = std::clamp(selected_ - kRows + 2, 0, std::max(0, count - kRows));
    for (int i = 0; i < kRows; ++i) {
        const int at = first + i;
        show(rows_[i], at < count);
        if (at >= count) continue;
        set_text(texts_[i], entries_[at].text);
        set_fill(rows_[i], at == selected_ ? kAccent : kCard);
        set_colour(texts_[i], at == selected_ ? kAccentInk : kText);
    }
    show(track_, count > kRows);
    const int height = kRows * (kRowHeight + kRowGap) - kRowGap;
    lv_obj_set_height(thumb_, height * kRows / std::max(count, kRows));
    lv_obj_set_y(thumb_, height * first / std::max(count, kRows));
}

Table::Table(Frame& frame, const char* title, int rows) {
    label(frame.area(), kMargin, 0, Font::Title, kText, title);
    for (int i = 0; i < rows; ++i) {
        const int y = 42 + i * 34;
        names_.push_back(label(frame.area(), 0, y, Font::Text, kMuted));
        values_.push_back(label(frame.area(), 0, y, Font::Text, kText));
        box(frame.area(), kMargin, y + 29, kInside, 1, kLine);
    }
}

void Table::set(int row, const char* name, const std::string& value, uint32_t colour) {
    const int w = std::min(width(Font::Text, value) + 2, kInside - 12 - width(Font::Text, name));
    place(names_[row], kMargin, kInside - w - 10);
    place(values_[row], kWidth - kMargin - w, w, LV_TEXT_ALIGN_RIGHT);
    set_text(names_[row], name);
    set_text(values_[row], value);
    set_colour(values_[row], colour);
}

Message::Message(Frame& frame, uint32_t colour, const char* title, const char* text) {
    box(frame.area(), kMargin, 8, 4, 180, colour, 2);
    title_ = label(frame.area(), 0, 4, Font::Title, kText);
    wrap(title_, kMargin + 22, kInside - 22, 2);
    text_ = label(frame.area(), 0, 80, Font::Text, kMuted);
    wrap(text_, kMargin + 22, kInside - 22, 4);
    set(title, text);
}

void Message::set(const char* title, const char* text) {
    lv_obj_set_y(text_, width(Font::Title, title) > kInside - 22 ? 80 : 44);
    set_text(title_, title);
    set_text(text_, text);
}

Progress::Progress(lv_obj_t* parent, int x, int y, int w, int h, uint32_t colour) : width_(w) {
    track_ = box(parent, x, y, w, h, kLine, h / 2);
    bar_ = box(track_, 0, 0, 0, h, colour, h / 2);
}

void Progress::set(int percent) { set_width(bar_, width_ * std::clamp(percent, 0, 100) / 100); }

Start::Start(lv_obj_t* screen) {
    lv_obj_t* logo = lv_image_create(screen);
    lv_image_set_src(logo, &lgal_logo);
    lv_obj_set_pos(logo, (kWidth - lgal_logo.header.w) / 2, 36);
    model_ = label(screen, 0, 214, Font::Title, kText);
    firmware_ = label(screen, 0, 252, Font::Text, kMuted);
    for (lv_obj_t* l : {model_, firmware_}) place(l, kMargin, kInside, LV_TEXT_ALIGN_CENTER);
}

void Start::update(const Device& d) {
    set_text(model_, d.model);
    set_text(firmware_, d.firmware);
}

Info::Info(Frame& frame) : table_(frame, text(Text::info), 5) {}

void Info::update(const Device& d) {
    const bool lan = d.net == Device::Net::Lan, wifi = d.net == Device::Net::Wifi;
    table_.set(0, text(Text::device), d.model);
    table_.set(1, text(Text::name), d.name);
    table_.set(2, text(Text::network), lan ? "LAN" : text(wifi ? Text::wifi : Text::no_network), lan || wifi ? kText : kWarn);
    table_.set(3, text(Text::address), d.address.empty() ? "–" : d.address);
    table_.set(4, text(Text::firmware), d.firmware);
}

Setup::Setup(Frame& frame) : table_(frame, text(Text::setup_on), 2) {
    wrap(label(frame.area(), 0, 126, Font::Text, kMuted, text(Text::setup_password)), kMargin, kInside, 2);
}

void Setup::update(const Device& d) {
    table_.set(0, text(Text::wifi), d.setup_name);
    table_.set(1, text(Text::address), d.setup_address);
}

Update::Update(Frame& frame)
    : percent_(label(frame.area(), 0, 56, Font::Value, kText)), bar_(frame.area(), kMargin, 118, kInside, 14, kAccent) {
    label(frame.area(), kMargin, 0, Font::Title, kText, text(Text::updating));
    place(percent_, kMargin, kInside, LV_TEXT_ALIGN_CENTER);
    place(label(frame.area(), 0, 154, Font::Text, kMuted, text(Text::updating_hint)), kMargin, kInside, LV_TEXT_ALIGN_CENTER);
}

void Update::update(const Device& d) {
    show(percent_, d.update > 0);
    set_text(percent_, std::to_string(d.update) + " %");
    bar_.set(d.update);
}

}  // namespace lgal::display
