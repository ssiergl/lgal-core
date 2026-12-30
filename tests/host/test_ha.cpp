// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for Home Assistant over MQTT (lgal/ha.h): the messages, when they are sent and which commands
// count. The module itself is part of this file, so that the test can run the rounds of its task; the
// broker, the update and the other modules around it are fakes.
#include "sdkconfig.h"  // the name of the board

#include "../../src/ha.cpp"

#include <array>
#include <cstdio>
#include <map>

#include "lgal/json_reader.h"

using namespace lgal;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

// ---------------------------------------------------------------- broker and device

struct Message {
    std::string topic, payload;
};

static struct World {
    // MQTT
    mqttcfg::Config cfg;
    std::string base = "lg-aquatic-life/test/lgal-test-eeff";
    bool connected = false, broker_answers = true;
    std::map<std::string, std::string> retained;
    std::vector<Message> sent;
    std::vector<std::string> subscribed;
    mqtt::ConnectHandler on_connect = nullptr;
    mqtt::DataHandler on_data = nullptr;
    // the device
    std::string name, kind;
    const char* language = "en";
    ota::Settings update_source;
    ota::ReleaseInfo release;
    ota::Status update;
    bool updating = false;
    const char* install_error = nullptr;
    int installs = 0;
    bool sense = false;
    uint32_t mv = 24000;
    int64_t ms = 1000;
    int wakes = 0;
    std::string log;
} w;

int64_t esp_timer_get_time() { return w.ms * 1000; }
void log_host(char level, const char*, const char* text) { w.log += std::string(1, level) + " " + text + "\n"; }
int xTaskCreate(void (*)(void*), const char*, uint32_t, void*, unsigned, TaskHandle_t* task) {
    static int handle;
    *task = reinterpret_cast<TaskHandle_t>(&handle);
    return pdPASS;
}
uint32_t ulTaskNotifyTake(int, TickType_t) { return 0; }
int xTaskNotifyGive(TaskHandle_t) { return ++w.wakes; }

namespace lgal {
namespace device {
const std::string& default_hostname() {
    static std::string s;
    return s = w.kind.empty() ? "lgal-test-eeff" : "lgal-test-" + w.kind + "-eeff";
}
const std::string& short_id() {
    static const std::string s = "eeff";
    return s;
}
std::string hostname() { return w.name.empty() ? default_hostname() : "reef"; }
std::string name() { return w.name; }
std::string with_kind(const char* name) { return w.kind.empty() ? name : name + (" " + w.kind); }
}  // namespace device
namespace mqtt {
void set_handlers(ConnectHandler on_connect, DataHandler on_data) {
    w.on_connect = on_connect;
    w.on_data = on_data;
}
mqttcfg::Config config() { return w.cfg; }
std::string base_topic() { return w.base; }
bool connected() { return w.connected; }
bool publish(const std::string& topic, const char* payload, int len, bool retain, int) {
    if (!w.connected || !w.broker_answers) return false;
    CHECK(retain);
    w.sent.push_back({topic, std::string(payload, size_t(len))});
    if (len) w.retained[topic] = w.sent.back().payload;
    else w.retained.erase(topic);
    return true;
}
Session::Session(void* client) : client_(client) {}
bool Session::subscribe(const std::string& topic, int) { return w.subscribed.push_back(topic), true; }
const std::string& Session::base() const { return w.base; }
const mqttcfg::Config& Session::settings() const { return w.cfg; }
}  // namespace mqtt
namespace ota {
Settings settings() { return w.update_source; }
ReleaseInfo release_info() { return w.release; }
const char* running_version() { return "1.2.3"; }
Status status() { return w.update; }
bool in_progress() { return w.updating; }
const char* start_release_install(const char* source, std::string* reason) {
    CHECK(std::strcmp(source, "mqtt") == 0);
    ++w.installs;
    if (w.install_error && std::strcmp(w.install_error, "guard") == 0) *reason = "pump_running";
    return w.install_error;
}
}  // namespace ota
namespace settings {
const char* language() { return w.language; }
}  // namespace settings
namespace supply {
bool present() { return w.sense; }
uint32_t millivolts() { return w.mv; }
}  // namespace supply
}  // namespace lgal

static const std::string kBase = "lg-aquatic-life/test/lgal-test-eeff";
static const std::string kDiscovery = "homeassistant/device/lgal_test_eeff/config";

// The device adds a pump: an entity, a topic, a command
static int g_ml = 5;
static bool g_fitted = true, g_more = false;
static std::vector<Message> g_commands;
static void entities(ha::Entities& e) {
    if (Json* j = e.add("total", "sensor", g_fitted))
        j->kv("name", e.info().german ? "Gesamt" : "Total").kv("state_topic", e.topic("pump/state")).end();
}
static bool topics(ha::Topics& t) {
    t.put("pump/state", g_fitted ? "{\"ml\":" + std::to_string(g_ml) + "}" : "");
    return g_more;
}
static bool command(std::string_view topic, std::string_view payload) {
    if (topic != "pump/dose/set" || payload.empty()) return false;
    g_commands.push_back({std::string(topic), std::string(payload)});
    return true;
}

static void connect() {
    w.connected = true;
    w.subscribed.clear();
    mqtt::Session s(nullptr);
    w.on_connect(s);
}
// The rounds of the task for that long -> topics of what was sent, those below the base topic without it
static std::string sent(int64_t ms = 0) {
    w.sent.clear();
    for (const int64_t end = w.ms + ms;; w.ms += 2000) {
        ha::send_due(w.ms);
        if (w.ms >= end) break;
    }
    std::string all;
    for (const Message& m : w.sent)
        all += m.topic == kDiscovery ? "discovery " : m.topic.starts_with(kBase + "/") ? m.topic.substr(kBase.size() + 1) + " " : m.topic + " ";
    return all;
}
static void message(const std::string& topic, const char* payload, bool retained = false) {
    const std::string more = topic + "x", text = std::string(payload) + "x";  // neither is terminated
    w.on_data(more.data(), int(topic.size()), text.data(), int(std::strlen(payload)), retained);
}
static bool logged(const char* text) {
    const bool there = w.log.find(text) != std::string::npos;
    w.log.clear();
    return there;
}

struct Doc {
    explicit Doc(std::string t) : text(std::move(t)) {
        if (!r.parse(text.data(), text.size(), tok.data(), int(tok.size()))) std::printf("  no JSON: %s\n", text.c_str());
    }
    JsonValue operator[](const char* key) const { return r.root()[key]; }
    std::string text;
    JsonReader r;
    std::vector<JsonToken> tok = std::vector<JsonToken>(1024);
};
static std::string str(const JsonValue& v) {
    char b[256] = "";
    return v.valid() && v.type() == JsonType::String && v.get(b, sizeof(b)) ? b : "<none>";
}

// ---------------------------------------------------------------- tests

static void test_connect() {
    connect();
    CHECK(w.subscribed == std::vector<std::string>{"homeassistant/status"});
    CHECK(sent() == "discovery state update pump/state ");
    CHECK(w.retained[kBase + "/state"] == R"({"critical":false,"warning":false,"conditions":[]})");
    CHECK(w.retained[kBase + "/pump/state"] == R"({"ml":5})");
    CHECK(sent() == "" && sent(60000) == "");

    // with control the commands as well, without the discovery not the status of Home Assistant
    w.cfg.control = true;
    connect();
    CHECK((w.subscribed == std::vector<std::string>{"homeassistant/status", kBase + "/update/set", kBase + "/pump/+/set"}));
    w.cfg.control = w.cfg.discovery = false;
    connect();
    CHECK(w.subscribed.empty());
    CHECK(sent() == "discovery state update pump/state ");  // the device goes in Home Assistant, the topics stay
    CHECK(!w.retained.contains(kDiscovery) && w.retained.contains(kBase + "/state"));
    CHECK(sent(60000) == "");
    w.cfg.discovery = true;
    connect();
    CHECK(sent() == "discovery state update pump/state " && w.retained.contains(kDiscovery));
}

static void test_changes() {
    // what has changed goes out, with the next round
    g_ml = 6;
    CHECK(sent() == "pump/state " && w.retained[kBase + "/pump/state"] == R"({"ml":6})" && sent() == "");
    // the discovery message is looked at every 30 s
    w.name = "Reef";
    CHECK(sent(28000) == "" && sent(2000) == "discovery ");
    CHECK(str(Doc(w.retained[kDiscovery])["device"]["name"]) == "Reef");
    w.name.clear();
    CHECK(sent(30000) == "discovery ");
    // every 5 minutes the states again, not the long discovery message
    connect();
    sent();
    CHECK(sent(298000) == "" && sent(2000) == "state update pump/state " && sent(298000) == "");
    // Home Assistant has started again: everything
    const int wakes = w.wakes;
    message("homeassistant/status", "offline");
    CHECK(w.wakes == wakes && sent(2000) == "state update pump/state ");
    message("homeassistant/status", "online");
    CHECK(w.wakes == wakes + 1 && sent() == "discovery state update pump/state ");

    // a message that did not get out is sent with the next round, also when it has not changed since
    w.broker_answers = false;
    g_ml = 7;
    CHECK(sent(6000) == "");
    w.broker_answers = true;
    CHECK(sent() == "pump/state ");
    message("homeassistant/status", "online");
    w.broker_answers = false;
    sent();
    w.broker_answers = true;
    CHECK(sent(30000) == "state update pump/state discovery ");
    // without a connection nothing, after it everything
    w.connected = false;
    g_ml = 8;
    CHECK(sent(60000) == "");
    connect();
    CHECK(sent() == "discovery state update pump/state ");

    // another base topic: the client connects again, the topics move
    const std::string before = w.base;
    w.base = "tank";
    connect();
    CHECK(sent() == "discovery tank/state tank/update tank/pump/state ");
    CHECK(str(Doc(w.retained[kDiscovery])["availability_topic"]) == "tank/status");
    w.base = before;
    connect();
    sent();

    // a part that is gone: its topic is cleared, its entity removed in Home Assistant
    g_fitted = false;
    CHECK(sent(30000) == "pump/state discovery " && !w.retained.contains(kBase + "/pump/state"));
    const Doc doc(w.retained[kDiscovery]);
    const JsonValue total = doc["components"]["lgal_test_eeff_total"];
    CHECK(total.size() == 1 && str(total["platform"]) == "sensor");
    g_fitted = true;
    CHECK(sent(30000) == "pump/state discovery ");
    // the device has more to send
    CHECK(!ha::send_due(w.ms));
    g_more = true;
    CHECK(ha::send_due(w.ms));
    g_more = false;
}

static void test_discovery() {
    sent();
    {
        const Doc doc(w.retained[kDiscovery]);
        const JsonValue dev = doc["device"], c = doc["components"];
        CHECK(str(dev["identifiers"][0]) == "lgal_test_eeff" && dev["identifiers"].size() == 1);
        CHECK(str(dev["name"]) == "LGAL Tester EEFF" && str(dev["manufacturer"]) == "LG Aquatic Life");
        CHECK(str(dev["model"]) == "LGAL Test" && str(dev["sw_version"]) == "1.2.3");
        CHECK(str(dev["configuration_url"]) == "http://lgal-test-eeff.local/");
        CHECK(str(doc["origin"]["name"]) == "LGAL Tester" && str(doc["origin"]["sw_version"]) == "1.2.3");
        CHECK(str(doc["availability_topic"]) == kBase + "/status");
        // every entity has its key as unique id, and a name
        CHECK(c.size() == 4);
        for (int i = 0; i < c.size(); ++i) {
            const JsonValue v = c.value_at(i);
            if (v.size() > 1) CHECK(str(v["unique_id"]) == str(c.key_at(i)) && str(v["name"]) != "<none>");
        }
        const JsonValue total = c["lgal_test_eeff_total"], critical = c["lgal_test_eeff_critical"];
        CHECK(str(total["platform"]) == "sensor" && str(total["state_topic"]) == kBase + "/pump/state");
        CHECK(str(critical["platform"]) == "binary_sensor" && str(critical["device_class"]) == "problem");
        CHECK(str(critical["state_topic"]) == kBase + "/state" && str(critical["name"]) == "Alarm");
        CHECK(str(critical["value_template"]) == "{{ 'ON' if value_json.critical else 'OFF' }}");
        CHECK(str(critical["json_attributes_topic"]) == kBase + "/state");
        CHECK(str(critical["json_attributes_template"]) == "{{ {'conditions': value_json.conditions} | tojson }}");
        CHECK(str(c["lgal_test_eeff_warning"]["value_template"]) == "{{ 'ON' if value_json.warning else 'OFF' }}");
        // no update source: no such entity; no supply sense: it is not even mentioned
        CHECK(c["lgal_test_eeff_firmware"].size() == 1 && str(c["lgal_test_eeff_firmware"]["platform"]) == "update");
        CHECK(!c["lgal_test_eeff_supply"].valid());
    }
    // with an update source and a supply sense; installing only with control
    w.update_source.source = "https://example.invalid/manifest.json";
    w.sense = true;
    CHECK(sent(30000) == "state discovery ");  // the voltage
    {
        const Doc doc(w.retained[kDiscovery]);
        const JsonValue fw = doc["components"]["lgal_test_eeff_firmware"], v = doc["components"]["lgal_test_eeff_supply"];
        CHECK(str(fw["device_class"]) == "firmware" && str(fw["state_topic"]) == kBase + "/update");
        CHECK(str(fw["name"]) == "Firmware" && !fw["command_topic"].valid());
        CHECK(str(v["platform"]) == "sensor" && str(v["state_topic"]) == kBase + "/state" && str(v["unit_of_measurement"]) == "V");
        CHECK(str(v["value_template"]) == "{{ value_json.supply_v }}" && str(v["device_class"]) == "voltage");
        CHECK(str(v["entity_category"]) == "diagnostic" && str(v["name"]) == "Supply voltage");
    }
    w.cfg.control = true;
    connect();
    sent();
    {
        const Doc doc(w.retained[kDiscovery]);
        const JsonValue fw = doc["components"]["lgal_test_eeff_firmware"];
        CHECK(str(fw["command_topic"]) == kBase + "/update/set" && str(fw["payload_install"]) == "install");
    }
    // another language: new names for the same entities; German for now, the others get the English ones
    for (const auto& [language, warning, supply, total] :
         {std::array{"de", "Warnung", "Versorgungsspannung", "Gesamt"}, {"fr", "Warning", "Supply voltage", "Total"}}) {
        w.language = language;
        sent(30000);
        const Doc doc(w.retained[kDiscovery]);
        const JsonValue c = doc["components"];
        CHECK(str(c["lgal_test_eeff_warning"]["name"]) == warning && str(c["lgal_test_eeff_supply"]["name"]) == supply);
        CHECK(str(c["lgal_test_eeff_total"]["name"]) == total && str(c["lgal_test_eeff_critical"]["name"]) == "Alarm");
    }
    w.language = "en";
    // a kind of the device is another device; the name of the user counts everywhere, except for the ids
    w.kind = "ph";
    w.name = "Reef";
    connect();
    sent();
    {
        const Doc doc(w.retained["homeassistant/device/lgal_test_ph_eeff/config"]);
        CHECK(str(doc["device"]["model"]) == "LGAL Test ph" && str(doc["device"]["name"]) == "Reef");
        CHECK(str(doc["device"]["configuration_url"]) == "http://reef.local/");
        CHECK(doc["components"]["lgal_test_ph_eeff_critical"].size() > 1);
    }
    w.name.clear();
    connect();
    sent();
    CHECK(str(Doc(w.retained["homeassistant/device/lgal_test_ph_eeff/config"])["device"]["name"]) == "LGAL Tester ph EEFF");
    w.kind.clear();
    connect();
    sent();
}

static void test_states() {
    // what the device has to report wakes the task, but only when it is something else
    const int wakes = w.wakes;
    ha::set_alarms(false, false);
    CHECK(w.wakes == wakes);
    ha::set_alarms(false, true, {"supply_low", "probe \"1\""});
    ha::set_alarms(false, true, {"supply_low", "probe \"1\""});
    CHECK(w.wakes == wakes + 1 && sent() == "state ");
    CHECK(w.retained[kBase + "/state"] ==
          R"({"critical":false,"warning":true,"conditions":["supply_low","probe \"1\""],"supply_v":24.0})");
    ha::set_alarms(false, true, {"supply_low"});
    CHECK(w.wakes == wakes + 2 && sent() == "state ");
    ha::set_alarms(true, true, {"supply_low"});
    CHECK(w.wakes == wakes + 3 && sent() == "state ");
    ha::set_alarms(false, false);
    CHECK(sent() == "state ");

    // the supply voltage from 0.2 V on, also in small steps
    w.mv = 24190;
    CHECK(sent() == "");
    w.mv = 24210;
    CHECK(sent() == "state " && w.retained[kBase + "/state"].ends_with(R"("supply_v":24.2})"));
    w.mv = 24050;
    CHECK(sent() == "");
    w.mv = 0;
    CHECK(sent() == "state " && w.retained[kBase + "/state"].ends_with(R"("supply_v":0.0})"));
    w.mv = 24000;
    sent();

    // the update entity
    const auto update = [] { return sent() == "update " ? w.retained[kBase + "/update"] : "not sent"; };
    CHECK(w.retained[kBase + "/update"] ==
          R"({"installed_version":"1.2.3","latest_version":"1.2.3","in_progress":false,"update_percentage":null})");
    w.release.latest = "1.2.2";  // an older release is not offered
    CHECK(sent() == "");
    w.release.latest = "1.3.0";
    w.release.available = true;
    w.release.notes = "https://example.invalid/v1.3.0";
    CHECK(update() == R"({"installed_version":"1.2.3","latest_version":"1.3.0","release_url":"https://example.invalid/v1.3.0",)"
                      R"("in_progress":false,"update_percentage":null})");
    w.updating = true;
    CHECK(update().ends_with(R"("in_progress":true,"update_percentage":null})"));
    w.update.state = ota::State::Running;
    w.update.received = 420000;
    CHECK(sent() == "");  // the size is not known
    w.update.total = 1000000;
    CHECK(update().ends_with(R"("in_progress":true,"update_percentage":42})"));
    w.updating = false;
    CHECK(update().ends_with(R"("in_progress":false,"update_percentage":null})"));
    w.update = {};
    CHECK(sent() == "");

    CHECK(ha::iso_utc(0) == "1970-01-01T00:00:00+00:00" && ha::iso_utc(1794034800) == "2026-11-07T07:00:00+00:00");
}

static void test_commands() {
    w.log.clear();
    const int wakes = w.wakes;
    message(kBase + "/update/set", "install");
    CHECK(w.installs == 1 && w.wakes == wakes + 1 && logged("W Firmware update started (MQTT)"));
    w.install_error = "guard";
    message(kBase + "/update/set", "install");
    CHECK(w.installs == 2 && logged("W Firmware update rejected (pump_running)"));
    w.install_error = "no_source";
    message(kBase + "/update/set", "install");
    CHECK(w.installs == 3 && logged("W Firmware update rejected (no_source)"));
    message(kBase + "/pump/dose/set", "2.5");
    CHECK(g_commands.size() == 1 && g_commands[0].topic == "pump/dose/set" && g_commands[0].payload == "2.5");
    CHECK(w.wakes == wakes + 4 && !logged("Ignored"));

    // nothing but "install", never an address
    for (const char* payload : {"", "installx", "https://example.invalid/x.bin"}) {
        message(kBase + "/update/set", payload);
        CHECK(logged("W Ignored message on lg-aquatic-life/test/lgal-test-eeff/update/set\n"));
    }
    // what is not below the base topic, and what the device does not take
    for (const std::string& topic : {std::string("update/set"), std::string("/update/set"), "x" + kBase + "/update/set",
                                     kBase + "x/update/set", kBase + "xupdate/set", kBase + "/", kBase,
                                     kBase + "/x/update/set", kBase + "/pump/set"}) {
        message(topic, "install");
        CHECK(logged("Ignored message"));
    }
    message(kBase + "/pump/dose/set", "");
    CHECK(logged("Ignored message"));
    // one that the broker keeps would come again after every connect
    message(kBase + "/update/set", "install", true);
    CHECK(logged("Ignored retained message"));
    message(kBase + "/pump/dose/set", "2.5", true);
    CHECK(logged("Ignored retained message"));
    // without control none at all; the start of Home Assistant still counts
    w.cfg.control = false;
    connect();
    sent();
    message(kBase + "/update/set", "install");
    message(kBase + "/pump/dose/set", "2.5");
    CHECK(logged("Ignored message") && w.installs == 3 && g_commands.size() == 1);
    CHECK(w.wakes == wakes + 5);  // the connect
    message("homeassistant/status", "online", true);
    CHECK(w.wakes == wakes + 6 && sent().starts_with("discovery "));
}

// A device that adds nothing has the entities of every device, and takes no command but the update
static void test_nothing_added() {
    ha::s_device = {.product = "LGAL Tester"};
    w.cfg.control = true;
    connect();
    CHECK((w.subscribed == std::vector<std::string>{"homeassistant/status", kBase + "/update/set"}));
    CHECK(sent() == "discovery state update " && !ha::send_due(w.ms));
    CHECK(Doc(w.retained[kDiscovery])["components"].size() == 4);  // alarm, warning, supply, update
    message(kBase + "/pump/dose/set", "2.5");
    CHECK(logged("Ignored message"));
}

int main() {
    ha::notify();  // before the start nothing happens
    CHECK(w.wakes == 0);
    ha::init({.product = "LGAL Tester", .entities = entities, .topics = topics, .commands = {"pump/+/set"},
              .command = command});
    CHECK(sent(60000) == "");  // no broker
    test_connect();
    test_changes();
    test_discovery();
    test_states();
    test_commands();
    test_nothing_added();
    std::printf("Home Assistant: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
