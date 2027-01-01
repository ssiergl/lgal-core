// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// System endpoints; they require login except where noted:
//   GET    /                        home page (set_home_page, e.g. the web UI), otherwise
//                                   the maintenance page; factory state -> /setup
//   GET    /recovery                maintenance/emergency page (in the firmware image)
//   GET    /api/v1/system/info      version, partition, OTA status, network, memory,
//                                   device-specific keys (add_info)
//   GET    /api/v1/system/log       RAM log (text)
//   POST   /api/v1/system/reboot    reboot (after set_restart_hook)
//   POST   /api/v1/system/factory_reset  {"password":"…"}  settings::factory_reset(); needs a
//                                   browser session and the admin password again
//                                   (auth::confirm_password) -> {"status":"rebooting"}
//   GET    /api/v1/system/coredump  last core dump (ELF), 404 if none
//   DELETE /api/v1/system/coredump  delete core dump
//   GET    /api/v1/system/language  current and available languages (without login: the
//                                   login page needs them)
//   POST   /api/v1/system/language  ?lang=<code>  language of the web UI, one of the available ones
//   GET    /api/v1/system/time      time, source, time zone, NTP server
//   PUT    /api/v1/system/time      {"timezone"?, "ntp_server"?, "utc"? | "local"?} POSIX TZ
//                                   string, NTP host ("" = off), manual time (tertiary
//                                   source) as UTC seconds or as device wall time
//                                   "YYYY-MM-DDTHH:MM[:SS]"
//   GET    /api/v1/system/led       state shown by the RGB light, name of the one at work, night mode
//   PUT    /api/v1/system/led       {"night":{"enabled"?, "start"?, "end"?, "brightness"?}}
//   GET    /api/v1/system/device    device name, host name
//   PUT    /api/v1/system/device    {"name"?, "own_hostname"?} "" = no name / from the name
//   GET    /i18n.js                 shared translation base of the pages, followed by
//                                   the device's texts (add_i18n); without login
//   GET    /flags.js                flag icons of the languages (pages and web UI); without login

#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "lgal/json.h"
#include "lgal/json_reader.h"
#include "lgal/led_night.h"

namespace lgal::sysapi {

esp_err_t register_handlers(httpd_handle_t server);

// "POWERON", "SW", "PANIC", ... (as in /api/v1/system/info)
const char* reset_reason_str(esp_reset_reason_t r);

// Link to a device-specific page, shown on the maintenance page.
// id: fixed key the page uses to translate the name; name: English.
void add_link(const char* id, const char* name, const char* path);
// Device-specific keys of /api/v1/system/info: write() adds them to the
// top-level object (an open lgal::Json object), on every request.
void add_info(void (*write)(Json& j));
// Device-specific texts of the pages above, e.g. the error codes of its OTA
// guard: JavaScript appended to /i18n.js, typically "i18n.add({en:{…},de:{…}});".
// js must stay valid (embedded file or literal).
void add_i18n(const char* js);
// Page for "/" (called after the setup check and login)
void set_home_page(esp_err_t (*send)(httpd_req_t* req));
// Called before a requested restart (POST /api/v1/system/reboot) in a task of
// its own, e.g. to stop the actuators: the device restarts when it returns, at the
// earliest 1 s after the answer.
void set_restart_hook(void (*prepare)());
// The same restart, asked for by the device itself: the hook, then the restart
[[noreturn]] void restart();

// "night" in an answer: {"enabled", "start": "22:00", "end": "07:00", "brightness": percent, "active": is it now}
void write_night(Json& j, const led::NightMode& n);
// ... and its value in a request, where members may be missing: they stay as they are. nullptr = taken over,
// otherwise which one is wrong ("night.start")
const char* read_night(const JsonValue& v, led::NightMode* out);

}  // namespace lgal::sysapi
