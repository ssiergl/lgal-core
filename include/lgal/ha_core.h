// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Home Assistant over MQTT: the messages and when they are due, without ESP-IDF calls (host tests:
// tests/host/test_ha.cpp). What it is for and what a device adds: lgal/ha.h.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "lgal/json.h"

namespace lgal::ha {

// The device in the discovery message
struct Info {
    std::string id;        // "lgal_doser_eeff": Home Assistant knows the device and its entities by it
    std::string name;      // its name there
    std::string product;   // "LGAL Doser"
    std::string model;     // "LGAL Doser 5"
    std::string firmware;  // version
    std::string url;       // of the web UI
    std::string base;      // base topic
    bool german = false;   // names of the entities in German, otherwise in English
    bool control = false;  // it takes commands
    bool updates = false;  // it has an update source
    bool supply = false;   // it measures its supply
};

// The entities in the discovery message
class Entities {
public:
    Entities(Json& j, const Info& info) : j_(j), info_(info) {}
    const Info& info() const { return info_; }
    std::string topic(const char* suffix) const { return info_.base + "/" + suffix; }

    // Opens the entity with this key: "ph", "p1_total". The key stays for ever, Home Assistant would take
    // another one for a new entity. The caller adds name, topics and so on and closes it with end().
    // exists = false makes Home Assistant remove an entity that the device has no longer, or not with its
    // settings; it is closed then, the return value nullptr
    Json* add(const std::string& key, const char* platform, bool exists = true);

private:
    Json& j_;
    const Info& info_;
};

std::string discovery_topic(const std::string& prefix, const std::string& id);
// device: adds the entities of the device to those that every device has, nullptr = none
void write_discovery(Json& j, const Info& info, void (*device)(Entities&));

// <base>/state
struct State {
    bool critical = false;
    bool warning = false;
    std::vector<std::string> conditions;  // why, the codes of the device: "supply_low"
    float supply_v = -1.0f;               // supply voltage, below 0 = not measured, left out
};
void write_state(Json& j, const State& s);

// <base>/update. Home Assistant offers what differs from the installed version, so a version that is not
// newer is never named
struct Update {
    std::string installed;
    std::string latest;      // of the update source, "" = not known
    bool available = false;  // it is newer
    std::string notes;       // its release page, "" = none
    bool in_progress = false;
    int percent = -1;        // below 0 = not known
};
void write_update(Json& j, const Update& u);

// Time the way Home Assistant wants it: "2026-11-07T07:00:00+00:00"
std::string iso_utc(int64_t utc);

// Topic of a message without the base topic and its "/", "" when it does not lie below it
std::string_view below(std::string_view base, std::string_view topic);

// The retained topics of the device. They are sent when their content changes, and every 5 minutes. After a
// connect, and when Home Assistant has started again, all of them are.
class Topics {
public:
    using Send = std::function<bool(const std::string& topic, const std::string& payload)>;
    static constexpr int64_t kRefreshMs = 5 * 60 * 1000;

    explicit Topics(Send send) : send_(std::move(send)) {}
    // A round begins. now_ms: any clock that only goes forward
    void begin(const std::string& base, int64_t now_ms, bool all);
    // First round after a connect (or a start of Home Assistant): everything is sent
    bool all() const { return all_; }
    // What stands in <base>/<suffix> now, "" = nothing: the broker forgets the topic
    void put(const std::string& suffix, const std::string& payload) { send(base_ + "/" + suffix, payload, refresh_); }
    // The discovery message lies outside of the base topic and is not sent every 5 minutes
    void discovery(const std::string& topic, const std::string& payload) { send(topic, payload, all_); }

private:
    struct Sent {
        size_t size;
        uint32_t hash;
        bool operator==(const Sent&) const = default;
    };
    void send(const std::string& topic, const std::string& payload, bool again);

    Send send_;
    std::map<std::string, Sent> sent_;  // by topic
    std::string base_;
    int64_t refreshed_ms_ = 0;
    bool all_ = false, refresh_ = false;
};

}  // namespace lgal::ha
