// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/http.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "esp_log.h"
#include "lgal/auth.h"
#include "lgal/json.h"
#include "lgal/query.h"
#include "lgal/settings.h"
#include "lgal/setup_core.h"
#include "lgal/ws.h"
#include "lgal/ws_core.h"
#include "lgal_csp.h"
#include "lwip/sockets.h"
#include "sdkconfig.h"

namespace lgal::http {

namespace {
constexpr const char* TAG = "http";
httpd_handle_t s_server = nullptr;

// Socket budget: a browser opens up to 6 connections while it loads the web UI.
// Two browsers loading at the same time (phone and computer) plus up to 4
// WebSocket and API clients (Home Assistant, tools) need 16, 20 leave room for
// more; with 10 the LRU purge closed live connections during such a burst. An
// idle connection costs a few hundred bytes. The server needs 2 more
// of its own (listen, control), the rest of the firmware up to 3 (captive DNS,
// MQTT, OTA download). The server must reach its own limit before lwIP runs out
// of sockets, else accept() fails with ENFILE and the LRU purge never kicks in.
// The same holds for lwIP's TCP connections (CONFIG_LWIP_MAX_ACTIVE_TCP): when
// they run out, new connections fail with ECONNABORTED (accept error 113) until
// a client closes one. Besides the server's, MQTT and the update check or OTA
// download hold one each; connections in TIME-WAIT give way to new ones.
constexpr int kMaxOpenSockets = 20;
constexpr int kOtherSockets = 3;
constexpr int kOtherTcp = 2;
static_assert(kMaxOpenSockets + 2 + kOtherSockets <= CONFIG_LWIP_MAX_SOCKETS,
              "CONFIG_LWIP_MAX_SOCKETS too small for the HTTP server");
static_assert(kMaxOpenSockets + kOtherTcp <= CONFIG_LWIP_MAX_ACTIVE_TCP,
              "CONFIG_LWIP_MAX_ACTIVE_TCP too small for the HTTP server");

// Browsers asking for a page get a redirect to the login page, API clients JSON.
// Chrome's Accept header for a page is 135 characters long. A longer header is
// cut to the buffer (ESP_ERR_HTTPD_RESULT_TRUNC), but browsers put text/html
// first, so the start is enough.
bool wants_html(httpd_req_t* req) {
    char accept[160];
    const esp_err_t err = httpd_req_get_hdr_value_str(req, "Accept", accept, sizeof(accept));
    return (err == ESP_OK || err == ESP_ERR_HTTPD_RESULT_TRUNC) && std::strstr(accept, "text/html") != nullptr;
}

void redirect_login(httpd_req_t* req) {
    // static: httpd keeps the header pointer until the response is sent (single server task).
    // Relative (auth_core.h), so the sign-in also works behind a proxy path. Large enough for every
    // URI: a "/" gives "../" and itself, any other character at most "%XX", plus the fixed part.
    static char location[4 * CONFIG_HTTPD_MAX_URI_LEN + 32];
    auth::login_location(req->uri, location, sizeof(location));
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", location);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_send(req, nullptr, 0);
}

bool deny(httpd_req_t* req, auth::Result r, auth::Access need) {
    if (r == auth::Result::Throttled) {
        send_error(req, "429 Too Many Requests", "too_many_attempts", "Too many failed attempts");
    } else if (r == auth::Result::KeyNotAllowed) {
        send_error(req, "403 Forbidden", "key_not_allowed",
                   need == auth::Access::Full ? "Needs an API key with full access" : "This API key may only read");
    } else if (r == auth::Result::EngineeringLocked) {
        // also in a browser: the session is signed in already, so the sign-in page would send it
        // straight back here
        send_error(req, "403 Forbidden", "engineering_locked", "Engineering area is locked");
    } else if (wants_html(req)) {
        redirect_login(req);
    } else {
        send_error(req, "401 Unauthorized", "unauthorized", "Login required");
    }
    return false;
}
// Every closed connection (also LRU purge): WebSocket clients are forgotten
// (what the device runs for that client stops). The hook has to close the socket itself.
void on_close(httpd_handle_t, int fd) {
    ws::socket_closed(fd);
    close(fd);
}
}  // namespace

esp_err_t start() {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.max_uri_handlers = 112;
    cfg.stack_size = 8192;
    cfg.max_open_sockets = kMaxOpenSockets;
    cfg.lru_purge_enable = true;
    // all headers of a request: with a proxy in front, the cookies of its other services come along;
    // the server takes the memory as the headers arrive and answers 431 above the limit
    cfg.max_req_hdr_len = 2048;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.core_id = 0;          // network core; core 1 is left to the device
    cfg.recv_wait_timeout = 15;
    cfg.send_wait_timeout = 15;
    cfg.close_fn = on_close;
    // A browser that resets its connections (Safari on the iPhone when the screen locks or
    // the app goes to the background: up to 6 HTTP connections and the WebSocket at once)
    // makes the server warn for every socket. That is normal, the sockets are closed and
    // freed; "ws: Client n disconnected" still shows the live channel going away.
    esp_log_level_set("httpd_txrx", ESP_LOG_ERROR);
    esp_log_level_set("httpd_ws", ESP_LOG_ERROR);
    esp_err_t err = httpd_start(&s_server, &cfg);
    if (err == ESP_OK) ESP_LOGI(TAG, "HTTP server running on port 80");
    return err;
}

httpd_handle_t handle() { return s_server; }

namespace {
bool only_reads(const httpd_req_t* req) { return req->method == HTTP_GET || req->method == HTTP_HEAD; }

// Cross-site request forgery: SameSite=Lax keeps the session cookie away
// from requests of foreign sites except a plain page visit (a link or the
// address typed in: GET only, which changes nothing), but not from other
// hosts of the same site (another device under the same home domain). Browsers send Origin with every
// request that is not GET/HEAD, so such a request is only accepted from the
// device's own pages. Clients without Origin (apps, Home Assistant, tools)
// are no browsers and pass.
bool own_origin(httpd_req_t* req) {
    if (only_reads(req)) return true;
    const size_t on = httpd_req_get_hdr_value_len(req, "Origin");
    if (on == 0) return true;
    const size_t hn = httpd_req_get_hdr_value_len(req, "Host");
    char origin[128], host[96];
    if (on >= sizeof(origin) || hn == 0 || hn >= sizeof(host) ||
        httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
        httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK)
        return false;
    return ws::origin_allowed(origin, host);
}

// Before the first setup is completed only the setup itself is open (setup_core.h)
bool setup_required(httpd_req_t* req) {
    if (wants_html(req)) {
        // relative, as redirect_login (static: httpd keeps the header pointer until the response is sent)
        static char location[3 * CONFIG_HTTPD_MAX_URI_LEN + 8];
        auth::to_root(req->uri, location, sizeof(location) - 5);  // "../" at most for every character
        std::strcat(location, "setup");
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", location);
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        httpd_resp_send(req, nullptr, 0);
    } else {
        send_error(req, "409 Conflict", "setup_required", "Complete the first setup first");
    }
    return false;
}

bool allow(httpd_req_t* req, auth::Access need, bool engineering = false) {
    if (!same_origin(req)) return false;
    const auth::Result r = auth::check(req, need, engineering);
    if (r != auth::Result::Ok) return deny(req, r, need);
    if (!settings::setup_completed() && !setup::open_during_setup(req->uri)) return setup_required(req);
    return true;
}
}  // namespace

bool same_origin(httpd_req_t* req) {
    if (own_origin(req)) return true;
    ESP_LOGW(TAG, "%s from a foreign origin rejected", req->uri);
    send_error(req, "403 Forbidden", "forbidden_origin", "Changes only from the device's own pages");
    return false;
}

bool authorize(httpd_req_t* req) { return allow(req, only_reads(req) ? auth::Access::Read : auth::Access::Control); }

bool authorize_full(httpd_req_t* req) { return allow(req, auth::Access::Full); }

bool authorize_engineering(httpd_req_t* req) { return allow(req, auth::Access::Full, true); }

ClientAddr client_addr(httpd_req_t* req) {
    const int fd = httpd_req_to_sockfd(req);
    struct sockaddr_storage addr {};
    socklen_t len = sizeof(addr);
    ClientAddr client;
    if (fd < 0 || getpeername(fd, reinterpret_cast<struct sockaddr*>(&addr), &len) != 0) return client;
    if (addr.ss_family == AF_INET) {
        client = ClientAddr::from_ipv4(reinterpret_cast<struct sockaddr_in*>(&addr)->sin_addr.s_addr);
    } else if (addr.ss_family == AF_INET6) {
        // the server listens on an IPv6 socket, which reports an IPv4 client as ::ffff:a.b.c.d
        std::memcpy(client.bytes.data(), reinterpret_cast<struct sockaddr_in6*>(&addr)->sin6_addr.s6_addr,
                    client.bytes.size());
    }
    return client;
}

uint32_t client_ipv4(httpd_req_t* req) { return client_addr(req).ipv4(); }

esp_err_t send_json(httpd_req_t* req, const char* json, const char* status) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}

void page_headers(httpd_req_t* req) {
    httpd_resp_set_hdr(req, "Content-Security-Policy", LGAL_CSP);
    httpd_resp_set_hdr(req, "Referrer-Policy", "same-origin");
}

esp_err_t send_error(httpd_req_t* req, const char* status, const char* code, const char* message) {
    Json j;
    j.obj().obj("error").kv("code", code).kv("message", message ? message : code).end().end();
    return send_json(req, j.c_str(), status);
}

esp_err_t param_error(httpd_req_t* req, const char* field) {
    Json j;
    j.obj().obj("error").kv("code", "invalid_param").kv("message", field).kv("field", field).end().end();
    return send_json(req, j.c_str(), "400 Bad Request");
}

namespace {

enum class Param { Missing, Invalid, Ok };

// Invalid: given, but longer than the buffer or not decodable
Param param(httpd_req_t* req, const char* key, char* out, size_t len) {
    if (httpd_req_get_url_query_len(req) == 0) return Param::Missing;
    char q[CONFIG_HTTPD_MAX_URI_LEN + 1], raw[CONFIG_HTTPD_MAX_URI_LEN + 1];  // any query of an accepted URI
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) return Param::Invalid;
    const esp_err_t err = httpd_query_key_value(q, key, raw, sizeof(raw));
    if (err == ESP_ERR_NOT_FOUND) return Param::Missing;
    return err == ESP_OK && query::decode(raw, out, len) ? Param::Ok : Param::Invalid;
}

constexpr size_t kNumberMax = 24;  // text of a number incl. terminator

bool invalid(httpd_req_t* req, const char* message) {
    send_error(req, "400 Bad Request", "invalid_param", message);
    return false;
}

}  // namespace

bool query_str(httpd_req_t* req, const char* key, char* out, size_t len) {
    return param(req, key, out, len) == Param::Ok;
}

bool query_decimal(httpd_req_t* req, const char* key, int64_t scale, int64_t* out) {
    char buf[kNumberMax];
    return param(req, key, buf, sizeof(buf)) == Param::Ok && query::parse_decimal(buf, scale, out);
}

bool query_int(httpd_req_t* req, const char* key, int64_t* out) {
    char buf[kNumberMax];
    return param(req, key, buf, sizeof(buf)) == Param::Ok && query::parse_int(buf, out);
}

bool query_has(httpd_req_t* req, const char* key) {
    char first[2];
    return param(req, key, first, sizeof(first)) != Param::Missing;
}

bool optional_str(httpd_req_t* req, const char* key, char* out, size_t len, bool* given, const char* allowed) {
    const Param p = param(req, key, out, len);
    if (given) *given = p != Param::Missing;
    return p != Param::Invalid || invalid(req, allowed ? allowed : key);
}

bool optional_decimal(httpd_req_t* req, const char* key, int64_t scale, int64_t min, int64_t max, int64_t* out,
                      bool* given) {
    char buf[kNumberMax];
    const Param p = param(req, key, buf, sizeof(buf));
    if (given) *given = p != Param::Missing;
    if (p == Param::Missing) return true;
    int64_t v = 0;
    const bool ok = p == Param::Ok && (scale == 1 ? query::parse_int(buf, &v) : query::parse_decimal(buf, scale, &v));
    if (ok && v >= min && v <= max) {
        *out = v;
        return true;
    }
    char range[96];
    query::describe_range(key, scale, min, max, range, sizeof(range));
    return invalid(req, range);
}

bool read_body(httpd_req_t* req, size_t max_len, std::string* body) {
    const size_t len = req->content_len;
    if (len == 0) {
        send_error(req, "400 Bad Request", "body_missing", "Body required");
        return false;
    }
    if (len > max_len) {
        send_error(req, "413 Content Too Large", "body_too_large", "Body too large");
        return false;
    }
    body->resize(len);
    size_t got = 0;
    int timeouts = 0;
    while (got < len) {
        const int n = httpd_req_recv(req, body->data() + got, len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;  // slow client: recv_wait_timeout each
        if (n <= 0) {
            send_error(req, "408 Request Timeout", "timeout", "Body not received");
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
}

bool read_json(httpd_req_t* req, size_t max_len, std::string* body, JsonReader* doc, JsonToken* tokens,
               int max_tokens) {
    if (!read_body(req, max_len, body)) return false;
    if (!doc->parse(body->data(), body->size(), tokens, max_tokens)) {
        char msg[64];
        snprintf(msg, sizeof(msg), "%s at offset %u", doc->error(), static_cast<unsigned>(doc->error_pos()));
        send_error(req, "400 Bad Request", "invalid_json", msg);
        return false;
    }
    return true;
}

void route(httpd_handle_t server, const char* uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t*)) {
    httpd_uri_t u{};
    u.uri = uri;
    u.method = method;
    u.handler = handler;
    const esp_err_t err = httpd_register_uri_handler(server, &u);
    if (err != ESP_OK) ESP_LOGE(TAG, "Route %s: %s", uri, esp_err_to_name(err));
}

}  // namespace lgal::http
