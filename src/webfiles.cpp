// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/webfiles.h"

#include <cstring>

#include "esp_log.h"
#include "lgal/http.h"
#include "lgal/sysapi.h"
#include "lgal/webfiles_core.h"

extern const uint8_t files_start[] asm("_binary_web_files_bin_start");
extern const uint8_t files_end[] asm("_binary_web_files_bin_end");

namespace lgal::webfiles {
namespace {
constexpr const char* TAG = "webfiles";
constexpr char kPrefix[] = "/ui/";
constexpr char kPage[] = "index.html";  // the web UI of the device, only at "/"
constexpr char kTouchIcon[] = "apple-touch-icon.png";

std::vector<File> s_files;

// f = nullptr: there is none
esp_err_t send_file(httpd_req_t* req, const File* f) {
    if (!f) return http::send_error(req, "404 Not Found", "not_found", "No such file");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(req, "ETag", f->etag);
    char known[24];
    if (httpd_req_get_hdr_value_str(req, "If-None-Match", known, sizeof(known)) == ESP_OK &&
        std::strcmp(known, f->etag) == 0) {
        httpd_resp_set_status(req, "304 Not Modified");
        return httpd_resp_send(req, nullptr, 0);
    }
    httpd_resp_set_type(req, f->mime);
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    return httpd_resp_send(req, reinterpret_cast<const char*>(f->data), static_cast<ssize_t>(f->len));
}

esp_err_t get_file(httpd_req_t* req) {
    const char* path = req->uri + sizeof(kPrefix) - 1;
    const File* f = find(s_files, path, std::strcspn(path, "?#"));
    return send_file(req, f && std::strcmp(f->path, kPage) != 0 ? f : nullptr);
}

// "/" behind the setup check and the sign-in (sysapi)
esp_err_t get_page(httpd_req_t* req) {
    http::page_headers(req);
    return send_file(req, find(s_files, kPage, sizeof(kPage) - 1));
}

// Some browsers ask for /favicon.ico on their own (Safari, tabs restored after a network change),
// although every page names ui/icon.svg
esp_err_t get_favicon(httpd_req_t* req) {
    httpd_resp_set_status(req, "301 Moved Permanently");
    httpd_resp_set_hdr(req, "Location", "ui/icon.svg");  // relative: also behind a proxy path
    return httpd_resp_send(req, nullptr, 0);
}

// Icon for the home screen of phones (180 x 180 px, the drop of icon.svg without rounded corners:
// iOS rounds them itself). Every page names it; Safari also asks for two paths on its own.
esp_err_t get_touch_icon(httpd_req_t* req) { return send_file(req, find(s_files, kTouchIcon, sizeof(kTouchIcon) - 1)); }
}  // namespace

esp_err_t register_handlers(httpd_handle_t server) {
    if (!server) return ESP_ERR_INVALID_STATE;
    const size_t size = static_cast<size_t>(files_end - files_start);
    if (!parse(files_start, size, &s_files)) {
        ESP_LOGE(TAG, "Packed files are invalid");
        return ESP_ERR_INVALID_STATE;
    }
    ESP_LOGI(TAG, "%u files, %u bytes", static_cast<unsigned>(s_files.size()), static_cast<unsigned>(size));
    http::route(server, "/ui/*", HTTP_GET, get_file);
    http::route(server, "/favicon.ico", HTTP_GET, get_favicon);
    http::route(server, "/apple-touch-icon.png", HTTP_GET, get_touch_icon);
    http::route(server, "/apple-touch-icon-precomposed.png", HTTP_GET, get_touch_icon);
    if (find(s_files, kPage, sizeof(kPage) - 1)) sysapi::set_home_page(get_page);
    return ESP_OK;
}

}  // namespace lgal::webfiles
