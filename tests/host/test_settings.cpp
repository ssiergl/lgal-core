// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for the settings of a device (lgal/settings.h): what a factory reset leaves. The flash is simulated.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/task.h"
#include "lgal/ota.h"
#include "lgal/settings.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace settings = lgal::settings;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

// ---------------------------------------------------------------- the device around the settings

struct Restart {};  // esp_restart()

static struct Flash {
    std::map<std::string, std::map<std::string, std::string>> nvs;  // namespace, key, value
    bool ready = false, broken = false;                             // NVS can be used, cannot be started
    std::string opened;                                             // namespace
} g_flash;
static std::string g_log;  // what has happened, one word each

esp_err_t nvs_flash_init() { return g_flash.broken ? ESP_FAIL : (g_flash.ready = true, ESP_OK); }
esp_err_t nvs_flash_deinit() { return g_flash.ready = false, ESP_OK; }
esp_err_t nvs_flash_erase() {
    CHECK(!g_flash.ready);
    g_log += "nvs ";
    g_flash.nvs.clear();
    return ESP_OK;
}
esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* out) {
    if (!g_flash.ready || (mode == NVS_READONLY && !g_flash.nvs.count(ns))) return ESP_FAIL;
    g_flash.opened = ns;
    *out = 1;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t, const char* key, void* out, size_t* len) {
    const auto& values = g_flash.nvs[g_flash.opened];
    const auto it = values.find(key);
    if (it == values.end() || it->second.size() > *len) return ESP_FAIL;
    std::memcpy(out, it->second.data(), *len = it->second.size());
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t, const char* key, const void* value, size_t len) {
    g_flash.nvs[g_flash.opened][key] = std::string(static_cast<const char*>(value), len);
    return ESP_OK;
}
esp_err_t nvs_get_u8(nvs_handle_t h, const char* key, uint8_t* out) {
    size_t len = sizeof(*out);
    return nvs_get_blob(h, key, out, &len);
}
esp_err_t nvs_set_u8(nvs_handle_t h, const char* key, uint8_t value) { return nvs_set_blob(h, key, &value, sizeof(value)); }
esp_err_t nvs_get_str(nvs_handle_t h, const char* key, char* out, size_t* len) { return nvs_get_blob(h, key, out, len); }
esp_err_t nvs_set_str(nvs_handle_t h, const char* key, const char* value) { return nvs_set_blob(h, key, value, std::strlen(value) + 1); }
esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }
void nvs_close(nvs_handle_t) {}

static const esp_partition_t kStorage{0x1000}, kCoredump{0x2000};
const esp_partition_t* esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t subtype, const char* label) {
    if (label) return std::strcmp(label, "storage") ? nullptr : &kStorage;
    return subtype == ESP_PARTITION_SUBTYPE_DATA_COREDUMP ? &kCoredump : nullptr;
}
esp_err_t esp_partition_erase_range(const esp_partition_t* p, size_t offset, size_t size) {
    CHECK(offset == 0 && size == p->size);
    g_log += p == &kStorage ? "storage " : "coredump ";
    return ESP_OK;
}

void log_host(char, const char*, const char*) {}
void vTaskDelay(TickType_t) {}
void esp_restart() {
    g_log += "restart";
    throw Restart{};
}
void lgal::ota::keep_pending_on_restart() { g_log += "keep_pending "; }

// ---------------------------------------------------------------- tests

static std::string reset() {
    g_log.clear();
    CHECK(settings::init() == ESP_OK);
    CHECK(settings::set_setup_completed(true) == ESP_OK && settings::set_language("de") == ESP_OK);
    CHECK(settings::setup_completed() && g_flash.nvs["lgal"].size() == 2);
    try {
        settings::factory_reset();
    } catch (const Restart&) {
    }
    CHECK(settings::resetting() && !g_flash.ready);
    return g_log;
}

static void test_factory_reset() {
    CHECK(!settings::resetting());
    CHECK(reset() == "keep_pending nvs storage coredump restart");
    CHECK(g_flash.nvs.empty());

    settings::set_factory_reset_hook(
        [] {
            g_log += "prepare ";
            CHECK(settings::resetting() && settings::setup_completed());  // nothing is erased yet
        },
        [] {
            g_log += "keep ";
            CHECK(g_flash.nvs.empty());
            nvs_handle_t h;
            CHECK(nvs_open("device", NVS_READWRITE, &h) == ESP_OK && nvs_set_u8(h, "kept", 1) == ESP_OK);
        });
    CHECK(reset() == "prepare keep_pending nvs keep storage coredump restart");
    CHECK(g_flash.nvs.size() == 1 && g_flash.nvs["device"].size() == 1);

    settings::set_factory_reset_hook(nullptr, [] { g_flash.broken = false; });  // not called
    CHECK(settings::init() == ESP_OK);
    g_flash.broken = true;
    try {
        settings::factory_reset();
    } catch (const Restart&) {
    }
    CHECK(g_flash.broken && g_flash.nvs.empty());
}

int main() {
    test_factory_reset();
    std::printf("Settings: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
