// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Build check of the core (tests/firmware): starts every module the way a device does and
// sets each hook once, so the compiler and the linker see all of the core. The image is not
// meant for a real device.
#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/display/display.h"
#include "lgal/events.h"
#include "lgal/ha.h"
#include "lgal/http.h"
#include "lgal/json.h"
#include "lgal/net.h"
#include "lgal/ota.h"
#include "lgal/settings.h"
#include "lgal/start.h"
#include "lgal/sysapi.h"
#include "lgal/ws.h"

extern const char texts_js_start[] asm("_binary_texts_js_start");

namespace {

const char* TAG = "test";
std::atomic<bool> s_busy{false};  // the device's own work, e.g. a running actuator

void log_event(const char* code, lgal::events::By, int32_t value) {
    ESP_LOGI(TAG, "Event %s (%ld)", code, static_cast<long>(value));
}

esp_err_t home_page(httpd_req_t* req) { return lgal::http::send_json(req, "{\"device\":\"test\"}"); }

// A route of the device with optional parameters: checked by the core, preset when they are missing
esp_err_t get_sample(httpd_req_t* req) {
    if (!lgal::http::authorize(req)) return ESP_OK;  // answered with 401 or 403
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

void write_status(lgal::Json& j) {
    j.kv("uptime_s", static_cast<int64_t>(xTaskGetTickCount() / configTICK_RATE_HZ)).kv("busy", s_busy.load());
}

// A message of its page: {"type":"busy","on":true}
const char* on_busy(int, const lgal::JsonValue& message, lgal::Json& reply) {
    bool on = false;
    if (!message["on"].get(&on)) return "invalid_param";
    s_busy = on;
    lgal::ha::notify();
    reply.kv("busy", on);
    return nullptr;
}

// Home Assistant: what the device adds, a switch with its state and its command
void add_entities(lgal::ha::Entities& e) {
    if (lgal::Json* j = e.add("busy", "switch", e.info().control))
        j->kv("name", "Busy").kv("state_topic", e.topic("busy")).kv("command_topic", e.topic("busy/set")).end();
}

bool put_topics(lgal::ha::Topics& t) {
    t.put("busy", s_busy ? "ON" : "OFF");
    return false;
}

bool on_command(std::string_view topic, std::string_view payload) {
    if (topic != "busy/set" || (payload != "ON" && payload != "OFF")) return false;
    s_busy = payload == "ON";
    return true;
}

// The display: its name for a moment, then what it knows about itself. The left button starts the setup Wi-Fi
class Show : public lgal::display::Show {
public:
    explicit Show(lv_obj_t* screen) : screen_(screen), start_(std::make_unique<lgal::display::Start>(screen)) {}

    void update(lgal::display::Keys& keys, uint32_t now_ms) override {
        const lgal::display::Device device = lgal::display::this_device();
        if (start_) start_->update(device);
        if (start_ && now_ms - started_ms_ > 2500) {
            start_.reset();
            frame_ = std::make_unique<lgal::display::Frame>(screen_, lgal::display::Frame::Place{});
            frame_->buttons({"Setup"}, {});
            info_ = std::make_unique<lgal::display::Info>(*frame_);
        }
        if (!info_) return;
        info_->update(device);
        frame_->state(s_busy ? lgal::display::kWarn : lgal::display::kOk, s_busy ? "Busy" : "Ready");
        frame_->corner(lgal::display::corner(device).c_str());
        frame_->pressed(static_cast<int>(keys.down()), keys.progress());
        if (keys.pressed() == lgal::display::Key::Left) lgal::net::start_setup_ap(true);
    }
    bool alarm() const override { return s_busy; }
    bool busy() const override { return false; }

private:
    lv_obj_t* screen_;
    std::unique_ptr<lgal::display::Start> start_;
    std::unique_ptr<lgal::display::Frame> frame_;
    std::unique_ptr<lgal::display::Info> info_;
    uint32_t started_ms_ = lv_tick_get();
};

constexpr lgal::display::Pins kDisplay{.host = SPI3_HOST, .sclk = GPIO_NUM_16, .mosi = GPIO_NUM_15, .miso = GPIO_NUM_39, .cs = GPIO_NUM_17,
                                       .dc = GPIO_NUM_18, .reset = GPIO_NUM_41, .backlight = GPIO_NUM_7, .left = GPIO_NUM_21, .right = GPIO_NUM_38};

// A device that adds nothing hands over only its name
[[maybe_unused]] const lgal::ha::Device kNameOnly{.product = "LGAL Test"};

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
    lgal::display::start(kDisplay, [](lv_obj_t* screen) -> std::unique_ptr<lgal::display::Show> { return std::make_unique<Show>(screen); });

    lgal::start::network();
    lgal::start::time_sync();
    lgal::ota::set_guard([](std::string& reason) {
        if (!s_busy) return true;
        reason = "busy";  // the pages show the text err.busy
        return false;
    });
    lgal::ota::set_lock_hook([](bool locked) { ESP_LOGI(TAG, "OTA lock %d", locked); });
    lgal::ota::set_change_hook([] { lgal::ws::notify(); });
    lgal::start::mqtt({.product = "LGAL Test", .entities = add_entities, .topics = put_topics,
                       .commands = {"busy/set"}, .command = on_command});
    lgal::sysapi::set_home_page(home_page);  // without a web UI; www/ replaces it in web_server()
    if (httpd_handle_t server = lgal::start::web_server()) {
        lgal::ws::set_status_writer(write_status);
        lgal::ws::on_message("busy", on_busy);
        lgal::display::register_handlers(server);
        lgal::http::route(server, "/api/v1/sample", HTTP_GET, get_sample);
        lgal::sysapi::add_info([](lgal::Json& j) { j.kv("busy", s_busy.load()); });
        lgal::sysapi::add_i18n(texts_js_start);
    }

    lgal::start::confirm_update();
    lgal::start::watch_button();
    lgal::start::ready();
    for (;;) {
        const bool busy = s_busy;
        std::vector<std::string> conditions;
        if (busy) conditions.push_back("busy");
        lgal::start::poll(busy);
        lgal::start::status_light(false, busy, conditions);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
