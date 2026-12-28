// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Reads the files of the web pages that tools/pack_web.py packed into one block of the firmware
// image; the format is described there. Pure logic, host-tested (tests/host/test_webfiles.cpp);
// webfiles.cpp serves them.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace lgal::webfiles {

// Everything points into the block, which has to stay where it is (flash)
struct File {
    const char* path;  // without leading "/": "lib/reef.js"
    const char* mime;
    const char* etag;  // with its quotes
    const uint8_t* data;  // gzip
    uint32_t len;
};

// Files of a block; false = malformed, *files is empty then
bool parse(const uint8_t* block, size_t size, std::vector<File>* files);
// File with this path (len characters, not terminated); nullptr = none
const File* find(const std::vector<File>& files, const char* path, size_t len);

}  // namespace lgal::webfiles
