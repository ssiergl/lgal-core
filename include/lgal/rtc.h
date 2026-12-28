// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// DS3231 real-time clock (0x68) on the I²C bus of the board (lgal/i2c_bus.h),
// stores UTC. The time synchronization uses it through lgal/rtc_trim.h, which
// writes it in phase and trims its drift.

#include <cstdint>

#include "esp_err.h"

namespace lgal::rtc {

inline constexpr uint8_t kAddr = 0x68;

esp_err_t init();  // after i2c::init(); ESP_ERR_NOT_FOUND without the module
bool present();
// time_lost = oscillator stopped (battery empty/missing) -> value unusable
esp_err_t read(int64_t* utc, bool* time_lost);
esp_err_t write(int64_t utc);  // also clears the "time lost" flag
esp_err_t temperature(float* celsius);
esp_err_t aging(int8_t* offset);
esp_err_t set_aging(int8_t offset);  // drift fine adjustment, ~0.1 ppm/LSB
// The oscillator had stopped when init() ran (battery empty or missing while
// the device was off); write() clears the flag in the chip, not this value
bool lost_at_boot();
// Waits for the next RTC second (max. 1.5 s) and returns RTC time minus
// system time at that edge in ms (resolution one RTOS tick). An RTC that is
// off by more than 24 days is reported with the limits of int32.
esp_err_t edge_offset(int32_t* offset_ms);
// Writes the system time exactly at the start of a system second, so the
// RTC second runs in phase with it (blocks up to 1 s)
esp_err_t write_aligned();

}  // namespace lgal::rtc
