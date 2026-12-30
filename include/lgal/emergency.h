// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Emergency mode (pure logic, host-tested). After a crash the device restarts and goes on with its
// work. If it crashes again and again, it hardly gets to it. The work does not need the network with
// all that belongs to it (web server, MQTT, updates), and that is where most can go wrong: after
// kCrashes crashes in a row the device starts without it. If it crashes as often there, the network is
// not the cause, and it starts with it again: a device nobody can reach would be no gain then.
//
// The common start (lgal/start.h) keeps the count in the RTC memory: a restart leaves it as it is, a
// power cut clears it.

#include <cstdint>

namespace lgal::emergency {

inline constexpr uint32_t kCrashes = 3;       // in a row, then the other mode
inline constexpr int64_t kStableS = 10 * 60;  // after running that long the count starts again
inline constexpr int64_t kRetryS = 60 * 60;   // the emergency mode ends after this time

enum class Start : uint8_t {
    Crash,    // crash or watchdog
    Restart,  // asked for or on purpose: the count stays
    Other,    // power, reset, USB: starts afresh
};

struct Memory {
    uint32_t crashes;
    uint32_t check;  // belongs to crashes; anything else = never written
};

// Counts this start; true = emergency mode
bool begin(Memory& m, Start start);

// While running; uptime_s = time since the start, busy = the device is at work or about to be.
// true = the emergency mode is over: restart with the network
bool poll(Memory& m, bool emergency, int64_t uptime_s, bool busy);

// The next start is a normal one
void clear(Memory& m);

}  // namespace lgal::emergency
