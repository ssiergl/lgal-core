// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// When the SAR ADC noise source of lgal::entropy may run (no ESP-IDF calls, host tested).
//
// The source must be off while Wi-Fi uses the radio and while an ADC user measures: ESP-IDF
// does not allow it together with RF or the ADC. Otherwise it runs once init() was called.

namespace lgal::entropy {

class Policy {
public:
    void start() { started_ = true; }
    void radio(bool on) { radio_ = on; }
    void adc_acquire() { ++adc_users_; }
    void adc_release() {
        if (adc_users_ > 0) --adc_users_;
    }
    bool noise_source() const { return started_ && !radio_ && adc_users_ == 0; }

private:
    bool started_ = false;
    bool radio_ = false;
    int adc_users_ = 0;
};

}  // namespace lgal::entropy
