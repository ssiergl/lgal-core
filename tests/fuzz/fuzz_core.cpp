// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Mutation fuzzer for the parsers of the core that see input from outside the device: the
// JSON reader, network and MQTT settings, topics of MQTT messages, Cookie/Authorization headers,
// the WebSocket Origin check, query parameters, names and host names, time zone rules, the OTA
// manifest from the update server, the board ID of an uploaded image and DNS packets in the setup
// access point (tests/fuzz/run.sh, engine in fuzz.h).
//
//   fuzz_core [rounds per target] [seed]
#include <cstring>
#include <string>
#include <strings.h>
#include <vector>

#include "fuzz.h"
#include "lgal/auth_core.h"
#include "lgal/device_name.h"
#include "lgal/dns_reply.h"
#include "lgal/ha_core.h"
#include "lgal/json.h"
#include "lgal/json_reader.h"
#include "lgal/mqtt_config.h"
#include "lgal/net_config.h"
#include "lgal/ota_image.h"
#include "lgal/ota_manifest.h"
#include "lgal/posix_tz.h"
#include "lgal/query.h"
#include "lgal/ws_core.h"

using namespace lgal::fuzz;

namespace {

// --- targets -----------------------------------------------------------------
// Touch every value with every getter (small buffers too)
void walk(const lgal::JsonValue& v, int depth) {
    if (depth > 40) std::abort();  // the reader promises kMaxDepth
    bool bv;
    int64_t iv;
    char small[4], big[256];
    v.get(&bv);
    v.get(&iv);
    v.get_decimal(1000, &iv);
    v.get_decimal(1, &iv);
    v.get(small, sizeof(small));
    v.get(big, sizeof(big));
    v.equals("x");
    (void)v["name"].valid();
    (void)v[0].valid();
    (void)v[-1].valid();
    (void)v[1 << 20].valid();
    const int n = v.size();
    if (n < 0) std::abort();
    for (int i = 0; i < n; ++i) {
        if (v.type() == lgal::JsonType::Object) {
            v.key_at(i).get(big, sizeof(big));
            walk(v.value_at(i), depth + 1);
        } else {
            walk(v[i], depth + 1);
        }
    }
    (void)v.key_at(n).valid();
    (void)v.value_at(-1).valid();
}

void t_json(const Bytes& b) {
    lgal::JsonReader doc;
    if (parse(b, &doc)) walk(doc.root(), 0);
    lgal::JsonReader few;
    if (parse(b, &few, 7)) walk(few.root(), 0);  // token limit hit mid-document
}

void t_config(const Bytes& b) {
    lgal::JsonReader doc;
    if (!parse(b, &doc)) return;
    const auto r = doc.root();
    lgal::netcfg::Config nc;
    lgal::netcfg::Error ne;
    if (lgal::netcfg::parse(r, &nc, &ne)) {
        lgal::Json j;
        lgal::netcfg::write(j.obj(), nc);
    }
    lgal::mqttcfg::Config mc;
    lgal::mqttcfg::Error me;
    if (lgal::mqttcfg::parse(r, true, &mc, &me)) {
        lgal::Json j;
        lgal::mqttcfg::write(j.obj(), mc);
    }
    lgal::mqttcfg::parse(r, false, &mc, &me);
}

void t_strings(const Bytes& b) {
    const std::string s = cstr(b);
    const char* c = s.c_str();
    char out[65];
    char tiny[2];
    lgal::auth::cookie_value(c, "lgal_session", out, sizeof(out));
    lgal::auth::cookie_value(c, "a", tiny, sizeof(tiny));
    lgal::auth::bearer_token(c, out, sizeof(out));
    lgal::auth::bearer_token(c, tiny, sizeof(tiny));
    lgal::auth::check_policy(c);
    lgal::ws::origin_allowed(c, "tank.local:8080");
    lgal::ws::origin_allowed("http://tank.local", c);
    lgal::ws::origin_allowed(c, c);
    lgal::devname::valid_name(c);
    lgal::devname::valid_host(c);
    const std::string slug = lgal::devname::slug(c);
    if (!slug.empty() && !lgal::devname::valid_host(slug.c_str())) std::abort();  // slug must be a valid host
    lgal::devname::effective(c, c, "lgal-test-abcdef");
    lgal::mqttcfg::valid_topic(c, 64);
    lgal::mqttcfg::valid_host(c);
    lgal::mqttcfg::looks_like_pem(c, unsigned(s.size()));
    for (const std::string& base : {std::string("aq/tank"), s.substr(0, s.size() / 2), s}) {
        const std::string rest(lgal::ha::below(base, s));
        if (!rest.empty() && base + "/" + rest != s) std::abort();  // only what is below the base topic
    }
    uint32_t ip;
    lgal::netcfg::parse_ipv4(c, &ip);
    lgal::ota::Version v;
    lgal::ota::parse_version(c, &v);
    lgal::ota::resolve_url("https://github.com/x/y/releases/latest/download/manifest.json", c);
    lgal::ota::resolve_url(c, "fw.bin");
    lgal::ota::resolve_url(c, c);
    lgal::query::decode(c, tiny, sizeof(tiny));
    if (lgal::query::decode(c, out, sizeof(out)) && std::strlen(out) > s.size()) std::abort();  // decoding only shortens
    int64_t n = 0;
    lgal::query::parse_int(c, &n);
    if (lgal::query::parse_decimal(c, 1000, &n) && (n > 9000000000000000 || n < -9000000000000000)) std::abort();
    lgal::query::describe_range(c, 1000, n, n, tiny, sizeof(tiny));
}

// A rule that is accepted can be evaluated at any time a clock may show
void t_tz(const Bytes& b) {
    lgal::tz::Zone z;
    if (!lgal::tz::parse(cstr(b).c_str(), &z)) return;
    for (const int64_t utc : {int64_t{0}, int64_t{1793968215}, int64_t{4102444799}}) {
        const int32_t off = lgal::tz::offset_at(z, utc);
        if (off < -93599 || off > 93599) std::abort();  // 24:59:59 at most, plus the hour of a DST zone without offset
        lgal::tz::to_utc(z, lgal::tz::to_local(z, utc));
    }
}

void t_manifest(const Bytes& b) {
    lgal::ota::Release r;
    const char* url = "https://example.invalid/releases/latest/download/manifest.json";
    for (const char* var : {"N8R8", "N16R8", "N32R8", ""}) {
        const char* e =
            lgal::ota::parse_manifest(reinterpret_cast<const char*>(b.data()), b.size(), "x1v1", var, url, &r);
        if (!e && strncasecmp(r.url.c_str(), "http://", 7) != 0 && strncasecmp(r.url.c_str(), "https://", 8) != 0)
            std::abort();  // an accepted release always has an absolute http(s) url (scheme case-insensitive)
    }
    // board descriptor of an uploaded image
    const std::string board = lgal::ota::image_board(b.data(), b.size());
    if (!board.empty() && !lgal::ota::valid_board_id(board.c_str())) std::abort();
}

void t_dns(const Bytes& b) {
    uint8_t out[lgal::dns::kMaxPacket];
    const size_t n = lgal::dns::answer(b.data(), b.size(), 0xC0A80401, out, sizeof(out));
    if (n > sizeof(out)) std::abort();
    uint8_t small[16];
    if (lgal::dns::answer(b.data(), b.size(), 0xC0A80401, small, sizeof(small)) > sizeof(small)) std::abort();
}

// --- seeds -------------------------------------------------------------------
std::vector<Bytes> json_seeds() {
    return {
        bytes(R"({"mode":"auto","lan":{"dhcp":false,"ip":"10.0.0.2","netmask":"255.0.0.0","gateway":"10.0.0.1",)"
              R"("dns":"1.1.1.1"},"wlan":{"dhcp":true},"ssid":"Reef","password":"test-wlan-pw"})"),
        bytes(R"({"enabled":true,"host":"broker.local","port":8883,"tls":"custom","username":"u",)"
              R"("password":"test-mqtt-pw","base_topic":"aq/tank","ha_discovery":true,"control":true,)"
              R"("ca":"-----BEGIN CERTIFICATE-----\nMIIBtest\n-----END CERTIFICATE-----\n"})"),
        bytes(R"({"name":"Riffbecken","language":"de","items":[{"id":1,"value":2.5,"on":true},{"id":2}]})"),
        bytes(R"([1,-2.5e3,"ä😀\n",null,true,false,{"a":{"b":[[]]}}])"),
    };
}

std::vector<Bytes> manifest_seeds() {
    return {bytes(R"({"name":"LGAL Test","version":"1.4.0","notes":"https://example.invalid/r/1.4.0",)"
                  R"("builds":[{"board":"x1v1","variant":"N16R8","url":"lgal_test-x1v1-N16R8.bin","size":1638400,)"
                  R"("sha256":"00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"},)"
                  R"({"board":"x1v1","variant":"N8R8","url":"https://example.invalid/fw-N8R8.bin",)"
                  R"("sha256":"ffeeddccbbaa99887766554433221100ffeeddccbbaa99887766554433221100"}]})")};
}

std::vector<Bytes> string_seeds() {
    return {bytes("lgal_session=abcdefABCDEF0123456789abcdefABCDEF0123456789; theme=dark"),
            bytes("Bearer lgal_k1_0123456789abcdef0123456789abcdef"),
            bytes("http://tank.local:8080"),
            bytes("192.168.1.50"),
            bytes("Riff Becken Ä 1"),
            bytes("aq/tank/+/#"),
            bytes("aq/tank/update/set"),
            bytes("v1.10.0-rc.1"),
            bytes("../../fw.bin?x=1#y"),
            bytes("Riff+Becken%20%C3%A4%2c5"),
            bytes("-1234.5678e3"),
            bytes("9223372036854775807"),
            bytes("-----BEGIN CERTIFICATE-----\nMIIB\n-----END CERTIFICATE-----\n")};
}

std::vector<Bytes> tz_seeds() {
    return {bytes("CET-1CEST,M3.5.0,M10.5.0/3"), bytes("EST5EDT"), bytes("<+0330>-3:30"),
            bytes("<+1030>-10:30<+11>-11,J274/-2:30,90/25")};
}

std::vector<Bytes> dns_seeds() {
    // standard query "connectivitycheck.gstatic.com" A/IN, plus AAAA with EDNS
    const uint8_t a[] = {0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0, 17, 'c', 'o', 'n', 'n', 'e', 'c', 't', 'i', 'v',
                         'i', 't', 'y', 'c', 'h', 'e', 'c', 'k', 7, 'g', 's', 't', 'a', 't', 'i', 'c', 3, 'c', 'o',
                         'm', 0, 0, 1, 0, 1};
    const uint8_t aaaa[] = {0xab, 0xcd, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 1, 4, 'l', 'g', 'a', 'l', 5, 'l', 'o', 'c',
                            'a', 'l', 0, 0, 28, 0, 1, 0, 0, 41, 0x10, 0, 0, 0, 0, 0, 0, 0};
    return {Bytes(a, a + sizeof(a)), Bytes(aaaa, aaaa + sizeof(aaaa))};
}

}  // namespace

int main(int argc, char** argv) {
    return run(argc, argv,
               {
                   {"json", t_json, json_seeds(), false},
                   {"config", t_config, json_seeds(), true},
                   {"strings", t_strings, string_seeds(), false},
                   {"tz", t_tz, tz_seeds(), false},
                   {"manifest", t_manifest, manifest_seeds(), true},
                   {"dns", t_dns, dns_seeds(), false},
               });
}
