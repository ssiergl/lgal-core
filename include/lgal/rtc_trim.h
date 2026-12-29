// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// RTC upkeep on the device: keeps the DS3231 (lgal/rtc.h) in phase with NTP and
// trims its aging register automatically whenever a time server is set (logic
// in rtc_trim_core.h, state in NVS "lgal"). It also watches the module: one that
// was there at the start and fails later is reported within about three minutes.
// Every RTC write of the time synchronization goes through here:
//   rtc::init();
//   rtc_trim::init();
//   timesync::init(rtc_trim::hooks(), ...);

#include <cstdint>

#include "lgal/rtc_trim_core.h"
#include "lgal/timesync.h"

namespace lgal::rtc_trim {

void init();  // after rtc::init()
// Connects the RTC and its upkeep to timesync::init(). Without the module every
// hook answers that there is no RTC.
timesync::RtcHooks hooks();
// Fresh NTP time in the system clock: measure, trim, set if needed (async)
void on_ntp();
// Time set by hand: write the RTC and start over (async)
void on_manual();
// The RTC lost its time while the device was off although the firmware had
// set it before: the backup battery is empty or missing. Cleared again when
// the first NTP sync finds the RTC time right (only the stop flag was set).
bool battery_warning();

struct Status {
    State state;
    int32_t offset_ms;     // last measurement, RTC minus system time
    int64_t measured_at;   // 0 = not measured since start
};
Status status();

}  // namespace lgal::rtc_trim
