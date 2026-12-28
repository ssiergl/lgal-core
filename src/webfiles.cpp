// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/webfiles.h"

#include <cstring>

#include "esp_log.h"
#include "lgal/http.h"
#include "lgal/webfiles_core.h"

extern const uint8_t design_start[] asm("_binary_web_design_bin_start");
extern const uint8_t design_end[] asm("_binary_web_design_bin_end");

namespace lgal::webfiles {
namespace {
constexpr const char* TAG = "webfiles";
constexpr char kPrefix[] = "/ui/";

std::vector<File> s_files;

esp_err_t get_file(httpd_req_t* req) {
    const char* path = req->uri + sizeof(kPrefix) - 1;
    const File* f = find(s_files, path, std::strcspn(path, "?#"));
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
}  // namespace

esp_err_t register_handlers(httpd_handle_t server) {
    if (!server) return ESP_ERR_INVALID_STATE;
    if (!parse(design_start, static_cast<size_t>(design_end - design_start), &s_files)) {
        ESP_LOGE(TAG, "Packed files are invalid");
        return ESP_ERR_INVALID_STATE;
    }
    http::route(server, "/ui/*", HTTP_GET, get_file);
    return ESP_OK;
}

}  // namespace lgal::webfiles
