// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Values of query parameters (?key=value), the part without ESP-IDF calls (host-testable). How a
// handler reads them from a request: http.h.

#include <cstddef>
#include <cstdint>

namespace lgal::query {

// URL decoding (%XX, "+" = space), so that names with umlauts and spaces arrive intact. false when
// the text does not fit into out (rather reject than truncate) or contains %00, which would cut it
// short; out is then undefined.
bool decode(const char* raw, char* out, size_t len);

// Whole number. false when it is empty, not a number or beyond int64; *out is then unchanged.
bool parse_int(const char* s, int64_t* out);
// Decimal number ("1.25") times scale, rounded – e.g. ml -> µl with scale 1000. false when it is
// empty, not a number or beyond 9e15 / scale; *out is then unchanged.
bool parse_decimal(const char* s, int64_t scale, int64_t* out);

// "key=min..max" for the error answer; the limits are divided by scale and written without
// trailing zeros ("ml=0.001..10")
void describe_range(const char* key, int64_t scale, int64_t min, int64_t max, char* out, size_t len);

}  // namespace lgal::query
