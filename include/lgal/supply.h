// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Supply voltage of the board, measured behind a voltage divider: ADC oneshot,
// 12 dB attenuation (up to about 3.1 V at the pin), calibrated (curve
// fitting), 16 samples per reading. States and thresholds:
// lgal/supply_core.h. On a board without the input the pin is never touched
// and the state stays None.

#include <cstdint>

#include "driver/gpio.h"
#include "lgal/supply_core.h"

namespace lgal::supply {

struct Config {
    gpio_num_t gpio = GPIO_NUM_NC;  // ADC pin, NC = board without sense input
    uint32_t divider = 1;           // supply voltage : voltage at the pin
    Limits limits;
};

// Starts the input and takes the boot measurement; false = no sense input, or
// it cannot be read (state None)
bool init(const Config& cfg);
bool present();
// New reading, from one task only (main loop); true = the debounced state changed
bool poll();
State state();          // any task
State boot_state();     // state of the boot measurement
uint32_t millivolts();  // last reading, 0 without sense input
bool returned();        // Tracker::returned(), from the task that polls

}  // namespace lgal::supply
