// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Host stub: the log lines go to the test
#include <cstdio>
void log_host(char level, const char* tag, const char* text);  // defined in the test
#define ESP_LOG_HOST(level, tag, fmt, ...)                          \
    do {                                                            \
        char line[256];                                             \
        std::snprintf(line, sizeof(line), fmt, ##__VA_ARGS__);      \
        log_host(level, tag, line);                                 \
    } while (0)
#define ESP_LOGI(tag, fmt, ...) ESP_LOG_HOST('I', tag, fmt, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) ESP_LOG_HOST('W', tag, fmt, ##__VA_ARGS__)
#define ESP_LOGE(tag, fmt, ...) ESP_LOG_HOST('E', tag, fmt, ##__VA_ARGS__)
