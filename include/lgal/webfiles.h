// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Files of the web pages in the firmware image, packed when building (tools/pack_web.py):
//
//   GET /ui/lgal.css, /ui/logo.svg, /ui/lib/reef.js
//
// The shared design from the brand repository, which the sign-in, setup and maintenance page
// use. Without login: design only, no data of the device. ETag + "Cache-Control: no-cache", an
// unchanged file answers 304.
//
// A device whose web UI answers /ui/ itself does not call register_handlers(); the files are then
// not part of its image.

#include "esp_err.h"
#include "esp_http_server.h"

namespace lgal::webfiles {

esp_err_t register_handlers(httpd_handle_t server);

}  // namespace lgal::webfiles
