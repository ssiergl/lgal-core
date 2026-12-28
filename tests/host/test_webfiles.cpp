// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Host tests for reading the packed files of the web pages (lgal/webfiles_core.h). What
// tools/pack_web.py writes is tested in tests/tools/test_pack_web.py.
#include <cstdio>
#include <cstring>
#include <string>

#include "lgal/webfiles_core.h"

using namespace lgal::webfiles;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                    \
    } while (0)

static std::string le(uint32_t v, int bytes) {
    std::string s;
    for (int i = 0; i < bytes; ++i) s += static_cast<char>(v >> (8 * i));
    return s;
}

static std::string entry(uint32_t offset, uint32_t len, const std::string& path) {
    return le(offset, 4) + le(len, 4) + path + '\0' + "text/css" + '\0' + "\"abc\"" + '\0';
}

// Two files: "a.css" holds "12345", "lib/b.js" holds "xyz"
static std::string sample() {
    const std::string head = std::string("LGWF") + le(1, 2) + le(2, 2);
    const uint32_t data = static_cast<uint32_t>(head.size() + entry(0, 0, "a.css").size() + entry(0, 0, "lib/b.js").size());
    return head + entry(data, 5, "a.css") + entry(data + 5, 3, "lib/b.js") + "12345xyz";
}

// Parses a copy of exactly this size on the heap: reading beyond it is an error under SAN=1
static bool parse(const std::string& s, std::vector<File>* files = nullptr) {
    std::vector<File> own;
    const std::vector<uint8_t> copy(s.begin(), s.end());
    const bool ok = lgal::webfiles::parse(copy.data(), copy.size(), files ? files : &own);
    if (!ok) CHECK((files ? files : &own)->empty());
    return ok;
}

static void test_files() {
    const std::string s = sample();
    std::vector<File> files;
    CHECK(lgal::webfiles::parse(reinterpret_cast<const uint8_t*>(s.data()), s.size(), &files));
    CHECK(files.size() == 2);
    const File* a = find(files, "a.css", 5);
    CHECK(a && a->len == 5 && std::memcmp(a->data, "12345", 5) == 0);
    CHECK(a && std::strcmp(a->mime, "text/css") == 0 && std::strcmp(a->etag, "\"abc\"") == 0);
    // the path of a request goes on behind its length ("?v=1")
    const File* b = find(files, "lib/b.js?v=1", 8);
    CHECK(b && b->len == 3 && std::memcmp(b->data, "xyz", 3) == 0);
    CHECK(!find(files, "a.cs", 4));
    CHECK(!find(files, "a.css2", 6));
    CHECK(!find(files, "", 0));
    CHECK(!find(files, "../a.css", 8));

    CHECK(parse(std::string("LGWF") + le(1, 2) + le(0, 2)));  // no files at all
}

static void test_malformed() {
    const std::string s = sample();
    for (size_t n = 0; n < s.size(); ++n) CHECK(!parse(s.substr(0, n)));  // cut off anywhere
    CHECK(!parse("LGWU" + s.substr(4)));                                  // another format
    CHECK(!parse(s.substr(0, 4) + le(2, 2) + s.substr(6)));               // another version
    CHECK(!parse(s.substr(0, 6) + le(3, 2) + s.substr(8)));               // more files than there are
    const uint32_t size = static_cast<uint32_t>(s.size());
    CHECK(parse(s.substr(0, 8) + le(size, 4) + le(0, 4) + s.substr(16)));  // empty file at the very end
    CHECK(!parse(s.substr(0, 8) + le(size, 4) + le(1, 4) + s.substr(16)));
    CHECK(!parse(s.substr(0, 8) + le(size + 1, 4) + le(0, 4) + s.substr(16)));
    CHECK(!parse(s.substr(0, 8) + le(8, 4) + le(0xFFFFFFFFu, 4) + s.substr(16)));  // offset + length overflows

    std::vector<File> files;
    CHECK(parse(s, &files) && files.size() == 2);
    CHECK(!parse("nothing", &files) && files.empty());  // nothing is left of the block before
}

int main() {
    std::printf("webfiles\n");
    test_files();
    test_malformed();
    std::printf("%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
