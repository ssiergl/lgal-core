// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/start.h"

#include <atomic>
#include <cstdio>
#include <ctime>
#include <utility>

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/auth.h"
#include "lgal/button.h"
#include "lgal/captive.h"
#include "lgal/device.h"
#include "lgal/emergency.h"
#include "lgal/entropy.h"
#include "lgal/ha.h"
#include "lgal/http.h"
#include "lgal/i2c_bus.h"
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
#include "sdkconfig.h"

namespace lgal::start {

namespace {
constexpr const char* TAG = "start";

// Crashes in a row. A restart leaves the RTC memory as it is.
RTC_NOINIT_ATTR lgal::emergency::Memory s_crashes;
bool s_emergency = false;              // started without the network
std::atomic<bool> s_go_online{false};  // the button asks for a restart with the network

Pins s_pins;
bool s_powered = true;  // no supply is only known where it is measured
bool s_online = false;
void (*s_supply_lost)() = nullptr;

// What led to this start
lgal::emergency::Start start_kind() {
    using lgal::emergency::Start;
    switch (esp_reset_reason()) {
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_CPU_LOCKUP: return Start::Crash;
        case ESP_RST_SW: return Start::Restart;
        default: return Start::Other;
    }
}

void print_banner() {
    // Deliberately printf instead of ESP_LOG: ends up only on the serial console (first USB flash), not
    // in the RAM log available over the network
    printf("\n========================================================\n");
    printf(" %s · Firmware %s\n", device::with_kind(CONFIG_LGAL_PRODUCT_NAME).c_str(),
           esp_app_get_description()->version);
    printf(" Board       : %s v%s\n", LGAL_BOARD_ID, device::board_version().c_str());
    printf(" MAC         : %s\n", device::mac_str().c_str());
    printf(" Hostname    : %s.local\n", device::hostname().c_str());
    printf(" Setup Wi-Fi : %s\n", device::setup_ssid().c_str());
    printf(" Password    : %s   (setup Wi-Fi and first web login)\n", device::setup_password().c_str());
    if (device::secret_created()) {
        printf("--------------------------------------------------------\n");
        printf(" No device secret was provisioned, this device created\n");
        printf(" its own. Note both now, they cannot be recomputed:\n");
        printf(" Engineering : %s\n", device::engineering_key().c_str());
    }
    printf("========================================================\n\n");
}

// Board revision and supply voltage in /api/v1/system/info
void write_info(Json& j) {
    j.kv("board_rev", device::board_version());
    if (!supply::present()) return;
    j.obj("supply").kv("state", supply::state_name(supply::state()));
    j.kv("volts", supply::millivolts() / 1000.0, 1).end();
}

// The supply can only change while the device runs when USB powers it as well
void watch_supply() {
    using supply::State;
    if (supply::poll()) {
        const State now = supply::state();
        ESP_LOGW(TAG, "Supply %s (%.1f V)", supply::state_name(now), supply::millivolts() / 1000.0);
        if (now == State::Missing && s_supply_lost) s_supply_lost();
    }
    // back after it was missing: the parts on the rail only start cleanly together with the device
    if (supply::returned() && supply::state() != State::Missing && !ota::in_progress()) {
        ESP_LOGW(TAG, "Supply is back, restarting");
        ota::keep_pending_on_restart();  // a new firmware is checked again, not rolled back
        vTaskDelay(pdMS_TO_TICKS(200));  // let the log out
        esp_restart();
    }
}

// Without crashes for a while the count starts again. The emergency mode ends after an hour, or when
// the button asks for it: restart with the network.
void watch_crashes(bool busy) {
    if (s_go_online.exchange(false))
        lgal::emergency::clear(s_crashes);
    else if (!lgal::emergency::poll(s_crashes, s_emergency, esp_timer_get_time() / 1000000, busy))
        return;
    ESP_LOGW(TAG, "Restarting with the network");
    sysapi::restart();
}

bool reachable(const net::Status& st) {
    return http::handle() != nullptr && (st.active != net::Iface::None || st.ap_active);
}
}  // namespace

void basics(const Pins& pins) {
    s_pins = pins;
    s_emergency = lgal::emergency::begin(s_crashes, start_kind());
    entropy::init();  // true random numbers also with the radio off

    // boot = fade in white. The blue pin is a strapping pin: it may only be driven now, after the boot
    led::Config light{};
    light.red = pins.led_red;
    light.green = pins.led_green;
    light.blue = pins.led_blue;
    led::init(light);

    logbuf::init();
    ESP_ERROR_CHECK(settings::init());
    if (!settings::setup_completed()) {
        lgal::emergency::clear(s_crashes);
        s_emergency = false;
    }
    if (s_emergency) ESP_LOGE(TAG, "%u crashes in a row: starting without the network", unsigned(s_crashes.crashes));
    device::init();
    auth::init();
    print_banner();
}

bool emergency() { return s_emergency; }

bool check_supply(const Supply& cfg) {
    s_supply_lost = cfg.lost;
    supply::Config input;
    if (cfg.measured) input.gpio = s_pins.supply;
    input.divider = s_pins.supply_divider;
    input.limits = cfg.limits;
    s_powered = !supply::init(input) || supply::boot_state() != supply::State::Missing;
    if (!s_powered) ESP_LOGW(TAG, "No supply: LAN, clock module and the parts of the device stay off");
    return s_powered;
}

bool clock_module() {
    if (!s_powered) return false;
    i2c::Config bus;
    bus.sda = s_pins.i2c_sda;
    bus.scl = s_pins.i2c_scl;
    const esp_err_t err = i2c::init(bus);
    if (err != ESP_OK) ESP_LOGE(TAG, "I²C bus not available: %s", esp_err_to_name(err));
    return err == ESP_OK && rtc::init() == ESP_OK;
}

bool network() {
    s_online = false;
    if (!s_emergency) {
        net::EthConfig eth{};
        eth.spi_host = s_pins.eth_host;
        eth.mosi = s_pins.eth_mosi;
        eth.miso = s_pins.eth_miso;
        eth.sclk = s_pins.eth_sclk;
        eth.cs = s_pins.eth_cs;
        eth.int_gpio = s_pins.eth_int;
        eth.clock_mhz = CONFIG_LGAL_ETH_SPI_CLOCK_MHZ;
        eth.enabled = s_powered;
        const esp_err_t err = net::init(eth);
        s_online = err == ESP_OK;
        if (!s_online) ESP_LOGE(TAG, "Network not available: %s", esp_err_to_name(err));
    }
    if (s_online) {
        captive::start();
        return true;
    }
    // The time synchronisation needs the TCP/IP stack and the event loop nevertheless. They only fail
    // without memory: then a restart is the best try.
    ESP_ERROR_CHECK(esp_netif_init());
    const esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(err);  // invalid state: it runs already
    return false;
}

void time_sync() {
    rtc_trim::init();
    // the clock module is read and written through the trim (in phase, keeps its drift measurement)
    timesync::init(rtc_trim::hooks(), CONFIG_LGAL_TIMEZONE, CONFIG_LGAL_NTP_SERVER);
}

void mqtt(const ha::Device& device) {
    if (!s_online) return;
    ha::init(device);
    const esp_err_t err = mqtt::init();
    if (err != ESP_OK) ESP_LOGE(TAG, "MQTT not available: %s", esp_err_to_name(err));
}

httpd_handle_t web_server() {
    if (!s_online) return nullptr;
    if (!settings::setup_completed())
        net::start_setup_ap(false);  // open until the setup wizard is through
    else if (!s_powered)
        net::start_setup_ap(true);  // no LAN without the supply: reachable also without a Wi-Fi network

    const esp_err_t err = http::start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Web server not available: %s", esp_err_to_name(err));
        return nullptr;
    }
    const httpd_handle_t server = http::handle();
    auth::register_handlers(server);
    sysapi::register_handlers(server);
    netapi::register_handlers(server);
    captive::register_handlers(server);
    setup::register_handlers(server);
    webfiles::register_handlers(server);
    ota::register_handlers(server);
    mqtt::register_handlers(server);
    if (ws::register_handlers(server) != ESP_OK) ESP_LOGE(TAG, "Live values not available");
    if (CONFIG_LGAL_WEB_UI_DIR[0]) sysapi::add_link("app", "Web interface", "/");
    sysapi::add_link("setup", "Setup wizard", "/setup");
    sysapi::add_info(write_info);
    return server;
}

bool reachable() { return reachable(net::status()); }

void confirm_update(std::function<bool()> works) {
    ota::start_rollback_guard([works = std::move(works)] { return (!works || works()) && reachable(); });
}

void watch_button() {
    button::Config cfg{};
    cfg.gpio = s_pins.button;
    cfg.on_setup_ap = [] {
        if (http::handle())
            net::start_setup_ap(true);
        else
            s_go_online = true;  // the setup Wi-Fi is of no use without the web server
    };
    cfg.on_factory_reset = settings::factory_reset;
    const esp_err_t err = button::init(cfg);
    if (err != ESP_OK) ESP_LOGE(TAG, "Button not available: %s", esp_err_to_name(err));
}

void ready() {
    vTaskDelay(pdMS_TO_TICKS(1500));  // let the fade-in finish
    led::set(led::State::Boot, false);
    ESP_LOGI(TAG, "System ready (%s, board %s v%s)", device::with_kind(LGAL_BOARD_MODEL).c_str(), LGAL_BOARD_ID,
             device::board_version().c_str());
}

void poll(bool busy) {
    if (settings::resetting()) return;  // that ends in a restart, another one would cut it off
    watch_supply();
    watch_crashes(busy);
}

void status_light(bool critical, bool warning, const std::vector<std::string>& conditions) {
    using led::State;
    ha::set_alarms(critical, warning, conditions);
    const net::Status st = net::status();
    led::set(State::Critical, critical || s_emergency);
    led::set(State::Warning, warning || !reachable(st));
    led::set(State::SetupAp, st.ap_active);
    led::set(State::IdleLan, st.active == net::Iface::Lan);
    led::set(State::IdleWlan, st.active == net::Iface::Wlan);

    // the night mode dims only the light of a device that has nothing to report
    const timesync::Status now = timesync::status();
    int minute = -1;
    if (now.valid) {
        const time_t t = static_cast<time_t>(now.utc);
        tm local{};
        localtime_r(&t, &local);
        minute = local.tm_hour * 60 + local.tm_min;
    }
    led::set_idle_brightness(led::idle_brightness(settings::led_night(), minute));
}

}  // namespace lgal::start
