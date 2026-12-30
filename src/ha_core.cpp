// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/ha_core.h"

#include <cstdio>

#include "lgal/civil_time.h"
#include "lgal/ws_core.h"

namespace lgal::ha {

namespace {
// Names of the entities that every device has
struct Names {
    const char *critical, *warning, *supply, *firmware;
};
constexpr Names kEn = {"Alarm", "Warning", "Supply voltage", "Firmware"};
constexpr Names kDe = {"Alarm", "Warnung", "Versorgungsspannung", "Firmware"};
}  // namespace

Json* Entities::add(const std::string& key, const char* platform, bool exists) {
    const std::string id = info_.id + "_" + key;
    j_.obj(id.c_str()).kv("platform", platform);
    if (exists) {
        j_.kv("unique_id", id);
        return &j_;
    }
    j_.end();
    return nullptr;
}

std::string discovery_topic(const std::string& prefix, const std::string& id) {
    return prefix + "/device/" + id + "/config";
}

void write_discovery(Json& j, const Info& info, void (*device)(Entities&)) {
    j.obj();
    j.obj("device").arr("identifiers").v(info.id.c_str()).end();
    j.kv("name", info.name).kv("manufacturer", "LG Aquatic Life").kv("model", info.model);
    j.kv("sw_version", info.firmware).kv("configuration_url", info.url).end();
    j.obj("origin").kv("name", info.product).kv("sw_version", info.firmware).end();
    j.kv("availability_topic", info.base + "/status");
    j.obj("components");
    Entities e(j, info);
    if (device) device(e);

    const Names& n = info.german ? kDe : kEn;
    const std::string state = e.topic("state"), update = e.topic("update");
    e.add("critical", "binary_sensor");
    j.kv("name", n.critical).kv("device_class", "problem").kv("state_topic", state);
    j.kv("value_template", "{{ 'ON' if value_json.critical else 'OFF' }}").kv("json_attributes_topic", state);
    j.kv("json_attributes_template", "{{ {'conditions': value_json.conditions} | tojson }}").end();
    e.add("warning", "binary_sensor");
    j.kv("name", n.warning).kv("device_class", "problem").kv("state_topic", state);
    j.kv("value_template", "{{ 'ON' if value_json.warning else 'OFF' }}").end();
    if (info.supply) {
        e.add("supply", "sensor");
        j.kv("name", n.supply).kv("device_class", "voltage").kv("state_class", "measurement");
        j.kv("unit_of_measurement", "V").kv("suggested_display_precision", 1).kv("entity_category", "diagnostic");
        j.kv("state_topic", state).kv("value_template", "{{ value_json.supply_v }}").end();
    }
    if (e.add("firmware", "update", info.updates)) {
        j.kv("name", n.firmware).kv("device_class", "firmware").kv("entity_category", "config");
        j.kv("state_topic", update);
        // installs what the update source has, never an address from a message
        if (info.control) j.kv("command_topic", update + "/set").kv("payload_install", "install");
        j.end();
    }
    j.end().end();
}

void write_state(Json& j, const State& s) {
    j.obj().kv("critical", s.critical).kv("warning", s.warning).arr("conditions");
    for (const auto& c : s.conditions) j.v(c.c_str());
    j.end();
    if (s.supply_v >= 0.0f) j.kv("supply_v", static_cast<double>(s.supply_v), 1);
    j.end();
}

void write_update(Json& j, const Update& u) {
    j.obj().kv("installed_version", u.installed);
    j.kv("latest_version", u.available && !u.latest.empty() ? u.latest : u.installed);
    if (!u.notes.empty()) j.kv("release_url", u.notes);
    j.kv("in_progress", u.in_progress);
    if (u.in_progress && u.percent >= 0) j.kv("update_percentage", u.percent);
    else j.null("update_percentage");
    j.end();
}

std::string iso_utc(int64_t utc) {
    const civil::DateTime t = civil::from_unix(utc);
    char b[32];
    std::snprintf(b, sizeof(b), "%04u-%02u-%02uT%02u:%02u:%02u+00:00", unsigned(t.year) % 10000u,
                  unsigned(t.month) % 100u, unsigned(t.day) % 100u, unsigned(t.hour) % 100u, unsigned(t.minute) % 100u,
                  unsigned(t.second) % 100u);
    return b;
}

std::string_view below(std::string_view base, std::string_view topic) {
    if (base.empty() || topic.size() <= base.size() || topic.substr(0, base.size()) != base || topic[base.size()] != '/')
        return {};
    return topic.substr(base.size() + 1);
}

void Topics::begin(const std::string& base, int64_t now_ms, bool all) {
    base_ = base;
    all_ = all;
    refresh_ = all || now_ms - refreshed_ms_ >= kRefreshMs;
    if (refresh_) refreshed_ms_ = now_ms;
    if (all) sent_.clear();
}

void Topics::send(const std::string& topic, const std::string& payload, bool again) {
    const Sent now{payload.size(), ws::fnv1a(payload.data(), payload.size())};
    const auto last = sent_.find(topic);
    if (!again && last != sent_.end() && last->second == now) return;
    if (send_(topic, payload)) sent_[topic] = now;
    else sent_.erase(topic);  // the next round tries again
}

}  // namespace lgal::ha
