// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// I²C bus of the board. The clock module (lgal/rtc.h) sits on it, a device
// adds its own chips with add_device(). The pull-ups are on the board.
// The ESP-IDF driver lets one transfer run at a time, from any task; transfers
// that belong together need a lock of their own.

#include <cstdint>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

namespace lgal::i2c {

struct Config {
    gpio_num_t sda = GPIO_NUM_NC;
    gpio_num_t scl = GPIO_NUM_NC;
    i2c_port_num_t port = I2C_NUM_0;
    uint32_t speed_hz = 100000;  // conservative: modules hang on cables
};

inline constexpr int kTimeoutMs = 50;  // for one transfer

esp_err_t init(const Config& cfg);  // once, logs a bus scan
bool probe(uint8_t addr);           // something answers at this 7-bit address
void scan();                        // logs every address that answers
// A chip of the device; ESP_ERR_INVALID_STATE before init()
esp_err_t add_device(uint8_t addr, i2c_master_dev_handle_t* dev);

}  // namespace lgal::i2c
