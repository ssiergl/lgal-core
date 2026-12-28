// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Address of a client of the web server. No ESP dependencies
// (host tests: tests/host/test_auth.cpp).

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace lgal {

// The 16 bytes of the socket: an IPv6 address, an IPv4 one as ::ffff:a.b.c.d.
// All zero = unknown.
struct ClientAddr {
    std::array<uint8_t, 16> bytes{};

    static ClientAddr from_ipv4(uint32_t ip) {  // network byte order
        ClientAddr a;
        a.bytes[10] = a.bytes[11] = 0xFF;
        std::memcpy(&a.bytes[12], &ip, sizeof(ip));
        return a;
    }

    // IPv4 address (network byte order), 0 for a client that uses IPv6 and for an unknown one.
    // Never a part of an IPv6 address: its end is up to the client, which could make it look
    // like an address of the setup Wi-Fi.
    uint32_t ipv4() const {
        uint32_t ip = 0;
        std::memcpy(&ip, &bytes[12], sizeof(ip));
        return *this == from_ipv4(ip) ? ip : 0;
    }

    // "192.168.1.50" or "fe80:0:0:0:3656:78ff:fe9a:bcde"
    void text(char (&out)[40]) const {
        const auto& b = bytes;
        if (ipv4()) {
            std::snprintf(out, sizeof(out), "%u.%u.%u.%u", b[12], b[13], b[14], b[15]);
            return;
        }
        const auto group = [&b](int i) { return unsigned(b[size_t(2 * i)] << 8 | b[size_t(2 * i + 1)]); };
        std::snprintf(out, sizeof(out), "%x:%x:%x:%x:%x:%x:%x:%x", group(0), group(1), group(2), group(3), group(4),
                      group(5), group(6), group(7));
    }

    bool operator==(const ClientAddr&) const = default;
};

}  // namespace lgal
