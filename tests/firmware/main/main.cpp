// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Build check of the core (tests/firmware): starts every module the way a device does and
// sets each hook once, so the compiler and the linker see all of the core. The pins are those
// of the LGAL base (lgal/base_pins.h); the image is not meant for a real device.
#include <cstring>
#include <string>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/auth.h"
#include "lgal/base_pins.h"
#include "lgal/button.h"
#include "lgal/captive.h"
#include "lgal/device.h"
#include "lgal/entropy.h"
#include "lgal/events.h"
#include "lgal/http.h"
#include "lgal/i2c_bus.h"
#include "lgal/json.h"
#include "lgal/led.h"
#include "lgal/logbuf.h"
#include "lgal/mqtt.h"
#include "lgal/net.h"
#include "lgal/netapi.h"
#include "lgal/ota.h"
#include "lgal/rtc.h"
#include "lgal/rtc_trim.h"
#include "lgal/settings.h"
#include "lgal/setup.h"
#include "lgal/supply.h"
#include "lgal/sysapi.h"
#include "lgal/timesync.h"
#include "lgal/webfiles.h"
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
    lgal::entropy::init();
    lgal::led::Config led{};
    led.red = lgal::base::kLedRed;
    led.green = lgal::base::kLedGreen;
    led.blue = lgal::base::kLedBlue;
    lgal::led::init(led);

    lgal::logbuf::init();
    ESP_ERROR_CHECK(lgal::settings::init());
    lgal::device::init();
    lgal::auth::init();
    lgal::events::set_hook(log_event);

    lgal::supply::Config supply{};
    supply.gpio = lgal::base::kSupplySense;
    supply.divider = lgal::base::kSupplyDivider;
    supply.limits = {.missing_mv = 12000, .low_mv = 20000};
    lgal::supply::init(supply);
    // without its supply the rail of the board is only back-fed through the pins: LAN stays off
    const bool powered = lgal::supply::boot_state() != lgal::supply::State::Missing;

    lgal::net::EthConfig eth{};
    eth.spi_host = lgal::base::kEthSpiHost;
    eth.mosi = lgal::base::kEthMosi;
    eth.miso = lgal::base::kEthMiso;
    eth.sclk = lgal::base::kEthSclk;
    eth.cs = lgal::base::kEthCs;
    eth.int_gpio = lgal::base::kEthInt;
    eth.clock_mhz = CONFIG_LGAL_ETH_SPI_CLOCK_MHZ;
    eth.enabled = powered;
    ESP_ERROR_CHECK(lgal::net::init(eth));
    lgal::captive::start();
    lgal::i2c::Config i2c{};
    i2c.sda = lgal::base::kI2cSda;
    i2c.scl = lgal::base::kI2cScl;
    // a board starts without its clock module too: the time then comes from NTP alone
    if (powered && (lgal::i2c::init(i2c) != ESP_OK || lgal::rtc::init() != ESP_OK)) ESP_LOGW(TAG, "No clock module");
    lgal::rtc_trim::init();
    lgal::timesync::init(lgal::rtc_trim::hooks(), CONFIG_LGAL_TIMEZONE, CONFIG_LGAL_NTP_SERVER);
    lgal::mqtt::set_handlers(on_connect, on_data);
    if (lgal::mqtt::init() != ESP_OK) ESP_LOGE(TAG, "MQTT not available");
    if (!lgal::settings::setup_completed()) lgal::net::start_setup_ap(false);

    ESP_ERROR_CHECK(lgal::http::start());
    httpd_handle_t server = lgal::http::handle();
    lgal::auth::register_handlers(server);
    lgal::sysapi::register_handlers(server);
    lgal::netapi::register_handlers(server);
    lgal::mqtt::register_handlers(server);
    lgal::captive::register_handlers(server);
    lgal::setup::register_handlers(server);
    lgal::sysapi::set_home_page(home_page);  // without a web UI; www/ replaces it in the next line
    lgal::webfiles::register_handlers(server);
    lgal::ws::set_status_writer(write_status);
    lgal::ws::on_message("ping", on_ping);
    lgal::ws::register_handlers(server);
    lgal::http::route(server, "/api/v1/sample", HTTP_GET, get_sample);
    lgal::sysapi::add_link("setup", "Setup wizard", "/setup");
    lgal::sysapi::add_info([](lgal::Json& j) { j.kv("board_rev", lgal::device::board_version()); });
    lgal::sysapi::add_i18n("i18n.add({en:{busy:'The device is busy'},de:{busy:'Das Gerät ist beschäftigt'}});");
    lgal::sysapi::set_restart_hook([] { ESP_LOGI(TAG, "Restart"); });
    lgal::settings::set_factory_reset_hook([] { ESP_LOGI(TAG, "Factory reset"); });
    lgal::ota::set_guard([](std::string& reason) {
        if (!s_busy) return true;
        reason = "busy";  // the pages translate it with the texts of add_i18n
        return false;
    });
    lgal::ota::set_lock_hook([](bool locked) { ESP_LOGI(TAG, "OTA lock %d", locked); });
    lgal::ota::set_change_hook([] { lgal::ws::notify(); });
    lgal::ota::register_handlers(server);
    lgal::ota::start_rollback_guard([] { return lgal::http::handle() != nullptr; });

    lgal::button::Config btn{};
    btn.gpio = lgal::base::kButton;
    btn.on_setup_ap = [] { lgal::net::start_setup_ap(true); };
    btn.on_factory_reset = [] { lgal::settings::factory_reset(); };
    lgal::button::init(btn);

    vTaskDelay(pdMS_TO_TICKS(1500));
    lgal::led::set(lgal::led::State::Boot, false);
    ESP_LOGI(TAG, "%s (board %s v%s) ready", LGAL_BOARD_MODEL, LGAL_BOARD_ID, lgal::device::board_version().c_str());
    for (;;) {
        if (lgal::supply::poll())
            ESP_LOGW(TAG, "Supply %s (%lu mV)", lgal::supply::state_name(lgal::supply::state()),
                     static_cast<unsigned long>(lgal::supply::millivolts()));
        // the supply came back: LAN and clock module start again with the device
        if (lgal::supply::returned() && lgal::supply::state() != lgal::supply::State::Missing) esp_restart();
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
