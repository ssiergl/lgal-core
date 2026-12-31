// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The language of the pictures. Their texts are in lang/<code>.json, of the display and of the device;
// tools/texts.py makes the function text() of each out of them.

#include <initializer_list>
#include <string>
#include <utility>

namespace lgal::display {

// "en", "de", ... as in the web pages; one that the display does not have is English
void set_language(const char* code);
int language();  // its number, for the tables of the texts

// Puts the values into the places of a text: fill("{v} of {n}", {{"v", "1"}, {"n", "3"}})
std::string fill(const char* text, std::initializer_list<std::pair<const char*, std::string>> values);

// With so many digits behind the point, which is a comma in most languages
std::string number(float value, int digits);

std::string date(int year, int month, int day);  // as it is written in this language

}  // namespace lgal::display
