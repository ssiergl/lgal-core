// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Pictures that every device can use. They fill the middle of a Frame (look.h), only the first one has the whole
// screen. A picture belongs to its frame: with the next frame its objects are gone.

#include <string>
#include <vector>

#include "lgal/display/device.h"
#include "lgal/display/look.h"

namespace lgal::display {

std::string clock(int minute);         // "14:05", empty when it is not known
std::string corner(const Device& d);   // for the corner of a frame: network and time
bool offline(const Device& d);         // it has been set up, but there is no network

class Menu {
public:
    struct Entry {
        std::string text;
        bool hold = false;  // the button has to be held for it
        int id = 0;
    };
    Menu(Frame& frame, const char* title, std::vector<Entry> entries, int selected = 0);
    void next();
    const Entry& entry() const { return entries_[selected_]; }
    int selected() const { return selected_; }

private:
    static constexpr int kRows = 4;
    void draw();
    std::vector<Entry> entries_;
    int selected_;
    lv_obj_t *rows_[kRows], *texts_[kRows], *track_, *thumb_;
};

// Names on the left, values on the right
class Table {
public:
    Table(Frame& frame, const char* title, int rows);
    void set(int row, const char* name, const std::string& value, uint32_t colour = kText);

private:
    std::vector<lv_obj_t*> names_, values_;
};

class Message {
public:
    Message(Frame& frame, uint32_t colour, const char* title, const char* text);
    void set(const char* title, const char* text);

private:
    lv_obj_t *title_, *text_;
};

class Progress {
public:
    Progress(lv_obj_t* parent, int x, int y, int w, int h, uint32_t colour);
    void set(int percent);
    void colour(uint32_t c) { set_fill(bar_, c); }
    void show(bool shown) { lgal::display::show(track_, shown); }

private:
    int width_;
    lv_obj_t *track_, *bar_;
};

// ---- of what a device tells about itself ----

class Start {  // the logo, its name and the version; without a frame
public:
    explicit Start(lv_obj_t* screen);
    void update(const Device& d);

private:
    lv_obj_t *model_, *firmware_;
};

class Info {
public:
    explicit Info(Frame& frame);
    void update(const Device& d);

private:
    Table table_;
};

class Setup {  // how to get into the setup Wi-Fi
public:
    explicit Setup(Frame& frame);
    void update(const Device& d);

private:
    Table table_;
};

class Update {  // of the firmware
public:
    explicit Update(Frame& frame);
    void update(const Device& d);

private:
    lv_obj_t* percent_;
    Progress bar_;
};

}  // namespace lgal::display
