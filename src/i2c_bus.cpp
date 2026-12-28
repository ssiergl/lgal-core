// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/i2c_bus.h"

#include <cstdio>

#include "esp_check.h"
#include "esp_log.h"

namespace lgal::i2c {

namespace {
constexpr const char* TAG = "i2c";

i2c_master_bus_handle_t s_bus = nullptr;
uint32_t s_speed_hz = 0;
}  // namespace

esp_err_t init(const Config& cfg) {
    if (s_bus) return ESP_OK;
    i2c_master_bus_config_t bc{};
    bc.i2c_port = cfg.port;
    bc.sda_io_num = cfg.sda;
    bc.scl_io_num = cfg.scl;
    bc.clk_source = I2C_CLK_SRC_DEFAULT;
    bc.glitch_ignore_cnt = 7;
    bc.flags.enable_internal_pullup = 0;  // on the board
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bc, &s_bus), TAG, "bus");
    s_speed_hz = cfg.speed_hz;
    scan();
    return ESP_OK;
}

void scan() {
    if (!s_bus) return;
    // Lists every address that answers, for diagnosis (e.g. a chip whose address pins are
    // bridged differently). Short timeout: a hanging bus must not hold up the boot.
    constexpr int kScanTimeoutMs = 5;
    char list[16 * 5 + 1] = "";
    size_t len = 0;
    int found = 0;
    for (uint8_t a = 0x08; a <= 0x77; ++a) {
        const esp_err_t e = i2c_master_probe(s_bus, a, kScanTimeoutMs);
        if (e == ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "Bus scan stopped at 0x%02x: bus does not respond", a);
            return;
        }
        if (e != ESP_OK) continue;
        ++found;
        if (len + 5 < sizeof(list)) len += snprintf(list + len, sizeof(list) - len, " 0x%02x", a);
    }
    if (found) ESP_LOGI(TAG, "Bus scan: %d device(s) at%s", found, list);
    else ESP_LOGW(TAG, "Bus scan: no devices");
}

bool probe(uint8_t addr) { return s_bus && i2c_master_probe(s_bus, addr, kTimeoutMs) == ESP_OK; }

esp_err_t add_device(uint8_t addr, i2c_master_dev_handle_t* dev) {
    if (!s_bus) return ESP_ERR_INVALID_STATE;
    i2c_device_config_t dc{};
    dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dc.device_address = addr;
    dc.scl_speed_hz = s_speed_hz;
    return i2c_master_bus_add_device(s_bus, &dc, dev);
}

}  // namespace lgal::i2c
