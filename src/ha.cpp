// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/ha.h"

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <mutex>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lgal/device.h"
#include "lgal/mqtt.h"
#include "lgal/ota.h"
#include "lgal/settings.h"
#include "lgal/supply.h"

namespace lgal::ha {

namespace {
constexpr const char* TAG = "ha";
constexpr int kPollMs = 2000;
constexpr int kMoreMs = 250;               // the device has more to send
constexpr int64_t kDiscoveryMs = 30000;    // the discovery message is looked at for changes
constexpr float kSupplyStepV = 0.2f;       // the supply voltage is sent again from this change on

Device s_device{};
TaskHandle_t s_task = nullptr;
std::atomic<bool> s_all{false};  // everything is due, after a connect or a start of Home Assistant
std::mutex s_alarms_mx;
State s_alarms;  // without the supply voltage

// MQTT task only
bool s_control = false;
std::string s_base;
std::string s_ha_status;  // "<prefix>/status", where Home Assistant says that it has started

// publishing task only
Topics s_topics([](const std::string& topic, const std::string& payload) {
    return mqtt::publish(topic, payload.data(), int(payload.size()), true);
});
int64_t s_discovery_ms = 0;
float s_supply_v = -1.0f;

void send_all() {
    s_all = true;
    notify();
}

// --- MQTT task ---------------------------------------------------------------

void on_connect(mqtt::Session& s) {
    const mqttcfg::Config& c = s.settings();
    s_control = c.control;
    s_base = s.base();
    s_ha_status = std::string(c.discovery_prefix) + "/status";
    if (c.discovery) s.subscribe(s_ha_status);
    if (c.control) {
        s.subscribe(s_base + "/update/set");
        for (const auto& topic : s_device.commands) s.subscribe(s_base + "/" + topic);
    }
    send_all();
}

// Only the newer release of the update source; the task of the update reports on "<base>/ota/state"
void install_update() {
    std::string reason;
    const char* e = ota::start_release_install("mqtt", &reason);
    if (e) ESP_LOGW(TAG, "Firmware update rejected (%s)", std::strcmp(e, "guard") ? e : reason.c_str());
    else ESP_LOGW(TAG, "Firmware update started (MQTT)");
}

bool run_command(std::string_view topic, std::string_view payload) {
    if (topic == "update/set") {
        if (payload != "install") return false;
        install_update();
        return true;
    }
    return !topic.empty() && s_device.command && s_device.command(topic, payload);
}

void on_data(const char* topic, int topic_len, const char* data, int data_len, bool retained) {
    const std::string_view from(topic, size_t(topic_len)), payload(data, size_t(data_len));
    if (from == s_ha_status) {
        if (payload == "online") send_all();
        return;
    }
    if (s_control && !retained && run_command(below(s_base, from), payload)) notify();  // its effect
    else ESP_LOGW(TAG, "Ignored %smessage on %.*s", retained ? "retained " : "", topic_len, topic);
}

// --- publishing task ---------------------------------------------------------

Info info(const mqttcfg::Config& c) {
    Info i;
    i.id = device::default_hostname();
    for (char& ch : i.id)
        if (ch == '-') ch = '_';
    i.name = device::name();
    if (i.name.empty()) {
        i.name = device::with_kind(s_device.product) + " ";
        for (const char ch : device::short_id()) i.name += static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    i.product = s_device.product;
    i.model = device::with_kind(LGAL_BOARD_MODEL);
    i.firmware = ota::running_version();
    i.url = "http://" + device::hostname() + ".local/";
    i.base = mqtt::base_topic();
    i.german = std::strcmp(settings::language(), "de") == 0;
    i.control = c.control;
    i.updates = !ota::settings().source.empty();
    i.supply = supply::present();
    return i;
}

void put_discovery() {
    mqttcfg::Config c = mqtt::config();
    std::memset(c.password, 0, sizeof(c.password));
    const Info i = info(c);
    const std::string topic = discovery_topic(c.discovery_prefix, i.id);
    if (!c.discovery) {  // switched off: Home Assistant removes the device
        if (s_topics.all()) s_topics.discovery(topic, "");
        return;
    }
    Json j;
    write_discovery(j, i, s_device.entities);
    s_topics.discovery(topic, j.str());
}

State state() {
    State s;
    {
        std::lock_guard<std::mutex> l(s_alarms_mx);
        s = s_alarms;
    }
    if (supply::present()) {
        const float v = static_cast<float>(supply::millivolts()) / 1000.0f;
        if (std::fabs(v - s_supply_v) >= kSupplyStepV) s_supply_v = v;
        s.supply_v = s_supply_v;
    }
    return s;
}

Update update() {
    const ota::ReleaseInfo r = ota::release_info();
    const ota::Status st = ota::status();
    Update u;
    u.installed = ota::running_version();
    u.latest = r.latest;
    u.available = r.available;
    u.notes = r.notes;
    u.in_progress = ota::in_progress();
    if (st.state == ota::State::Running && st.total > 0)
        u.percent = static_cast<int>(uint64_t(st.received) * 100 / uint32_t(st.total));
    return u;
}

// Sends what is due; true = the device has more
bool send_due(int64_t now_ms) {
    if (!mqtt::connected()) return false;
    const bool all = s_all.exchange(false);
    s_topics.begin(mqtt::base_topic(), now_ms, all);
    if (all || now_ms - s_discovery_ms >= kDiscoveryMs) {
        s_discovery_ms = now_ms;
        put_discovery();
    }
    Json js, ju;
    write_state(js, state());
    s_topics.put("state", js.str());
    write_update(ju, update());
    s_topics.put("update", ju.str());
    return s_device.topics && s_device.topics(s_topics);
}

void task(void*) {
    bool more = false;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(more ? kMoreMs : kPollMs));
        more = send_due(esp_timer_get_time() / 1000);
    }
}
}  // namespace

void init(const Device& device) {
    if (s_task) return;
    s_device = device;
    mqtt::set_handlers(on_connect, on_data);
    if (xTaskCreate(task, "ha", 8192, nullptr, 3, &s_task) != pdPASS) ESP_LOGE(TAG, "Task not started");
}

void set_alarms(bool critical, bool warning, const std::vector<std::string>& conditions) {
    {
        std::lock_guard<std::mutex> l(s_alarms_mx);
        if (s_alarms.critical == critical && s_alarms.warning == warning && s_alarms.conditions == conditions) return;
        s_alarms.critical = critical;
        s_alarms.warning = warning;
        s_alarms.conditions = conditions;
    }
    notify();
}

void notify() {
    if (s_task) xTaskNotifyGive(s_task);
}

}  // namespace lgal::ha
