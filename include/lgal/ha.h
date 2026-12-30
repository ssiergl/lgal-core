// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Home Assistant over MQTT: the device announces itself with its entities (MQTT discovery) and sends its
// states. Needs a broker in the settings (lgal/mqtt.h); without the discovery the topics are there all the
// same, for whatever else listens.
//
// Topics below the base topic <b> that every device has, retained:
//   <b>/status      online | offline, the last will of the connection (lgal/mqtt.h)
//   <b>/state       {"critical","warning","conditions":["…"],"supply_v"?}: what the device has to report
//                   (set_alarms) and the supply voltage of a board that measures it
//   <b>/update      {"installed_version","latest_version","release_url"?,"in_progress","update_percentage"}
//   <b>/update/set  "install": installs the newer release of the update source
// Commands (…/set) only count when the admin allows control over MQTT, and only while the device is
// connected: one that the broker keeps (retained) would come again after every connect.
//
// The entities of these topics are alarm, warning, supply voltage and the update of the firmware. A device
// adds its own entities, topics and commands with Device.

#include <string>
#include <string_view>
#include <vector>

#include "lgal/ha_core.h"

namespace lgal::ha {

// What a device adds; what it has not got stays empty
struct Device {
    // "LGAL Doser": who sends the messages, and with the short id the name of a device that the user has not
    // given one
    const char* product;
    // Its entities. Called again and again, so names and settings that change show up on their own
    void (*entities)(Entities& e) = nullptr;
    // Its topics, every 2 s and after notify(): t.put() for each, it only sends what is due. true = there is
    // more to send, call again right away. May take its time, it has a task of its own with 8 KB stack
    bool (*topics)(Topics& t) = nullptr;
    // Topics of its commands below the base topic, "+" stands for one level: "pump/+/dose/set"
    std::vector<std::string> commands = {};
    // A command arrived, topic without the base topic. false = not valid, it is only logged. Runs in the MQTT
    // task: be quick, and no calls of lgal/mqtt.h
    bool (*command)(std::string_view topic, std::string_view payload) = nullptr;
};

// Before mqtt::init(), whose handlers it sets
void init(const Device& device);

// What the device has to report, conditions: the codes of what it is. Any task
void set_alarms(bool critical, bool warning, const std::vector<std::string>& conditions = {});

// Something has changed: send it now instead of within 2 s. Any task
void notify();

}  // namespace lgal::ha
