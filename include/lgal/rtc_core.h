// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Time registers 0x00..0x06 of the DS3231 <-> Unix time (pure logic,
// host-testable). The registers hold BCD digits, the RTC stores UTC.

#include <cstddef>
#include <cstdint>

namespace lgal::rtc {

inline constexpr size_t kTimeRegs = 7;

// false: no possible time (missing or faulty chip), utc stays as it is
bool decode_time(const uint8_t (&regs)[kTimeRegs], int64_t* utc);
// false: outside the years 2000 to 2199, regs stay as they are
bool encode_time(int64_t utc, uint8_t (&regs)[kTimeRegs]);

}  // namespace lgal::rtc
