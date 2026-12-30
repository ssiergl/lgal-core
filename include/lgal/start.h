// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Common start of the LGAL devices: the steps that every device takes, whatever it does. A device
// calls them in its app_main in this order and puts its own steps in between, so the whole order
// stays readable there. That matters: outputs have to be safe before anything else runs.
//
//   the outputs of the device are off    (device)
//   start::basics()                      random numbers, light, log, settings, names, sign-in
//   start::check_supply(…)               does the board have its supply, or only USB power?
//   start::clock_module()                I²C bus with the clock module
//   sensors, motors, what they need      (device)
//   start::network()                     LAN and Wi-Fi
//   start::time_sync()                   time from the clock module and the time server
//   start::mqtt(…)                       MQTT with Home Assistant
//   start::web_server()                  setup Wi-Fi, web server with the pages, API and live values of the core
//   its own pages and API                (device)
//   start::confirm_update(…)             a new firmware only counts once the device works
//   start::watch_button()                setup Wi-Fi and factory reset
//   start::ready()                       end of the start
//   every 500 ms: start::poll(…), start::status_light(…) and its own work
//
// A part that does not start is missing, the device goes on without it. After three crashes in a row
// it starts in the emergency mode, without the network (lgal/emergency.h): network() returns false,
// and the light blinks red.
//
// Without its supply a board runs from USB alone. Its 3.3 V rail is then only back-fed through the
// I/O pins, so the parts on it stay off: LAN and clock module here, those of the device there.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "driver/gpio.h"
#include "driver/spi_common.h"
#include "esp_http_server.h"
#include "lgal/base_pins.h"
#include "lgal/ha.h"
#include "lgal/supply_core.h"

namespace lgal::start {

// Pins of the base, those that all boards of the series share. A board that differs names its own.
struct Pins {
    gpio_num_t led_red = base::kLedRed;
    gpio_num_t led_green = base::kLedGreen;
    gpio_num_t led_blue = base::kLedBlue;
    gpio_num_t button = base::kButton;
    gpio_num_t supply = base::kSupplySense;
    uint32_t supply_divider = base::kSupplyDivider;
    gpio_num_t i2c_sda = base::kI2cSda;
    gpio_num_t i2c_scl = base::kI2cScl;
    spi_host_device_t eth_host = base::kEthSpiHost;
    gpio_num_t eth_mosi = base::kEthMosi;
    gpio_num_t eth_miso = base::kEthMiso;
    gpio_num_t eth_sclk = base::kEthSclk;
    gpio_num_t eth_cs = base::kEthCs;
    gpio_num_t eth_int = base::kEthInt;
};

// First of all, once the outputs are off. Also counts the crashes and prints the names and the setup
// password of the device on the serial console.
void basics(const Pins& pins = {});

// Started in the emergency mode (after basics()). Never before the setup is done, so also not after a
// factory reset: there is no work to go on with yet, and the setup needs the network.
bool emergency();

struct Supply {
    lgal::supply::Limits limits;
    bool measured = true;      // false: the board has no sense input, its pin is not touched
    void (*lost)() = nullptr;  // it went away while the device runs, called by poll(): outputs off
};

// false = the supply was missing at the start: the device leaves its own parts on the rail alone, too.
// When it comes back later, the device restarts. Without a sense input: true.
bool check_supply(const Supply& cfg);

// false = no clock module (or no supply): the time then comes from the network alone. Further chips
// on the bus: lgal/i2c_bus.h
bool clock_module();

// false = no network, in the emergency mode or because it did not start. LAN module or Wi-Fi alone
// missing is no reason: the other one is there.
bool network();

// Needs network(), also when that returned false; a device reads its schedules after this
void time_sync();

// The device in Home Assistant and its MQTT topics, once the user has set a broker. device: what it adds
// to those of every device (lgal/ha.h). Without the network nothing starts
void mqtt(const ha::Device& device);

// Web server with the handlers, links and information every device has, and the WebSocket for the live
// values (lgal/ws.h); the setup Wi-Fi opens as long as the setup is not done, and for a while without the
// supply (no LAN then). The device registers its own handlers next, and what it adds to the live values.
// nullptr = no web server, the reason is in the log
httpd_handle_t web_server();

// With an address in the network or with the setup Wi-Fi open, and with a web server
bool reachable();

// A firmware that was just installed is kept only when the device is reachable and works() is true,
// see ota::start_rollback_guard. works: is the device doing its work? Logs what is missing.
void confirm_update(std::function<bool()> works = nullptr);

// Held 3 s: setup Wi-Fi; without a web server (emergency mode) a restart with the network instead.
// Held 10 s: factory reset
void watch_button();

// End of the start: the light leaves the boot state
void ready();

// Watches the supply and ends the emergency mode, about every 500 ms from the loop of app_main. Restarts
// the device when the supply came back, and with the network after an hour in the emergency mode, then
// with the hook of sysapi::set_restart_hook and not while busy: at work or about to be
void poll(bool busy = false);

// The states of the light that every device has: network, setup Wi-Fi, emergency mode, not reachable, and
// the brightness at night. critical, warning: what the device has to report. Home Assistant gets both as
// well, conditions tells it why: the codes of the device, e.g. {"supply_low"}
void status_light(bool critical, bool warning, const std::vector<std::string>& conditions = {});

}  // namespace lgal::start
