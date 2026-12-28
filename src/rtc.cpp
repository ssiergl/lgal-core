// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/rtc.h"

#include <sys/time.h>

#include <algorithm>
#include <climits>
#include <cstring>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/i2c_bus.h"
#include "lgal/rtc_core.h"

namespace lgal::rtc {

namespace {
constexpr const char* TAG = "rtc";

i2c_master_dev_handle_t s_rtc = nullptr;
bool s_lost_at_boot = false;

esp_err_t read_regs(uint8_t reg, uint8_t* buf, size_t len) {
    if (!s_rtc) return ESP_ERR_INVALID_STATE;
    return i2c_master_transmit_receive(s_rtc, &reg, 1, buf, len, i2c::kTimeoutMs);
}

esp_err_t write_regs(uint8_t reg, const uint8_t* buf, size_t len) {
    if (!s_rtc) return ESP_ERR_INVALID_STATE;
    uint8_t tmp[16];
    if (len + 1 > sizeof(tmp)) return ESP_ERR_INVALID_SIZE;
    tmp[0] = reg;
    std::memcpy(tmp + 1, buf, len);
    return i2c_master_transmit(s_rtc, tmp, len + 1, i2c::kTimeoutMs);
}
}  // namespace

esp_err_t init() {
    if (s_rtc) return ESP_OK;
    if (!i2c::probe(kAddr)) {
        ESP_LOGW(TAG, "DS3231 (0x68) not found");
        return ESP_ERR_NOT_FOUND;
    }
    ESP_RETURN_ON_ERROR(i2c::add_device(kAddr, &s_rtc), TAG, "device");
    // Control: oscillator on, no square wave, alarms off (INTCN=1)
    const uint8_t ctrl = 0x1C;
    write_regs(0x0E, &ctrl, 1);
    uint8_t status = 0;
    s_lost_at_boot = read_regs(0x0F, &status, 1) == ESP_OK && (status & 0x80);
    ESP_LOGI(TAG, "DS3231 found%s", s_lost_at_boot ? ", oscillator had stopped (time lost)" : "");
    return ESP_OK;
}

bool present() { return s_rtc != nullptr; }

esp_err_t read(int64_t* utc, bool* time_lost) {
    uint8_t r[kTimeRegs];
    ESP_RETURN_ON_ERROR(read_regs(0x00, r, sizeof(r)), TAG, "time");
    uint8_t status = 0;
    ESP_RETURN_ON_ERROR(read_regs(0x0F, &status, 1), TAG, "status");
    *utc = 0;
    const bool sane = decode_time(r, utc);
    *time_lost = (status & 0x80) != 0 || !sane;
    return ESP_OK;
}

esp_err_t write(int64_t utc) {
    uint8_t r[kTimeRegs];
    if (!encode_time(utc, r)) return ESP_ERR_INVALID_ARG;
    ESP_RETURN_ON_ERROR(write_regs(0x00, r, sizeof(r)), TAG, "write");
    // clear OSF, 32 kHz output off (saves battery)
    uint8_t status = 0;
    ESP_RETURN_ON_ERROR(read_regs(0x0F, &status, 1), TAG, "status");
    status &= static_cast<uint8_t>(~(0x80 | 0x08));
    return write_regs(0x0F, &status, 1);
}

esp_err_t temperature(float* celsius) {
    uint8_t r[2];
    ESP_RETURN_ON_ERROR(read_regs(0x11, r, 2), TAG, "temperature");
    *celsius = static_cast<int8_t>(r[0]) + (r[1] >> 6) * 0.25f;
    return ESP_OK;
}

bool lost_at_boot() { return s_lost_at_boot; }

esp_err_t edge_offset(int32_t* offset_ms) {
    uint8_t first = 0, sec = 0;
    ESP_RETURN_ON_ERROR(read_regs(0x00, &first, 1), TAG, "second");
    const int64_t until = esp_timer_get_time() + 1500000;
    do {
        vTaskDelay(1);
        ESP_RETURN_ON_ERROR(read_regs(0x00, &sec, 1), TAG, "second");
        if (sec != first) {
            timeval tv{};
            gettimeofday(&tv, nullptr);
            int64_t utc = 0;
            bool lost = true;
            ESP_RETURN_ON_ERROR(read(&utc, &lost), TAG, "read");
            const int64_t diff = utc * 1000 - (static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000);
            *offset_ms = static_cast<int32_t>(std::clamp<int64_t>(diff, INT32_MIN, INT32_MAX));
            return ESP_OK;
        }
    } while (esp_timer_get_time() < until);
    return ESP_ERR_TIMEOUT;  // oscillator not running
}

esp_err_t write_aligned() {
    timeval tv{};
    gettimeofday(&tv, nullptr);
    const time_t start = tv.tv_sec;
    vTaskDelay(pdMS_TO_TICKS(std::max<int>(0, 998 - static_cast<int>(tv.tv_usec / 1000))));
    do {
        gettimeofday(&tv, nullptr);
    } while (tv.tv_sec == start);  // at most ~2 ms of polling
    return write(tv.tv_sec);
}

esp_err_t aging(int8_t* offset) {
    uint8_t v = 0;
    ESP_RETURN_ON_ERROR(read_regs(0x10, &v, 1), TAG, "aging");
    *offset = static_cast<int8_t>(v);
    return ESP_OK;
}

esp_err_t set_aging(int8_t offset) {
    const uint8_t v = static_cast<uint8_t>(offset);
    ESP_RETURN_ON_ERROR(write_regs(0x10, &v, 1), TAG, "aging");
    // New calibration effective at once: trigger temperature conversion (CONV)
    uint8_t ctrl = 0;
    ESP_RETURN_ON_ERROR(read_regs(0x0E, &ctrl, 1), TAG, "control");
    ctrl |= 0x20;
    return write_regs(0x0E, &ctrl, 1);
}

}  // namespace lgal::rtc
