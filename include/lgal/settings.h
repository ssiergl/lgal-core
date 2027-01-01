// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Persistent core settings (NVS namespace "lgal").

#include "esp_err.h"
#include "lgal/led_night.h"

namespace lgal::settings {

// Initialize NVS (on layout change NVS is reformatted).
esp_err_t init();

bool setup_completed();
esp_err_t set_setup_completed(bool done);

// Language of the web UI (ISO 639-1). Default "en".
// The firmware itself (logs, API messages) is always English; the pages
// translate based on this setting or the selection in the browser.
inline constexpr const char* kLanguages[] = {"en", "de", "fr", "es", "it", "nl", "pl", "tr", "zh"};
const char* language();
bool language_supported(const char* code);
esp_err_t set_language(const char* code);  // ESP_ERR_INVALID_ARG for an unknown language

// Night mode of the status LED; default off. Kept in RAM after the first read.
led::NightMode led_night();
esp_err_t set_led_night(const led::NightMode& n);  // ESP_ERR_INVALID_ARG if !led::valid(n)

// Factory reset: erase NVS completely, the data partition "storage" and the last crash report,
// then reboot. Does not return. Used by POST /api/v1/system/factory_reset (sysapi.h) and by the
// device for its button.
[[noreturn]] void factory_reset();
// For factory_reset(). prepare is called first, e.g. to stop the actuators and to clear what the device
// keeps elsewhere, as in an EEPROM. keep is called once NVS is empty and ready again: what must not get
// lost with the settings is stored there once more. Either may be nullptr.
void set_factory_reset_hook(void (*prepare)(), void (*keep)() = nullptr);
// factory_reset() is at work and restarts the device: nothing else may restart it before
bool resetting();

}  // namespace lgal::settings
