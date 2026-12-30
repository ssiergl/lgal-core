// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Host stub: only the types the headers name
#include "esp_err.h"
typedef void* httpd_handle_t;
typedef struct httpd_req httpd_req_t;
typedef enum { HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE } httpd_method_t;
