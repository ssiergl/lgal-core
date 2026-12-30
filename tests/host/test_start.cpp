// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the common start of the devices (lgal/start.h): whole runs of a device, from the
// start over its loop to the next restart. The modules it brings together are fakes here, they note
// what was called; the count of the crashes, the states of the supply and the JSON are the real ones.
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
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
#include "lgal/start.h"
#include "lgal/supply.h"
#include "lgal/sysapi.h"
#include "lgal/timesync.h"
#include "lgal/webfiles.h"
#include "lgal/ws.h"

namespace start = lgal::start;
using lgal::led::State;
using Supply = lgal::supply::State;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

// ---------------------------------------------------------------- the device around the start

struct Restart {};  // esp_restart()

static struct Board {  // survives a restart
    bool setup_done = true;
    uint32_t mv = 24000;  // supply
    bool i2c_ok = true, rtc_there = true;
    esp_err_t net = ESP_OK, mqtt = ESP_OK, http = ESP_OK, ws = ESP_OK, loop = ESP_OK, button = ESP_OK;
} g_board;

static struct Run {  // from one start to the next
    int64_t us = 0;
    std::vector<std::string> calls;
    std::string log;
    std::map<State, bool> light;
    int idle = -1;
    std::string reported;  // to Home Assistant
    bool eth = false, server = false, updating = false, resetting = false, lost = false;
    lgal::net::Status net;
    lgal::supply::Tracker supply;
    bool sense = false;
    lgal::timesync::Status time{};
    lgal::led::NightMode night;
    lgal::button::Config button{};
    std::function<bool()> check;
    void (*info)(lgal::Json&) = nullptr;
} g_run;

static void call(std::string what) { g_run.calls.push_back(std::move(what)); }
static int count(const std::string& what) {
    return static_cast<int>(std::count(g_run.calls.begin(), g_run.calls.end(), what));
}
static bool called(const std::string& what) { return count(what) == 1; }
// All of them were called, once and in this order
static bool in_order(const std::vector<std::string>& what) {
    auto at = g_run.calls.begin();
    for (const auto& w : what) {
        const auto found = std::find(at, g_run.calls.end(), w);
        if (count(w) != 1 || found == g_run.calls.end()) {
            std::printf("  not (once) in order: %s\n", w.c_str());
            return false;
        }
        at = found + 1;
    }
    return true;
}
static bool logged(const char* text) { return g_run.log.find(text) != std::string::npos; }

void log_host(char level, const char* tag, const char* text) {
    g_run.log += std::string(1, level) + " " + tag + ": " + text + "\n";
}
void abort_host(const char* what) {
    std::printf("  aborted: %s\n", what);
    std::exit(1);
}

static esp_reset_reason_t g_reset = ESP_RST_POWERON;
esp_reset_reason_t esp_reset_reason() { return g_reset; }
void esp_restart() {
    call("restart");
    throw Restart{};
}
int64_t esp_timer_get_time() { return g_run.us; }
void vTaskDelay(TickType_t ms) { g_run.us += int64_t(ms) * 1000; }
const esp_app_desc_t* esp_app_get_description() {
    static const esp_app_desc_t app{"1.2.3"};
    return &app;
}
esp_err_t esp_netif_init() { return call("tcpip"), ESP_OK; }
esp_err_t esp_event_loop_create_default() { return call("event_loop"), g_board.loop; }

namespace lgal {
namespace entropy {
void init() { call("entropy"); }
}  // namespace entropy
namespace logbuf {
void init(size_t) { call("logbuf"); }
}  // namespace logbuf
namespace led {
esp_err_t init(const Config& c) {
    call("led");
    CHECK(c.red == GPIO_NUM_48 && c.green == GPIO_NUM_47 && c.blue == GPIO_NUM_45);
    g_run.light[State::Boot] = true;
    return ESP_OK;
}
void set(State s, bool on) { g_run.light[s] = on; }
void set_idle_brightness(uint8_t percent) { g_run.idle = percent; }
}  // namespace led
namespace settings {
esp_err_t init() { return call("settings"), ESP_OK; }
bool setup_completed() { return g_board.setup_done; }
led::NightMode led_night() { return g_run.night; }
void factory_reset() {
    call("factory_reset");
    g_run.resetting = true;
    g_board.setup_done = false;
    esp_restart();
}
bool resetting() { return g_run.resetting; }
}  // namespace settings
namespace device {
void init() { call("device"); }
bool secret_created() { return true; }
static const std::string kText = "x";
const std::string& mac_str() { return kText; }
std::string hostname() { return kText; }
const std::string& setup_ssid() { return kText; }
const std::string& setup_password() { return kText; }
const std::string& engineering_key() { return kText; }
const std::string& board_version() {
    static const std::string v = "1.1";
    return v;
}
std::string with_kind(const char* name) { return std::string(name) + " A"; }
}  // namespace device
namespace auth {
esp_err_t init() { return call("auth"), ESP_OK; }
esp_err_t register_handlers(httpd_handle_t) { return call("api auth"), ESP_OK; }
}  // namespace auth
namespace supply {
static constexpr Limits kLimits{12000, 20000};
static Supply s_boot;
bool init(const Config& c) {
    call("supply " + std::to_string(c.gpio));
    if (c.gpio == GPIO_NUM_NC) return false;
    CHECK(c.divider == 11 && c.limits.missing_mv == 12000 && c.limits.low_mv == 20000);
    g_run.sense = true;
    s_boot = classify(g_board.mv, c.limits);
    g_run.supply = Tracker(c.limits, s_boot);
    return true;
}
bool present() { return g_run.sense; }
bool poll() { return g_run.sense && g_run.supply.update(g_board.mv); }
Supply state() { return g_run.supply.state(); }
Supply boot_state() { return s_boot; }
uint32_t millivolts() { return g_board.mv; }
bool returned() { return g_run.supply.returned(); }
}  // namespace supply
namespace i2c {
esp_err_t init(const Config& c) {
    call("i2c");
    CHECK(c.sda == GPIO_NUM_8 && c.scl == GPIO_NUM_14);
    return g_board.i2c_ok ? ESP_OK : ESP_FAIL;
}
}  // namespace i2c
namespace rtc {
esp_err_t init() { return call("rtc"), g_board.rtc_there ? ESP_OK : ESP_ERR_NOT_FOUND; }
}  // namespace rtc
namespace net {
esp_err_t init(const EthConfig& e) {
    call("net");
    CHECK(e.spi_host == SPI2_HOST && e.mosi == GPIO_NUM_11 && e.miso == GPIO_NUM_13 && e.sclk == GPIO_NUM_12);
    CHECK(e.cs == GPIO_NUM_10 && e.int_gpio == GPIO_NUM_9 && e.clock_mhz == 20);
    if (g_board.net != ESP_OK) return g_board.net;
    g_run.eth = e.enabled;
    if (e.enabled) g_run.net.active = Iface::Lan;
    return ESP_OK;
}
esp_err_t start_setup_ap(bool temporary) {
    call(temporary ? "setup_ap 30 min" : "setup_ap");
    g_run.net.ap_active = true;
    return ESP_OK;
}
Status status() { return g_run.net; }
}  // namespace net
namespace captive {
esp_err_t start() { return call("captive"), ESP_OK; }
esp_err_t register_handlers(httpd_handle_t) { return call("api captive"), ESP_OK; }
}  // namespace captive
namespace rtc_trim {
void init() { call("rtc_trim"); }
timesync::RtcHooks hooks() { return {}; }
}  // namespace rtc_trim
namespace timesync {
void init(const RtcHooks&, const char* tz, const char* ntp, bool (*)(const char*)) {
    call(std::string("timesync ") + tz + " " + ntp);
}
Status status() { return g_run.time; }
}  // namespace timesync
namespace http {
static int s_server;
esp_err_t start() {
    call("http");
    g_run.server = g_board.http == ESP_OK;
    return g_board.http;
}
httpd_handle_t handle() { return g_run.server ? &s_server : nullptr; }
}  // namespace http
namespace sysapi {
static void (*s_prepare)() = nullptr;
esp_err_t register_handlers(httpd_handle_t) { return call("api system"), ESP_OK; }
void add_link(const char* id, const char*, const char* path) { call(std::string("link ") + id + " " + path); }
void add_info(void (*write)(Json&)) { g_run.info = write; }
void set_restart_hook(void (*prepare)()) { s_prepare = prepare; }
void restart() {
    if (s_prepare) s_prepare();
    esp_restart();
}
}  // namespace sysapi
namespace netapi {
esp_err_t register_handlers(httpd_handle_t) { return call("api network"), ESP_OK; }
}  // namespace netapi
namespace setup {
esp_err_t register_handlers(httpd_handle_t) { return call("api setup"), ESP_OK; }
}  // namespace setup
namespace webfiles {
esp_err_t register_handlers(httpd_handle_t) { return call("web files"), ESP_OK; }
}  // namespace webfiles
namespace ha {
void init(const Device& device) { call(std::string("home assistant ") + device.product); }
void set_alarms(bool critical, bool warning, const std::vector<std::string>& conditions) {
    g_run.reported = critical ? "critical" : warning ? "warning" : "";
    for (const auto& c : conditions) g_run.reported += " " + c;
}
}  // namespace ha
namespace mqtt {
esp_err_t init() { return call("mqtt"), g_board.mqtt; }
esp_err_t register_handlers(httpd_handle_t) { return call("api mqtt"), ESP_OK; }
}  // namespace mqtt
namespace ws {
esp_err_t register_handlers(httpd_handle_t) { return call("live values"), g_board.ws; }
}  // namespace ws
namespace ota {
esp_err_t register_handlers(httpd_handle_t) { return call("api update"), ESP_OK; }
bool in_progress() { return g_run.updating; }
void keep_pending_on_restart() { call("keep new firmware"); }
void start_rollback_guard(std::function<bool()> check) {
    call("rollback guard");
    g_run.check = std::move(check);
}
}  // namespace ota
namespace button {
esp_err_t init(const Config& c) {
    call("button");
    CHECK(c.gpio == GPIO_NUM_0);
    g_run.button = c;
    return g_board.button;
}
}  // namespace button
}  // namespace lgal

// ---------------------------------------------------------------- a device

static bool g_powered, g_clock, g_online, g_works;
static httpd_handle_t g_server;

// app_main up to the loop. sense: the board can measure its supply
static void boot(esp_reset_reason_t why, bool sense = true) {
    g_run = Run{};
    g_reset = why;
    g_works = true;
    // the banner of the start goes nowhere
    std::fflush(stdout);
    const int out = dup(1), null = open("/dev/null", O_WRONLY);
    dup2(null, 1);
    start::basics();
    std::fflush(stdout);
    dup2(out, 1);
    close(out);
    close(null);

    start::Supply supply;
    supply.limits = lgal::supply::kLimits;
    supply.measured = sense;
    supply.lost = [] { call("outputs off"); };
    lgal::sysapi::set_restart_hook([] { call("work ended"); });
    g_powered = start::check_supply(supply);
    g_clock = start::clock_module();
    g_online = start::network();
    start::time_sync();
    start::mqtt({.product = "LGAL Test"});
    g_server = start::web_server();
    start::confirm_update([] { return g_works; });
    start::watch_button();
    start::ready();
}

// The loop for that long; true = the device restarted
static bool run(double seconds, bool busy = false) {
    const int64_t end = g_run.us + int64_t(seconds * 1e6);
    try {
        while (g_run.us < end) {
            start::poll(busy);
            vTaskDelay(500);
        }
    } catch (const Restart&) {
        return true;
    }
    return false;
}

static void crash(int times) {
    for (int i = 0; i < times; ++i) boot(ESP_RST_PANIC);
}

static std::string info() {
    lgal::Json j;
    j.obj();
    g_run.info(j);
    j.end();
    return j.c_str();
}

// ---------------------------------------------------------------- tests

static void test_normal() {
    boot(ESP_RST_POWERON);
    CHECK(in_order({"entropy", "led", "logbuf", "settings", "device", "auth", "supply 6", "i2c", "rtc", "net", "captive",
                    "rtc_trim", "timesync UTC0 ntp.example", "home assistant LGAL Test", "mqtt", "http", "rollback guard",
                    "button"}));
    for (const char* api : {"api auth", "api system", "api network", "api captive", "api setup", "web files", "api update",
                            "api mqtt", "live values", "link app /", "link setup /setup"})
        CHECK(called(api));
    CHECK(g_powered && g_clock && g_online && g_server && !start::emergency());
    CHECK(g_run.eth && !g_run.net.ap_active);  // set up and with LAN: no setup Wi-Fi
    CHECK(count("tcpip") == 0);
    CHECK(!g_run.light[State::Boot]);
    CHECK(logged("System ready (LGAL Test A, board x1v1 v1.1)"));
    CHECK(info() == R"({"board_rev":"1.1","supply":{"state":"ok","volts":24.0}})");
    CHECK(!run(24 * 3600));
    CHECK(count("outputs off") == 0);
}

static void test_supply() {
    // only USB power: LAN and clock module stay off, the setup Wi-Fi opens for a while instead
    g_board.mv = 300;
    boot(ESP_RST_POWERON);
    CHECK(!g_powered && !g_clock && g_online && g_server);
    CHECK(count("i2c") == 0 && count("rtc") == 0 && !g_run.eth);
    CHECK(called("setup_ap 30 min") && count("setup_ap") == 0);
    CHECK(info() == R"({"board_rev":"1.1","supply":{"state":"missing","volts":0.3}})");
    CHECK(!run(3600));
    // the supply comes: a restart, so that they start; a new firmware keeps its chance
    g_board.mv = 24000;
    CHECK(run(10) && in_order({"keep new firmware", "restart"}));
    boot(ESP_RST_SW);
    CHECK(g_powered && g_clock && g_run.eth);

    // it goes away while the device runs: the device switches its outputs off, once
    g_board.mv = 0;
    CHECK(!run(60) && count("outputs off") == 1);
    // too low is not away, at the start and later
    g_board.mv = 15000;
    boot(ESP_RST_POWERON);
    CHECK(g_powered && !run(60));
    g_board.mv = 24000;
    CHECK(!run(60) && lgal::supply::state() == Supply::Ok);
    g_board.mv = 15000;
    CHECK(!run(60) && lgal::supply::state() == Supply::Low && count("outputs off") == 0);

    // it comes back: not in the middle of an update or a factory reset
    g_board.mv = 24000;
    boot(ESP_RST_POWERON);
    g_board.mv = 0;
    CHECK(!run(10));
    g_board.mv = 24000;
    g_run.updating = true;
    CHECK(!run(60));
    g_board.mv = 0;  // gone again meanwhile
    CHECK(!run(60));
    g_run.updating = false;
    CHECK(!run(60));
    g_board.mv = 24000;
    g_run.resetting = true;
    CHECK(!run(60));
    g_run.resetting = false;
    CHECK(run(10));

    // a board that cannot measure it: the pin is not touched, and it counts as there
    g_board.mv = 0;
    boot(ESP_RST_POWERON, false);
    CHECK(called("supply -1") && g_powered && g_clock && g_run.eth);
    CHECK(info() == R"({"board_rev":"1.1"})");
    CHECK(!run(60) && count("outputs off") == 0);
    g_board.mv = 24000;
}

static void test_missing_parts() {
    // no clock module, no I²C bus: the time comes from the network
    g_board.rtc_there = false;
    boot(ESP_RST_POWERON);
    CHECK(!g_clock && g_online && called("timesync UTC0 ntp.example"));
    g_board.rtc_there = true;
    g_board.i2c_ok = false;
    boot(ESP_RST_POWERON);
    CHECK(!g_clock && count("rtc") == 0 && g_online && logged("I²C bus not available"));
    g_board.i2c_ok = true;
    // no button: the device runs all the same
    g_board.button = ESP_ERR_NO_MEM;
    boot(ESP_RST_POWERON);
    CHECK(g_server && logged("Button not available"));
    g_board.button = ESP_OK;
    // no MQTT, no live values: the web server is there
    g_board.mqtt = g_board.ws = ESP_ERR_NO_MEM;
    boot(ESP_RST_POWERON);
    CHECK(g_server && called("button") && logged("MQTT not available") && logged("Live values not available"));
    g_board.mqtt = g_board.ws = ESP_OK;
}

static void test_setup() {
    // not set up yet: the setup Wi-Fi stays open, with the supply and without
    g_board.setup_done = false;
    for (uint32_t mv : {24000u, 0u}) {
        g_board.mv = mv;
        boot(ESP_RST_POWERON);
        CHECK(called("setup_ap") && count("setup_ap 30 min") == 0);
    }
    g_board.mv = 24000;
    // there is no work to go on with, and the setup needs the network: never the emergency mode
    crash(10);
    CHECK(g_online && g_server && !start::emergency() && called("setup_ap"));
    g_board.setup_done = true;
    boot(ESP_RST_SW);  // nor are the crashes from before remembered
    CHECK(g_online);
    boot(ESP_RST_POWERON);
}

static void test_emergency() {
    boot(ESP_RST_POWERON);
    crash(2);
    CHECK(g_online && !start::emergency());
    crash(1);  // the third one in a row
    CHECK(!g_online && !g_server && start::emergency() && logged("3 crashes in a row"));
    CHECK(g_powered && g_clock);
    CHECK(count("net") == 0 && count("http") == 0 && count("captive") == 0 && !g_run.net.ap_active);
    CHECK(count("mqtt") == 0 && count("home assistant LGAL Test") == 0 && count("live values") == 0);
    CHECK(in_order({"tcpip", "event_loop", "rtc_trim", "timesync UTC0 ntp.example"}));  // the time goes on
    start::status_light(false, false);
    CHECK(g_run.light[State::Critical] && g_run.light[State::Warning]);

    // after an hour it tries the network again, but not in the middle of its work
    CHECK(!run(3590));
    CHECK(!run(600, true));
    CHECK(run(1) && in_order({"work ended", "restart"}));
    boot(ESP_RST_SW);
    CHECK(g_online && g_server && !start::emergency());
    crash(1);  // still the same: back at once
    CHECK(!g_online && start::emergency());

    // held button: the network is back at once, the device ends its work first
    g_run.button.on_setup_ap();
    CHECK(!g_run.net.ap_active);
    CHECK(run(1, true) && in_order({"work ended", "restart"}));
    boot(ESP_RST_SW);
    CHECK(g_online && !run(60));  // the button was asked once
    crash(2);
    CHECK(g_online);  // the count began anew

    // every kind of crash counts, a power cut and the reset pin do not
    for (esp_reset_reason_t why : {ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_CPU_LOCKUP, ESP_RST_PANIC}) {
        boot(ESP_RST_POWERON);
        for (int i = 0; i < 3; ++i) boot(why);
        CHECK(!g_online);
    }
    for (esp_reset_reason_t why : {ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_BROWNOUT, ESP_RST_USB}) {
        boot(ESP_RST_POWERON);
        for (int i = 0; i < 9; ++i) boot(why);
        CHECK(g_online);
    }
    // crashes far apart are none in a row
    for (int i = 0; i < 9; ++i) {
        CHECK(!run(601));
        crash(1);
        CHECK(g_online);
    }

    // a factory reset ends it: the next start opens the setup Wi-Fi
    boot(ESP_RST_POWERON);
    crash(3);
    CHECK(!g_online);
    try {
        g_run.button.on_factory_reset();
        CHECK(false);
    } catch (const Restart&) {
    }
    CHECK(called("factory_reset"));
    boot(ESP_RST_SW);
    CHECK(g_online && called("setup_ap"));
    g_board.setup_done = true;
    boot(ESP_RST_POWERON);
}

static void test_no_network() {
    // the network does not start at all: the device goes on without it, and the button tries it again
    g_board.net = ESP_ERR_NO_MEM;
    g_board.loop = ESP_ERR_INVALID_STATE;  // net::init() got as far as the event loop
    boot(ESP_RST_POWERON);
    CHECK(!g_online && !g_server && !start::emergency() && logged("Network not available"));
    CHECK(called("event_loop") && called("timesync UTC0 ntp.example") && count("http") == 0);
    start::status_light(false, false);
    CHECK(!g_run.light[State::Critical] && g_run.light[State::Warning]);
    CHECK(!g_run.check());
    CHECK(!run(24 * 3600));
    g_run.button.on_setup_ap();
    CHECK(run(1) && called("work ended"));
    g_board.net = g_board.loop = ESP_OK;

    // the same without the web server
    g_board.http = ESP_FAIL;
    boot(ESP_RST_SW);
    CHECK(g_online && !g_server && logged("Web server not available") && count("api auth") == 0);
    CHECK(called("mqtt") && count("live values") == 0);  // Home Assistant does not need the web server
    CHECK(!start::reachable() && !g_run.check());
    CHECK(!run(3600));
    g_run.button.on_setup_ap();
    CHECK(run(1));
    g_board.http = ESP_OK;
}

static void test_button_and_update() {
    boot(ESP_RST_POWERON);
    // with the web server the button opens the setup Wi-Fi, without a restart
    g_run.button.on_setup_ap();
    CHECK(called("setup_ap 30 min") && !run(60));

    // a new firmware counts when the device works and is reachable, over the network or the setup Wi-Fi
    CHECK(g_run.check());
    g_works = false;
    CHECK(!g_run.check());
    g_works = true;
    g_run.net.active = lgal::net::Iface::None;
    CHECK(g_run.check());
    g_run.net.ap_active = false;
    CHECK(!g_run.check());
    g_run.net.active = lgal::net::Iface::Wlan;
    CHECK(g_run.check());
    start::confirm_update();  // a device without a check of its own
    CHECK(g_run.check());
    g_run.net.active = lgal::net::Iface::None;
    CHECK(!g_run.check());
}

static void test_light() {
    boot(ESP_RST_POWERON);
    auto shown = [](bool critical, bool warning) {
        start::status_light(critical, warning);
        std::string s;
        for (const auto& [state, name] : {std::pair{State::Critical, "critical "}, {State::Warning, "warning "},
                                          {State::SetupAp, "ap "}, {State::IdleLan, "lan "}, {State::IdleWlan, "wlan "}})
            if (g_run.light[state]) s += name;
        return s;
    };
    CHECK(shown(false, false) == "lan ");
    CHECK(shown(true, false) == "critical lan ");
    CHECK(shown(false, true) == "warning lan ");
    g_run.net.active = lgal::net::Iface::Wlan;
    CHECK(shown(false, false) == "wlan ");
    g_run.net.active = lgal::net::Iface::None;
    CHECK(shown(false, false) == "warning " && g_run.reported.empty());  // not reachable: only the light says so
    g_run.net.ap_active = true;
    CHECK(shown(false, false) == "ap ");
    // Home Assistant gets what the device has to report
    start::status_light(false, true, {"supply_low", "rtc_fault"});
    CHECK(g_run.light[State::Warning] && g_run.reported == "warning supply_low rtc_fault");
    start::status_light(true, true, {"probe_fault"});
    CHECK(g_run.light[State::Critical] && g_run.reported == "critical probe_fault");

    // dimmed at night, once the time is known
    g_run.night = {true, 22 * 60, 7 * 60, 5};
    CHECK((start::status_light(false, false), g_run.idle) == 100);
    g_run.time.valid = true;
    g_run.time.utc = 1798585200;  // 2026-12-29T23:00:00Z
    CHECK((start::status_light(false, false), g_run.idle) == 5);
    g_run.time.utc += 9 * 3600;
    CHECK((start::status_light(false, false), g_run.idle) == 100);
}

int main() {
    setenv("TZ", "UTC0", 1);
    tzset();
    test_normal();
    test_supply();
    test_missing_parts();
    test_setup();
    test_emergency();
    test_no_network();
    test_button_and_update();
    test_light();
    std::printf("Common start: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
