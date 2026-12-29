// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the calendar (lgal/civil_time.h) and the time zone rules (lgal/posix_tz.h).
#include <cstdio>
#include <fstream>
#include <string>

#include "lgal/civil_time.h"
#include "lgal/posix_tz.h"

using namespace lgal;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

static void test_civil() {
    CHECK(civil::to_unix({1970, 1, 1, 0, 0, 0, 0}) == 0);
    CHECK(civil::to_unix({2026, 11, 6, 12, 30, 15, 0}) == 1793968215);
    auto d = civil::from_unix(1793968215);
    CHECK(d.year == 2026 && d.month == 11 && d.day == 6 && d.hour == 12 && d.minute == 30 && d.second == 15);
    CHECK(d.weekday == 5);  // Friday
    auto leap = civil::from_unix(civil::to_unix({2028, 2, 29, 23, 59, 59, 0}));
    CHECK(leap.year == 2028 && leap.month == 2 && leap.day == 29);
    auto y2100 = civil::from_unix(civil::to_unix({2100, 3, 1, 0, 0, 0, 0}) - 1);
    CHECK(y2100.month == 2 && y2100.day == 28);
}

static int64_t utc_of(int y, int mo, int d, int h, int mi) { return civil::to_unix({y, mo, d, h, mi, 0, 0}); }

static void test_tz() {
    tz::Zone z;
    CHECK(tz::parse("CET-1CEST,M3.5.0,M10.5.0/3", &z));
    CHECK(z.std_offset == 3600 && z.dst_offset == 7200 && z.has_dst);
    // 2026: DST from 29 March 01:00 UTC to 25 October 01:00 UTC
    CHECK(tz::offset_at(z, utc_of(2026, 3, 29, 1, 0) - 1) == 3600);
    CHECK(tz::offset_at(z, utc_of(2026, 3, 29, 1, 0)) == 7200);
    CHECK(tz::offset_at(z, utc_of(2026, 10, 25, 1, 0) - 1) == 7200);
    CHECK(tz::offset_at(z, utc_of(2026, 10, 25, 1, 0)) == 3600);
    CHECK(tz::offset_at(z, utc_of(2026, 1, 15, 12, 0)) == 3600);
    tz::Mapping how;
    CHECK(tz::to_utc(z, utc_of(2026, 7, 1, 12, 0), &how) == utc_of(2026, 7, 1, 10, 0));
    CHECK(how == tz::Mapping::Unique);
    CHECK(tz::to_utc(z, utc_of(2026, 12, 1, 12, 0), &how) == utc_of(2026, 12, 1, 11, 0));
    // spring forward: 02:30 does not exist -> 03:30 CEST
    int64_t u = tz::to_utc(z, utc_of(2026, 3, 29, 2, 30), &how);
    CHECK(how == tz::Mapping::Gap && u == utc_of(2026, 3, 29, 1, 30));
    CHECK(tz::to_local(z, u) == utc_of(2026, 3, 29, 3, 30));
    CHECK(tz::to_utc(z, utc_of(2026, 3, 29, 3, 0), &how) == utc_of(2026, 3, 29, 1, 0) && how == tz::Mapping::Unique);
    // fall back: 02:30 occurs twice -> first occurrence (CEST)
    CHECK(tz::to_utc(z, utc_of(2026, 10, 25, 2, 30), &how) == utc_of(2026, 10, 25, 0, 30));
    CHECK(how == tz::Mapping::Ambiguous);
    CHECK(tz::to_utc(z, utc_of(2026, 10, 25, 3, 0), &how) == utc_of(2026, 10, 25, 2, 0) && how == tz::Mapping::Unique);

    // USA, default rules when none are given
    CHECK(tz::parse("EST5EDT", &z) && z.std_offset == -18000 && z.dst_offset == -14400);
    CHECK(tz::offset_at(z, utc_of(2026, 3, 8, 7, 0) - 1) == -18000);  // 2nd Sunday of March, 02:00 EST
    CHECK(tz::offset_at(z, utc_of(2026, 3, 8, 7, 0)) == -14400);
    CHECK(tz::offset_at(z, utc_of(2026, 11, 1, 6, 0)) == -18000);  // 1st Sunday of November, 02:00 EDT

    // southern hemisphere: DST across the turn of the year
    CHECK(tz::parse("AEST-10AEDT,M10.1.0,M4.1.0/3", &z));
    CHECK(tz::offset_at(z, utc_of(2026, 1, 15, 0, 0)) == 39600);
    CHECK(tz::offset_at(z, utc_of(2026, 7, 15, 0, 0)) == 36000);
    CHECK(tz::offset_at(z, utc_of(2026, 4, 4, 16, 0) - 1) == 39600);  // 5 April 03:00 AEDT
    CHECK(tz::offset_at(z, utc_of(2026, 4, 4, 16, 0)) == 36000);
    CHECK(tz::offset_at(z, utc_of(2026, 10, 3, 16, 0)) == 39600);  // 4 October 02:00 AEST

    // no DST, quoted names, minutes, Julian days
    CHECK(tz::parse("UTC0", &z) && !z.has_dst && tz::offset_at(z, 0) == 0);
    CHECK(tz::parse("<+0330>-3:30", &z) && tz::offset_at(z, utc_of(2026, 6, 1, 0, 0)) == 12600);
    CHECK(tz::parse("AAA0BBB,J60,J300", &z));  // J60 = 1 March, also in leap years
    CHECK(tz::offset_at(z, utc_of(2028, 3, 1, 2, 0) - 1) == 0 && tz::offset_at(z, utc_of(2028, 3, 1, 2, 0)) == 3600);
    CHECK(tz::parse("AAA0BBB,M3.5.0/-1,M10.5.0/25", &z) && z.start.time == -3600 && z.end.time == 90000);
    CHECK(!tz::parse("", &z) && !tz::parse("X", &z) && !tz::parse("CET-1CEST,M13.1.0,M10.5.0", &z));
    CHECK(!tz::parse("CET-1CEST,M3.5.0", &z) && !tz::parse("CET", &z) && !tz::parse("CET-1CEST,M3.5.0,M10.5.0x", &z));
}

// The pages store the rule of the chosen entry (www/ui/lib/zones.js, ZONES: one line each,
// ['label','rule',[names…]]): the device must take every one of them
static void test_zone_list() {
    std::ifstream f("www/ui/lib/zones.js");
    std::string line;
    while (std::getline(f, line) && line.rfind("export const ZONES = [", 0) != 0) {
    }
    int zones = 0;
    while (std::getline(f, line) && line != "];") {
        const size_t from = line.find("','"), to = line.find("',[");
        CHECK(from != std::string::npos && to != std::string::npos && from + 3 < to);
        if (from == std::string::npos || to == std::string::npos || from + 3 >= to) continue;
        const std::string rule = line.substr(from + 3, to - from - 3);
        tz::Zone z;
        const bool ok = tz::parse(rule.c_str(), &z);
        if (!ok) std::printf("  the pages offer %s\n", rule.c_str());
        CHECK(ok);
        ++zones;
    }
    CHECK(zones > 20);  // the list was found
}

int main() {
    test_civil();
    test_tz();
    test_zone_list();
    std::printf("Calendar and time zones: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
