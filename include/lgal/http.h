// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// HTTP server (port 80) and shared helpers for all API handlers.
//
// Authentication (see auth.h): session cookie or API key. Pages without
// login redirect to /login, API requests get 401 JSON.

#include <cstddef>
#include <cstdint>
#include <string>

#include "esp_err.h"
#include "esp_http_server.h"
#include "lgal/client_addr.h"
#include "lgal/json_reader.h"

namespace lgal::http {

esp_err_t start();
httpd_handle_t handle();

// Cross-site request forgery: a changing request (not GET/HEAD) that a
// browser sends from a page outside this device (Origin header of another
// host) gets 403 "forbidden_origin" and false; the handler must then return
// ESP_OK immediately. Clients without Origin (apps, tools) pass. authorize()
// includes it; the login endpoints, which check the session themselves,
// call it directly.
bool same_origin(httpd_req_t* req);

// Checks the login (and same_origin). On failure 401 (or a redirect to /login for pages) is
// sent and false is returned; the handler must then return ESP_OK immediately. Before the
// first setup is completed, addresses outside the setup (setup_core.h) get 409
// "setup_required" (pages: a redirect to /setup).
// An API key may read with every access (GET, HEAD); all other methods change something and
// need "control", else 403 "key_not_allowed".
bool authorize(httpd_req_t* req);
// Same for what decides how the device is reached and what runs on it (network, MQTT broker,
// firmware, crash report): an API key needs "full", whatever the method.
bool authorize_full(httpd_req_t* req);
// Same for the engineering area, where an API key needs "full" as well: 403
// "engineering_locked" if the session has not unlocked it, for pages too (signing in does not
// unlock it).
bool authorize_engineering(httpd_req_t* req);
// Address of the client, all zero if unknown
ClientAddr client_addr(httpd_req_t* req);
// Its IPv4 address (network byte order), 0 if unknown or if the client uses IPv6
uint32_t client_ipv4(httpd_req_t* req);

esp_err_t send_json(httpd_req_t* req, const char* json, const char* status = "200 OK");
// Error response {"error":{"code":"...","message":"..."}}.
// code: fixed, machine-readable identifier (snake_case) – the web UI
// translates based on the code. message: English plain text for logs/developers.
esp_err_t send_error(httpd_req_t* req, const char* status, const char* code, const char* message);
// The same for a member of the body that is wrong ("night.start"): 400 invalid_param with its name in
// "field", the page marks it
esp_err_t param_error(httpd_req_t* req, const char* field);

// Headers of an HTML page: only scripts of the firmware run in it (Content Security Policy,
// tools/csp.py), and links to other sites do not tell them the address of the device.
void page_headers(httpd_req_t* req);

// Required query parameter (?key=value, URL-decoded). false if missing,
// invalid or longer than the buffer: the handler answers with an error.
bool query_str(httpd_req_t* req, const char* key, char* out, size_t len);
bool query_int(httpd_req_t* req, const char* key, int64_t* out);
// Decimal number ("1.25") times scale, rounded – e.g. ml -> µl with scale 1000
bool query_decimal(httpd_req_t* req, const char* key, int64_t scale, int64_t* out);
// Whether the parameter is there at all, whatever its value
bool query_has(httpd_req_t* req, const char* key);

// Optional query parameter. Missing: true, *out stays as it is. Given, but not a number, empty, too
// long or outside min..max: 400 "invalid_param" is sent with the allowed range, and false is
// returned; the handler must then return ESP_OK immediately. So a typing error in a value never
// counts as "not given". given (may be nullptr): whether the parameter is there.
//
// Text: allowed (may be nullptr) is the message for one that does not fit, else the key
bool optional_str(httpd_req_t* req, const char* key, char* out, size_t len, bool* given = nullptr,
                  const char* allowed = nullptr);
// Decimal number times scale, as above; min and max are scaled values. With scale 1 whole numbers only.
bool optional_decimal(httpd_req_t* req, const char* key, int64_t scale, int64_t min, int64_t max, int64_t* out,
                      bool* given = nullptr);
// The same for the narrower types of settings; min..max must fit into T
template <typename T>
bool optional_decimal(httpd_req_t* req, const char* key, int64_t scale, int64_t min, int64_t max, T* out,
                      bool* given = nullptr) {
    int64_t v = 0;
    bool there = false;
    if (!optional_decimal(req, key, scale, min, max, &v, &there)) return false;
    if (there) *out = static_cast<T>(v);
    if (given) *given = there;
    return true;
}
template <typename T>
bool optional_int(httpd_req_t* req, const char* key, int64_t min, int64_t max, T* out, bool* given = nullptr) {
    return optional_decimal(req, key, 1, min, max, out, given);
}
// Fixed words: parse(value) takes over a known one and returns true; for any other value the
// message is allowed ("mode=auto|manual")
template <typename Parse>
bool optional_word(httpd_req_t* req, const char* key, const char* allowed, Parse parse) {
    char v[32] = "";
    bool given = false;
    if (!optional_str(req, key, v, sizeof(v), &given, allowed)) return false;
    if (!given || parse(static_cast<const char*>(v))) return true;
    send_error(req, "400 Bad Request", "invalid_param", allowed);
    return false;
}

// Raw request body of at most max_len bytes. On failure an error is sent
// (400 body_missing, 413 body_too_large, 408 timeout) and false is returned.
bool read_body(httpd_req_t* req, size_t max_len, std::string* body);

// Request body as JSON (Content-Type is not checked). On failure an error is
// sent (400 body_missing / invalid_json, 413 body_too_large, 408 timeout) and
// false is returned; the handler must then return ESP_OK immediately.
// `body` holds the text the reader points into and must outlive it.
bool read_json(httpd_req_t* req, size_t max_len, std::string* body, JsonReader* doc, JsonToken* tokens,
               int max_tokens);

// Registers a handler (errors are logged).
void route(httpd_handle_t server, const char* uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t*));

}  // namespace lgal::http
