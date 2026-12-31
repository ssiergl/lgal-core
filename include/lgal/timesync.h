// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Time management: NTP > hardware RTC > manual input.
//
// * At startup the system time is set from the RTC (if valid).
// * Every NTP synchronization adjusts the RTC.
// * Without NTP the system time is corrected hourly from the (more accurate)
//   RTC.
// * Time zone as POSIX string -> DST handled autonomously, even offline.
// The RTC stores UTC.

#include <cstdint>

#include "esp_err.h"
#include <functional>

namespace lgal::timesync {

struct RtcHooks {
    // true + utc if the RTC has a valid time
    std::function<bool(int64_t* utc)> read;
    // utc is also the system time now; ntp = fresh NTP time (else set by hand)
    std::function<bool(int64_t utc, bool ntp)> write;
    // the RTC works: it answers and has a valid time (Status::rtc_ok)
    std::function<bool()> ok;
    // optional: the RTC lost its time while the device was off
    std::function<bool()> lost;
};

enum class Source : uint8_t { None, Rtc, Ntp, Manual };

struct Status {
    bool valid;
    Source source;
    int64_t utc;
    int64_t last_ntp_sync;  // 0 = never
    bool rtc_ok;    // RtcHooks::ok
    bool rtc_lost;  // RtcHooks::lost
};

// Time zone and NTP server come from NVS ("lgal": "tz", "ntp"); the given
// values are the defaults until they are set. A time zone must be a POSIX TZ
// rule that lgal/posix_tz.h can read; tz_valid may refuse more.
void init(const RtcHooks& rtc, const char* default_tz, const char* default_ntp,
          bool (*tz_valid)(const char*) = nullptr);
Status status();
const char* source_str(Source s);
int local_minute();  // of the day, -1 without a valid time

// A time outside these limits is no time: before, the clock was never set; after, the two-digit
// year of the usual clock modules (DS3231) ends.
inline constexpr int64_t kMinValid = 1735689600;  // 2025-01-01T00:00:00Z
inline constexpr int64_t kMaxValid = 4102444799;  // 2099-12-31T23:59:59Z
// Tertiary source (WebUI/browser): sets system and RTC; false outside the limits
bool set_manual(int64_t utc);

inline constexpr int kMaxTz = 63;
inline constexpr int kMaxNtp = 63;
// Current POSIX TZ string. The pointer stays valid; a later change
// switches to a second buffer, so readers never see a half-written string.
const char* timezone();
const char* ntp_server();  // "" = NTP off
bool timezone_valid(const char* tz);
// Host name or IPv4 address, "" = off
bool ntp_server_valid(const char* host);
// Validate, store and apply (ESP_ERR_INVALID_ARG if invalid)
esp_err_t set_timezone(const char* tz);
esp_err_t set_ntp_server(const char* host);

}  // namespace lgal::timesync
