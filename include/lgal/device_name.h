// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Device name and host name (pure logic, host-testable).
//
// The user gives the device a name ("Reef tank living room"). The host name
// (DHCP, mDNS "<host>.local") follows from it as a slug ("reef-tank-living-
// room"); in pro mode it can be set on its own. Without a name and without
// an own host name the factory host name "lgal-<type>-xxxx" stays.
//
// A device that is built in several kinds from the same board and firmware lists them in
// CONFIG_LGAL_DEVICE_KINDS, each as "<id>=<text>": "ph=pH,ec=EC". The id is part of the factory host
// name, the text of the names people read ("LGAL Meter pH").

#include <cstddef>
#include <string>
#include <string_view>

namespace lgal::devname {

inline constexpr size_t kNameMax = 32;  // bytes (UTF-8)
inline constexpr size_t kHostMax = 32;  // characters, one DNS label

// Up to kNameMax bytes, no control characters, not only spaces ("" = no name)
bool valid_name(const char* s);
// 1..kHostMax of a-z, 0-9 and "-", not starting or ending with "-"
bool valid_host(const char* s);
// Host name from a name: lower case, umlauts as ae/oe/ue/ss, accents
// dropped, every other run of characters becomes one "-"; "" if nothing is left
std::string slug(const char* name);
// Host name in use: own host name, else the slug of the name, else fallback
std::string effective(const char* name, const char* host, const std::string& fallback);

// Factory host name "lgal-<type>-<kind>-<id>", without a kind "lgal-<type>-<id>"
std::string factory_host(std::string_view type, std::string_view kind, std::string_view id);

// Text of a kind, "" when the list does not have it
constexpr std::string_view kind_text(std::string_view kinds, std::string_view kind) {
    while (!kind.empty() && !kinds.empty()) {
        const std::string_view one = kinds.substr(0, kinds.find(','));
        const size_t eq = one.find('=');
        if (eq != one.npos && one.substr(0, eq) == kind) return one.substr(eq + 1);
        kinds.remove_prefix(one.size() < kinds.size() ? one.size() + 1 : one.size());
    }
    return {};
}

// Checked when building (src/device.cpp): every kind of the list has an id of a-z and 0-9 that is not
// there twice, a text, and a factory host name within kHostMax. "" = a device without kinds
constexpr bool valid_kinds(std::string_view type, std::string_view kinds) {
    constexpr size_t kAround = std::string_view("lgal---xxxx").size();
    while (!kinds.empty()) {
        const std::string_view one = kinds.substr(0, kinds.find(','));
        const std::string_view id = one.substr(0, one.find('='));
        if (id.empty() || one.size() < id.size() + 2 || kAround + type.size() + id.size() > kHostMax) return false;
        for (const char c : id)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
        if (one.size() == kinds.size()) return true;
        kinds.remove_prefix(one.size() + 1);
        if (kinds.empty() || !kind_text(kinds, id).empty()) return false;
    }
    return true;
}

}  // namespace lgal::devname
