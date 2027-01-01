// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Host stub: only what the tested modules need
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FOUND 0x105
inline const char* esp_err_to_name(esp_err_t) { return "ERR"; }
void abort_host(const char* what);  // defined in the test
#define ESP_ERROR_CHECK(x) \
    do { if ((x) != ESP_OK) abort_host(#x); } while (0)
