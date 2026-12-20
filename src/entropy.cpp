// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/entropy.h"

#include "bootloader_random.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lgal/entropy_core.h"

namespace lgal::entropy {

namespace {
constexpr const char* TAG = "entropy";
StaticSemaphore_t s_mx_buf;
SemaphoreHandle_t s_mx = nullptr;  // created by init(), which runs before any other task
Policy s_policy;                   // under s_mx
bool s_adc = false;                // SAR ADC noise source on; under s_mx

struct Guard {
    Guard() {
        if (s_mx) xSemaphoreTake(s_mx, portMAX_DELAY);
    }
    ~Guard() {
        if (s_mx) xSemaphoreGive(s_mx);
    }
};

// Under s_mx: switches the noise source to what the policy asks for
void apply() {
    const bool on = s_policy.noise_source();
    if (on == s_adc) return;
    if (on)
        bootloader_random_enable();
    else
        bootloader_random_disable();
    s_adc = on;
    ESP_LOGD(TAG, "SAR ADC noise source %s", on ? "on" : "off");
}
}  // namespace

void init() {
    if (!s_mx) s_mx = xSemaphoreCreateMutexStatic(&s_mx_buf);
    Guard g;
    s_policy.start();
    apply();
}

void radio(bool on) {
    Guard g;
    s_policy.radio(on);
    apply();
}

AdcLease::AdcLease() {
    Guard g;
    s_policy.adc_acquire();
    apply();
}

AdcLease::~AdcLease() {
    Guard g;
    s_policy.adc_release();
    apply();
}

}  // namespace lgal::entropy
