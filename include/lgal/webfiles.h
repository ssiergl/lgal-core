// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Files of the web pages in the firmware image, packed when building (tools/pack_web.py):
//
//   GET /ui/lgal.css, /ui/logo.svg, /ui/lib/reef.js, /ui/icon.svg, /ui/apple-touch-icon.png
//       the shared design from the brand repository and the icons, which the sign-in, setup and
//       maintenance page use
//   GET /favicon.ico, /apple-touch-icon.png, /apple-touch-icon-precomposed.png
//       the same icons: browsers ask for them on their own
//
// A device with a web UI (CONFIG_LGAL_WEB_UI_DIR, README.md "Web UI") gets that served as well:
//
//   GET /             the start page (www/index.html), after the setup check and the sign-in (sysapi.h)
//   GET /ui/core/...  frame, shared modules and libraries of the core (www/ui/)
//   GET /ui/...       the files of the device, one of the same path instead of the one above, and the
//                     license texts: licenses/gpl-3.0.txt, licenses/third-party.txt
//
// Below /ui/ without login: code and design only, no data of the device. ETag + "Cache-Control:
// no-cache", an unchanged file answers 304.
//
// A device that answers /ui/ itself does not call register_handlers(); the files are then not part
// of its image.

#include "esp_err.h"
#include "esp_http_server.h"

namespace lgal::webfiles {

esp_err_t register_handlers(httpd_handle_t server);

}  // namespace lgal::webfiles
