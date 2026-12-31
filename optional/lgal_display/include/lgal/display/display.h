// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Display with two buttons below it, for the devices that have one: ST7796S, 480 x 320, on an SPI bus of its own.
// A task reads the buttons, lets the device show its pictures (look.h, pictures.h) and sets the brightness (light.h).
//
// The device switches this part of the core on in its CMakeLists.txt (README) and calls
//   display::start(…)               once, not without the supply of the board
//   display::register_handlers(…)   after start::web_server():
//     GET /api/v1/system/display    {"brightness": percent, "shown": percent right now, "night": {…}}, night as in
//                                   /api/v1/system/led
//     PUT /api/v1/system/display    {"brightness"?, "night"?: {…}}
// /api/v1/system/info then has "display": true, and the web UI shows the card with these settings.

#include <memory>

#include "driver/gpio.h"
#include "driver/spi_common.h"
#include "esp_http_server.h"
#include "lgal/display/keys.h"
#include "lgal/display/pictures.h"

namespace lgal::display {

struct Pins {
    spi_host_device_t host;
    gpio_num_t sclk, mosi, miso, cs, dc;
    gpio_num_t reset;        // low = reset
    gpio_num_t backlight;    // low = on, with a pull-up: dark until it is started
    gpio_num_t left, right;  // buttons, low = pressed
    bool turned = false;     // built in the other way round
    int clock_mhz = 20;      // of the SPI bus, for a cable of about 15 cm
};

// What a device shows. Only the task of the display calls it
class Show {
public:
    virtual ~Show() = default;
    virtual void update(Keys& keys, uint32_t now_ms) = 0;  // up to 50 times in a second
    virtual bool alarm() const = 0;                        // one that nobody has acknowledged: bright
    virtual bool busy() const = 0;                         // somebody works at the display: it stays bright
};

// make gets the screen and belongs to the task as well
esp_err_t start(const Pins& pins, std::unique_ptr<Show> (*make)(lv_obj_t* screen));
void register_handlers(httpd_handle_t server);

Device this_device();  // for the pictures: what every device knows about itself

}  // namespace lgal::display
