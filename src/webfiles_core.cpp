// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lgal/webfiles_core.h"

#include <cstring>

namespace lgal::webfiles {
namespace {
constexpr size_t kHead = 8;

uint32_t rd16(const uint8_t* p) { return p[0] | p[1] << 8; }
uint32_t rd32(const uint8_t* p) { return rd16(p) | rd16(p + 2) << 16; }

// Text up to its 0 at *pos, which moves behind it; nullptr = no 0 before the end
const char* text(const uint8_t* block, size_t size, size_t* pos) {
    const void* end = std::memchr(block + *pos, 0, size - *pos);
    if (!end) return nullptr;
    const char* s = reinterpret_cast<const char*>(block + *pos);
    *pos = static_cast<size_t>(static_cast<const uint8_t*>(end) - block) + 1;
    return s;
}

bool read(const uint8_t* block, size_t size, std::vector<File>* files) {
    if (size < kHead || std::memcmp(block, "LGWF", 4) != 0 || rd16(block + 4) != 1) return false;
    size_t pos = kHead;
    for (uint32_t n = rd16(block + 6); n > 0; --n) {
        if (size - pos < 8) return false;
        const uint32_t offset = rd32(block + pos), len = rd32(block + pos + 4);
        pos += 8;
        if (offset > size || len > size - offset) return false;
        File f{nullptr, nullptr, nullptr, block + offset, len};
        for (const char** s : {&f.path, &f.mime, &f.etag}) {
            *s = text(block, size, &pos);
            if (!*s) return false;
        }
        files->push_back(f);
    }
    return true;
}
}  // namespace

bool parse(const uint8_t* block, size_t size, std::vector<File>* files) {
    files->clear();
    if (read(block, size, files)) return true;
    files->clear();
    return false;
}

const File* find(const std::vector<File>& files, const char* path, size_t len) {
    for (const File& f : files)
        if (std::strlen(f.path) == len && std::memcmp(f.path, path, len) == 0) return &f;
    return nullptr;
}

}  // namespace lgal::webfiles
