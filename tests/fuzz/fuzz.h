// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Mutation engine of the parser fuzzers: the core's (fuzz_core.cpp) and that of a device for
// its own parsers, which includes this header. Meant to run under AddressSanitizer and
// UndefinedBehaviorSanitizer, which turn every out-of-bounds access, overflow or undefined
// shift into a crash.
//
// No libFuzzer needed (Apple clang ships none): seeds are valid documents, each round mutates
// one (bit flips, special bytes, inserts, deletes, duplicated or spliced ranges, truncation)
// with a fixed-seed PRNG, so a crash comes again with the same rounds and seed.
//
//   <fuzzer> [rounds per target] [seed]
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "lgal/json_reader.h"

namespace lgal::fuzz {

using Bytes = std::vector<uint8_t>;

struct Target {
    const char* name;
    void (*fn)(const Bytes&);
    std::vector<Bytes> seeds;
    bool json;  // structure-aware mutation for most rounds
};

// --- PRNG ------------------------------------------------------------------
inline uint64_t g_rng = 1;
inline uint32_t rnd() {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return uint32_t(g_rng >> 11);
}
inline uint32_t rnd(uint32_t n) { return n ? rnd() % n : 0; }

// --- mutation ----------------------------------------------------------------
inline constexpr char kSpecial[] = "{}[]\":,\\/0123456789-+.eEtfn u\x00\x01\x7f\x80\xc3\xff\n\r\t;=%&?#@";
inline constexpr const char* kTokens[] = {"\\u0000", "\\ud800", "\\uDFFF", "\\\"", "null", "true", "1e999", "-0",
                                          "99999999999999999999", "0.0000000000000001", "-9223372036854775808",
                                          "\"\"", "[]", "{}", "[[[[[[[[[[[[[[[[[[", "]]]]]]]]]]]]]]]]]",
                                          "\xef\xbf\xbf", "%00", "../", "http://", "https://a/", "65535", "4294967296"};

inline void mutate(Bytes& b, const std::vector<Bytes>& pool) {
    const int ops = 1 + int(rnd(6));
    for (int k = 0; k < ops; ++k) {
        const size_t n = b.size();
        switch (rnd(10)) {
            case 0:
                if (n) b[rnd(uint32_t(n))] ^= uint8_t(1u << rnd(8));
                break;
            case 1:
                if (n) b[rnd(uint32_t(n))] = uint8_t(kSpecial[rnd(sizeof(kSpecial) - 1)]);
                break;
            case 2:
                b.insert(b.begin() + rnd(uint32_t(n + 1)), uint8_t(kSpecial[rnd(sizeof(kSpecial) - 1)]));
                break;
            case 3: {
                const char* t = kTokens[rnd(sizeof(kTokens) / sizeof(kTokens[0]))];
                b.insert(b.begin() + rnd(uint32_t(n + 1)), t, t + std::strlen(t));
                break;
            }
            case 4:
                if (n) {
                    const size_t at = rnd(uint32_t(n)), len = 1 + rnd(uint32_t(std::min<size_t>(n - at, 64)));
                    b.erase(b.begin() + at, b.begin() + at + len);
                }
                break;
            case 5:
                if (n) {
                    const size_t at = rnd(uint32_t(n)), len = 1 + rnd(uint32_t(std::min<size_t>(n - at, 64)));
                    const Bytes part(b.begin() + at, b.begin() + at + len);
                    b.insert(b.begin() + rnd(uint32_t(n + 1)), part.begin(), part.end());
                }
                break;
            case 6:
                if (n) b.resize(rnd(uint32_t(n)));
                break;
            case 7:
                if (n) b[rnd(uint32_t(n))] = uint8_t(rnd(256));
                break;
            case 8:
                if (!pool.empty()) {  // splice a range of another seed
                    const Bytes& o = pool[rnd(uint32_t(pool.size()))];
                    if (!o.empty()) {
                        const size_t at = rnd(uint32_t(o.size())),
                                     len = 1 + rnd(uint32_t(std::min<size_t>(o.size() - at, 128)));
                        b.insert(b.begin() + rnd(uint32_t(n + 1)), o.begin() + at, o.begin() + at + len);
                    }
                }
                break;
            default:
                if (n >= 2) std::swap(b[rnd(uint32_t(n))], b[rnd(uint32_t(n))]);
                break;
        }
    }
}

// Structure-aware variant for JSON targets: replace one scalar (string, number, literal) with a
// hostile value, so most inputs stay valid JSON and reach the field checks behind the reader.
// The values of the core's parsers; a device adds its own with run().
inline constexpr const char* kValues[] = {
    "0", "-1", "1", "255", "256", "65535", "65536", "2147483647", "2147483648", "-2147483649",
    "4294967295", "4294967296", "9223372036854775807", "-9223372036854775808", "99999999999999999999",
    "0.0001", "0.5", "1.0005", "-0.0", "1e3", "999999999999999.9", "1000000000000000", "null", "true",
    "false", "[]", "{}", "[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30]",
    "[{}]", "[\"\"]", "\"\"", "\" \"", "\"x\"", "\"\\u0000\"", "\"\\ud800\"", "\"\\\"\"",
    "\"\u00e4\u00f6\"", "\"../../etc\"", "\"%s%n\"", "\"a/+/#\"", "\"$SYS\"", "\"255.255.255.255\"",
    "\"0.0.0.0\"", "\"1.2.3\"", "\"1.2.3.4.5\"", "\"24:00\"", "\"23:59\"", "\"00:00\"", "\"7:5\"",
    "\"2026-02-29\"", "\"2028-02-29\"", "\"1969-12-31\"", "\"9999-12-31\"", "\"auto\"", "\"manual\"",
    "\"custom\"", "\"bundle\"", "\"N16R8\"", "\"http://a\"",
    "\"https://\"", "\"CET-1CEST,M3.5.0,M10.5.0/3\"", "\"<+14>-14\"", "\"UTC25\"",
    "\"-----BEGIN CERTIFICATE-----\\n-----END CERTIFICATE-----\"",
};
inline std::vector<const char*> g_values;  // kValues and those of the device

struct Span {
    size_t at, len;
};

inline std::vector<Span> scalars(const Bytes& b) {
    std::vector<Span> out;
    for (size_t i = 0; i < b.size();) {
        const uint8_t c = b[i];
        if (c == '"') {
            size_t k = i + 1;
            while (k < b.size() && b[k] != '"') k += b[k] == '\\' ? 2 : 1;
            if (k >= b.size()) break;
            out.push_back({i, k + 1 - i});
            i = k + 1;
        } else if (c == '-' || (c >= '0' && c <= '9') || c == 't' || c == 'f' || c == 'n') {
            size_t k = i;
            while (k < b.size() && b[k] != ',' && b[k] != '}' && b[k] != ']' && b[k] != ' ' && b[k] != '\n') ++k;
            out.push_back({i, k - i});
            i = k;
        } else {
            ++i;
        }
    }
    return out;
}

inline void mutate_json(Bytes& b, const std::vector<Bytes>& pool) {
    const int ops = 1 + int(rnd(3));
    for (int k = 0; k < ops; ++k) {
        const auto sp = scalars(b);
        if (sp.empty()) break;
        const Span s = sp[rnd(uint32_t(sp.size()))];
        std::string v;
        if (rnd(8) == 0)
            v = "\"" + std::string(1 + rnd(400), char('a' + rnd(26))) + "\"";  // long string
        else
            v = g_values[rnd(uint32_t(g_values.size()))];
        b.erase(b.begin() + s.at, b.begin() + s.at + s.len);
        b.insert(b.begin() + s.at, v.begin(), v.end());
    }
    if (rnd(6) == 0) mutate(b, pool);  // and now and then raw bytes on top
}

// --- helpers of the targets --------------------------------------------------
inline Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

inline std::string cstr(const Bytes& b, size_t max = 200) {
    std::string s(b.begin(), b.begin() + std::min(b.size(), max));
    return s;  // may contain NULs: c_str() stops at the first one, like a header would
}

inline JsonToken g_tok[3072];

inline bool parse(const Bytes& b, JsonReader* doc, int max_tokens = 3072) {
    return doc->parse(reinterpret_cast<const char*>(b.data()), b.size(), g_tok, max_tokens);
}

// Runs every target: its seeds untouched first (they must pass), then the mutated rounds.
// `values`: more hostile JSON values for the structure-aware mutation (the device's own names).
inline int run(int argc, char** argv, std::vector<Target> targets, std::vector<const char*> values = {}) {
    const long rounds = argc > 1 ? std::atol(argv[1]) : 200000;
    const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1;
    g_values.assign(std::begin(kValues), std::end(kValues));
    g_values.insert(g_values.end(), values.begin(), values.end());
    for (auto& t : targets) {
        g_rng = seed * 0x9E3779B97F4A7C15ull + 1;
        for (const auto& s : t.seeds) t.fn(s);
        for (long r = 0; r < rounds; ++r) {
            Bytes b = t.seeds[rnd(uint32_t(t.seeds.size()))];
            if (t.json && r % 4 != 0)
                mutate_json(b, t.seeds);
            else
                mutate(b, t.seeds);
            if (r % 4 == 3) mutate(b, t.seeds);  // sometimes go further away
            t.fn(b);
        }
        std::printf("%-9s %ld rounds ok\n", t.name, rounds);
    }
    return 0;
}

}  // namespace lgal::fuzz
