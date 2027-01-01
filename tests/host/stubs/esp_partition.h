// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Host stub, defined in the test
#include <cstddef>
#include <cstdint>

#include "esp_err.h"
enum esp_partition_type_t { ESP_PARTITION_TYPE_DATA = 1 };
enum esp_partition_subtype_t { ESP_PARTITION_SUBTYPE_DATA_COREDUMP = 3, ESP_PARTITION_SUBTYPE_ANY = 0xff };
struct esp_partition_t {
    uint32_t size;
};
const esp_partition_t* esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype, const char* label);
esp_err_t esp_partition_erase_range(const esp_partition_t* partition, size_t offset, size_t size);
