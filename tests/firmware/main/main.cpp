// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Build check of the core (tests/firmware): starts every module the way a device does and
// sets each hook once, so the compiler and the linker see all of the core. The image is not
// meant for a real device.
#include <cstring>
#include <string>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/events.h"
#include "lgal/http.h"
#include "lgal/json.h"
#include "lgal/mqtt.h"
#include "lgal/ota.h"
#include "lgal/settings.h"
#include "lgal/start.h"
#include "lgal/sysapi.h"
#include "lgal/ws.h"

namespace {

const char* TAG = "test";
bool s_busy = false;  // the device's own work, e.g. a running actuator

void log_event(const char* code, lgal::events::By, int32_t value) {
    ESP_LOGI(TAG, "Event %s (%ld)", code, static_cast<long>(value));
}

esp_err_t home_page(httpd_req_t* req) { return lgal::http::send_json(req, "{\"device\":\"test\"}"); }

// A route of the device with optional parameters: checked by the core, preset when they are missing
esp_err_t get_sample(httpd_req_t* req) {
    char name[24] = "sample";
    uint8_t level = 1;
    uint32_t ul = 1000;
    bool given = false, on = true;
    if (!lgal::http::optional_str(req, "name", name, sizeof(name), &given, "name: max. 23 bytes") ||
        !lgal::http::optional_int(req, "level", 0, 2, &level) ||
        !lgal::http::optional_decimal(req, "ml", 1000, 1, 1000000, &ul) ||
        !lgal::http::optional_word(req, "state", "state=on|off", [&on](const char* v) {
            on = std::strcmp(v, "on") == 0;
            return on || std::strcmp(v, "off") == 0;
        }))
        return ESP_OK;  // answered with 400
    lgal::Json j;
    j.obj().kv("name", name).kv("renamed", given).kv("level", static_cast<int>(level)).kv("ml", ul / 1000.0, 3);
    j.kv("on", on).kv("raw", lgal::http::query_has(req, "raw")).end();
    return lgal::http::send_json(req, j.c_str());
}

void write_status(lgal::Json& j) { j.kv("uptime_s", static_cast<int64_t>(xTaskGetTickCount() / configTICK_RATE_HZ)); }

const char* on_ping(int, const lgal::JsonValue&, lgal::Json& reply) {
    reply.kv("pong", true);
    return nullptr;
}

void on_connect(lgal::mqtt::Session& s) { s.subscribe(s.base() + "/cmd/#"); }

void on_data(const char* topic, int topic_len, const char*, int data_len, bool) {
    ESP_LOGI(TAG, "MQTT %.*s (%d bytes)", topic_len, topic, data_len);
}

}  // namespace

extern "C" void app_main(void) {
    lgal::start::basics();
    lgal::events::set_hook(log_event);
    lgal::settings::set_factory_reset_hook([] { ESP_LOGI(TAG, "Factory reset"); });
    lgal::sysapi::set_restart_hook([] { ESP_LOGI(TAG, "Restart"); });

    lgal::start::Supply supply;
    supply.limits = {.missing_mv = 12000, .low_mv = 20000};
    supply.lost = [] { ESP_LOGW(TAG, "Outputs off"); };
    lgal::start::check_supply(supply);
    if (!lgal::start::clock_module()) ESP_LOGW(TAG, "No clock module");

    const bool online = lgal::start::network();
    lgal::start::time_sync();
    lgal::ota::set_guard([](std::string& reason) {
        if (!s_busy) return true;
        reason = "busy";  // the pages translate it with the texts of add_i18n
        return false;
    });
    lgal::ota::set_lock_hook([](bool locked) { ESP_LOGI(TAG, "OTA lock %d", locked); });
    lgal::ota::set_change_hook([] { lgal::ws::notify(); });
    if (online) {
        lgal::mqtt::set_handlers(on_connect, on_data);
        if (lgal::mqtt::init() != ESP_OK) ESP_LOGE(TAG, "MQTT not available");
    }
    lgal::sysapi::set_home_page(home_page);  // without a web UI; www/ replaces it in web_server()
    if (httpd_handle_t server = lgal::start::web_server()) {
        lgal::mqtt::register_handlers(server);
        lgal::ws::set_status_writer(write_status);
        lgal::ws::on_message("ping", on_ping);
        lgal::ws::register_handlers(server);
        lgal::http::route(server, "/api/v1/sample", HTTP_GET, get_sample);
        lgal::sysapi::add_info([](lgal::Json& j) { j.kv("busy", s_busy); });
        lgal::sysapi::add_i18n("i18n.add({en:{busy:'The device is busy'},de:{busy:'Das Gerät ist beschäftigt'}});");
    }

    lgal::start::confirm_update();
    lgal::start::watch_button();
    lgal::start::ready();
    for (;;) {
        lgal::start::poll(s_busy);
        lgal::start::status_light(false, false);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
