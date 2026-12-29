// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Time registers 0x00..0x06 of the DS3231 <-> Unix time, and whether the module
// still works (pure logic, host-testable). The registers hold BCD digits, the RTC
// stores UTC.

#include <cstddef>
#include <cstdint>

namespace lgal::rtc {

inline constexpr size_t kTimeRegs = 7;

// false: no possible time (missing or faulty chip), utc stays as it is
bool decode_time(const uint8_t (&regs)[kTimeRegs], int64_t* utc);
// false: outside the years 2000 to 2199, regs stay as they are
bool encode_time(int64_t utc, uint8_t (&regs)[kTimeRegs]);

// Asked again and again while the device runs (rtc_trim.h): one good answer counts at once, a bad
// one only as the third in a row, since a single transfer can fail on a disturbed bus.
class Watch {
public:
    static constexpr int kMisses = 3;
    explicit Watch(bool ok = false) : ok_(ok) {}
    bool ok() const { return ok_; }
    // good: the module answered with a valid time. Returns true when ok() changed.
    bool update(bool good) {
        misses_ = good ? 0 : misses_ < kMisses ? misses_ + 1 : kMisses;
        const bool was = ok_;
        if (good) ok_ = true;
        else if (misses_ == kMisses) ok_ = false;
        return ok_ != was;
    }

private:
    bool ok_;
    int misses_ = 0;
};

}  // namespace lgal::rtc
