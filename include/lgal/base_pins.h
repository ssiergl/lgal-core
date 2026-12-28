// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Pins of the LGAL base, the part of the circuit that all boards of the series
// share: ESP32-S3 module, LAN module USR-ES1 (W5500), I²C bus with the clock
// module, RGB light, button and supply sense. A device takes them from here
// and names only the pins of its own parts in its board header. Do not change
// them: circuit boards are made with them. A board that differs names all of
// its pins itself.

#include <cstdint>

#include "driver/gpio.h"
#include "driver/spi_common.h"

namespace lgal::base {

// LAN: W5500 on SPI2, IOMUX pins. Its reset has no GPIO, the chip is reset by software
inline constexpr spi_host_device_t kEthSpiHost = SPI2_HOST;
inline constexpr gpio_num_t kEthMosi = GPIO_NUM_11;
inline constexpr gpio_num_t kEthSclk = GPIO_NUM_12;
inline constexpr gpio_num_t kEthMiso = GPIO_NUM_13;
inline constexpr gpio_num_t kEthCs = GPIO_NUM_10;
inline constexpr gpio_num_t kEthInt = GPIO_NUM_9;

// I²C bus, 4.7 kΩ pull-ups on the board: clock module DS3231 (0x68) and the
// chips of the device
inline constexpr gpio_num_t kI2cSda = GPIO_NUM_8;
inline constexpr gpio_num_t kI2cScl = GPIO_NUM_14;

// RGB light, common anode, NPN low side: HIGH = color on
inline constexpr gpio_num_t kLedRed = GPIO_NUM_48;
inline constexpr gpio_num_t kLedGreen = GPIO_NUM_47;
inline constexpr gpio_num_t kLedBlue = GPIO_NUM_45;  // strapping pin, only drive after boot

// Button setup/reset, active low (strapping pin GPIO0)
inline constexpr gpio_num_t kButton = GPIO_NUM_0;

// Supply sense: supply - 100 kΩ - pin (ADC1_CH5) - 10 kΩ - GND, 100 nF
inline constexpr gpio_num_t kSupplySense = GPIO_NUM_6;
inline constexpr uint32_t kSupplyDivider = 11;  // (100k + 10k) / 10k

}  // namespace lgal::base
