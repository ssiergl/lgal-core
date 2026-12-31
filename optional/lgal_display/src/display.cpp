// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/display/display.h"

#include <atomic>
#include <cstdio>
#include <mutex>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_netif_ip_addr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/device.h"
#include "lgal/display/language.h"
#include "lgal/display/light.h"
#include "lgal/events.h"
#include "lgal/http.h"
#include "lgal/net.h"
#include "lgal/nvs_blob.h"
#include "lgal/ota.h"
#include "lgal/settings.h"
#include "lgal/sysapi.h"
#include "lgal/timesync.h"
#include "panel.h"

namespace lgal::display {
namespace {

constexpr const char* TAG = "display";
constexpr const char *kNamespace = "display", *kKey = "light";
constexpr uint16_t kVersion = 1;
constexpr uint32_t kPeriodMs = 20;
constexpr uint32_t kRestartMs = 24 * 3600 * 1000;  // a panel that lost its settings has them again a day later

Pins s_pins;
std::unique_ptr<Show> (*s_make)(lv_obj_t* screen) = nullptr;
std::atomic<bool> s_running{false};
std::atomic<uint8_t> s_percent{0};
std::mutex s_lock;
Brightness s_brightness;  // s_lock

Brightness brightness() {
    const std::lock_guard<std::mutex> lock(s_lock);
    return s_brightness;
}

uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

void task(void*) {
    lv_init();
    lv_tick_set_cb(now_ms);
    static Panel panel;
    if (const esp_err_t err = panel.begin(s_pins); err != ESP_OK) {
        ESP_LOGE(TAG, "Not available: %s", esp_err_to_name(err));
        vTaskDelete(nullptr);
    }
    const std::unique_ptr<Show> show = s_make(lv_screen_active());
    s_running = true;
    Keys keys;
    uint32_t restarted_ms = now_ms();
    float light = 0;
    for (;;) {
        const uint32_t now = now_ms();
        keys.update(!gpio_get_level(s_pins.left), !gpio_get_level(s_pins.right), now);
        if (s_percent == 0) keys.ignore();  // it was off: this press only switches it on
        set_language(settings::language());
        show->update(keys, now);
        if (keys.restart() || now - restarted_ms >= kRestartMs) {
            panel.restart();
            restarted_ms = now;
            light = 0;
        }
        lv_timer_handler();
        if (light == 0) lv_refr_now(nullptr);  // first the picture, then the light
        s_percent = percent(brightness(), {keys.idle_ms(now), show->alarm(), show->busy(), timesync::local_minute()});
        light = fade(light, duty(s_percent));
        panel.light(light);
        vTaskDelay(pdMS_TO_TICKS(kPeriodMs));
    }
}

esp_err_t send(httpd_req_t* req) {
    const Brightness b = brightness();
    Json j;
    j.obj().kv("brightness", static_cast<int64_t>(b.normal)).kv("shown", static_cast<int64_t>(s_percent));
    sysapi::write_night(j, b.night);
    j.end();
    return http::send_json(req, j.c_str());
}

esp_err_t get_display(httpd_req_t* req) {
    if (!http::authorize(req)) return ESP_OK;
    return send(req);
}

esp_err_t put_display(httpd_req_t* req) {
    if (!http::authorize(req)) return ESP_OK;
    std::string body;
    JsonReader doc;
    JsonToken tok[16];
    if (!http::read_json(req, 256, &body, &doc, tok, 16)) return ESP_OK;
    Brightness b = brightness();
    const char* wrong = nullptr;
    if (const JsonValue x = doc.root()["brightness"]; x.valid()) {
        int64_t percent = 0;
        if (!x.get(&percent) || percent < kLowest || percent > 100) wrong = "brightness";
        b.normal = static_cast<uint8_t>(percent);
    }
    if (const JsonValue x = doc.root()["night"]; !wrong && x.valid()) wrong = sysapi::read_night(x, &b.night);
    if (wrong) return http::param_error(req, wrong);
    if (const esp_err_t err = nvs_blob::save(kNamespace, kKey, kVersion, b); err != ESP_OK)
        return http::send_error(req, "500 Internal Server Error", "storage_error", esp_err_to_name(err));
    {
        const std::lock_guard<std::mutex> lock(s_lock);
        s_brightness = b;
    }
    events::note("settings", req, events::kDisplay);
    return send(req);
}

std::string ip_text(uint32_t ip) {
    if (!ip) return "";
    char out[16];
    const esp_ip4_addr_t a{ip};
    std::snprintf(out, sizeof(out), IPSTR, IP2STR(&a));
    return out;
}

}  // namespace

esp_err_t start(const Pins& pins, std::unique_ptr<Show> (*make)(lv_obj_t* screen)) {
    s_pins = pins;
    s_make = make;
    Brightness b;
    if (nvs_blob::load(kNamespace, kKey, kVersion, &b) && valid(b)) s_brightness = b;
    gpio_config_t buttons{};
    buttons.pin_bit_mask = 1ULL << pins.left | 1ULL << pins.right;
    buttons.mode = GPIO_MODE_INPUT;
    buttons.pull_up_en = GPIO_PULLUP_ENABLE;
    if (const esp_err_t err = gpio_config(&buttons); err != ESP_OK) return err;
    // The lowest priority: measuring, network and web server go first. Not on the core that has the network
    const bool ok = xTaskCreatePinnedToCore(task, "display", 10240, nullptr, 1, nullptr, 1) == pdPASS;
    return ok ? ESP_OK : ESP_ERR_NO_MEM;
}

void register_handlers(httpd_handle_t server) {
    http::route(server, "/api/v1/system/display", HTTP_GET, get_display);
    http::route(server, "/api/v1/system/display", HTTP_PUT, put_display);
    sysapi::add_info([](Json& j) { j.kv("display", s_running.load()); });
}

Device this_device() {
    const net::Status n = net::status();
    const bool lan = n.active == net::Iface::Lan, wifi = n.active == net::Iface::Wlan;
    Device d;
    d.model = device::with_kind(LGAL_BOARD_MODEL);
    d.name = device::hostname();
    d.firmware = esp_app_get_description()->version;
    d.net = lan ? Device::Net::Lan : wifi ? Device::Net::Wifi : Device::Net::None;
    d.address = ip_text(lan ? n.eth_ip : wifi ? n.wlan_ip : 0);
    d.setup = n.ap_active;
    d.setup_name = device::setup_ssid();
    d.setup_address = "http://" + ip_text(net::setup_ap_ip());
    d.configured = settings::setup_completed();
    d.minute = timesync::local_minute();
    if (ota::in_progress()) {
        const ota::Status s = ota::status();
        const bool known = s.state == ota::State::Running && s.total > 0;
        d.update = known ? static_cast<int>(int64_t{s.received} * 100 / s.total) : 0;
    }
    return d;
}

}  // namespace lgal::display
