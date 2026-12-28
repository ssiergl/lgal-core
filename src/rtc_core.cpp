// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/rtc_core.h"

#include "lgal/civil_time.h"

namespace lgal::rtc {
namespace {
uint8_t bcd2bin(uint8_t v) { return static_cast<uint8_t>((v >> 4) * 10 + (v & 0x0F)); }
uint8_t bin2bcd(int v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }
}  // namespace

bool decode_time(const uint8_t (&regs)[kTimeRegs], int64_t* utc) {
    civil::DateTime t{};
    t.second = bcd2bin(regs[0] & 0x7F);
    t.minute = bcd2bin(regs[1] & 0x7F);
    if (regs[2] & 0x40) {  // 12 h mode (never set by us, but read robustly)
        int h = bcd2bin(regs[2] & 0x1F) % 12;
        if (regs[2] & 0x20) h += 12;
        t.hour = h;
    } else {
        t.hour = bcd2bin(regs[2] & 0x3F);
    }
    t.day = bcd2bin(regs[4] & 0x3F);
    t.month = bcd2bin(regs[5] & 0x1F);
    t.year = 2000 + bcd2bin(regs[6]) + ((regs[5] & 0x80) ? 100 : 0);
    if (t.month < 1 || t.month > 12 || t.day < 1 || t.day > 31 || t.hour > 23 || t.minute > 59 || t.second > 59)
        return false;
    *utc = civil::to_unix(t);
    return true;
}

bool encode_time(int64_t utc, uint8_t (&regs)[kTimeRegs]) {
    const auto t = civil::from_unix(utc);
    if (t.year < 2000 || t.year > 2199) return false;
    regs[0] = bin2bcd(t.second);
    regs[1] = bin2bcd(t.minute);
    regs[2] = bin2bcd(t.hour);  // 24 h mode
    regs[3] = static_cast<uint8_t>(t.weekday);
    regs[4] = bin2bcd(t.day);
    regs[5] = static_cast<uint8_t>(bin2bcd(t.month) | (t.year >= 2100 ? 0x80 : 0));
    regs[6] = bin2bcd(t.year % 100);
    return true;
}

}  // namespace lgal::rtc
