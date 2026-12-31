// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <string>

namespace lgal::display {

// What a device tells about itself, for the pictures that every device has (pictures.h)
struct Device {
    std::string model;     // "LGAL Meter pH"
    std::string name;      // host name
    std::string firmware;  // version
    enum class Net : uint8_t { None, Lan, Wifi } net = Net::None;
    std::string address;  // IP, empty without a network
    bool setup = false;   // the setup Wi-Fi is on
    std::string setup_name, setup_address;
    bool configured = true;  // the setup in the web pages is done
    int minute = -1;         // local time, minutes of the day; -1: not known
    int update = -1;         // percent of a firmware update that is running, 0: not known, -1: none is
};

}  // namespace lgal::display
