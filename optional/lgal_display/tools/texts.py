#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the texts of the pictures out of lang/<code>.json: texts.py <lang folder> <namespace> <out.h> <out.cpp>

English says which texts there are. What another language does not have is English. The build stops when a
language has a text that English does not have, other placeholders ({v}), or a character that is in no font (a
Chinese one: src/fonts/characters_zh.txt)."""

import json
import pathlib
import re
import sys

LANGUAGES = ("en", "de", "fr", "es", "it", "nl", "pl", "tr", "zh")  # Language in texts.h of the display
HEAD = "// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life\n// SPDX-License-Identifier: GPL-3.0-or-later\n// Made by texts.py\n"
FONTS = pathlib.Path(__file__).resolve().parent.parent / "src/fonts"


def characters() -> set[str]:
    """Those of the fonts for texts, and the Chinese ones"""
    found = set(map(chr, range(32, 127)))
    for line in (pathlib.Path(__file__).with_name("fonts.sh")).read_text(encoding="utf-8").splitlines():
        if line.startswith("more='"):
            found |= set(line[6:].rstrip("'"))
    for line in (FONTS / "characters_zh.txt").read_text(encoding="utf-8").splitlines():
        if not line.startswith("#"):
            found |= set(line)
    return found


def quoted(text: str) -> str:
    return json.dumps(text, ensure_ascii=False)


def main(folder: str, space: str, header: str, source: str) -> int:
    texts = {f.stem: json.loads(f.read_text(encoding="utf-8")) for f in pathlib.Path(folder).glob("*.json")}
    english, known, wrong = texts["en"], characters(), []
    for code, there in texts.items():
        if code not in LANGUAGES:
            wrong.append(f"{code}.json: no language of the web pages")
        for key, text in there.items():
            if key not in english:
                wrong.append(f"{code}.json: {key} is not in en.json")
            elif sorted(re.findall(r"{\w+}", text)) != sorted(re.findall(r"{\w+}", english[key])):
                wrong.append(f"{code}.json: {key} has other placeholders than en.json")
            if missing := {c for c in text if c not in known and c != "\n"}:
                wrong.append(f"{code}.json: {key} has characters that are in no font: {' '.join(sorted(missing))}")
    if wrong:
        print("\n".join(wrong), file=sys.stderr)
        return 1

    names = ", ".join(f"{key}" for key in english)
    pathlib.Path(header).write_text(
        f"{HEAD}\n#pragma once\n\n#include <cstdint>\n\nnamespace {space} {{\n\n"
        f"enum class Text : uint8_t {{ {names} }};\n\n"
        "const char* text(Text t);  // in the language of the display\n\n"
        f"}}  // namespace {space}\n", encoding="utf-8")
    rows = [f"    {{  // {code}\n" + "".join(
        f"        {quoted(texts[code][key]) if key in texts.get(code, {}) else 'nullptr'},\n" for key in english) + "    },\n"
        for code in LANGUAGES if code in texts]
    there = ", ".join(str([c for c in LANGUAGES if c in texts].index(code)) if code in texts else "0" for code in LANGUAGES)
    pathlib.Path(source).write_text(
        f'{HEAD}\n#include "{pathlib.Path(header).name}"\n\n#include "lgal/display/language.h"\n\nnamespace {space} {{\nnamespace {{\n\n'
        f"constexpr const char* kTexts[][{len(english)}] = {{\n{''.join(rows)}}};\n\n"
        f"constexpr uint8_t kRow[] = {{{there}}};  // of each language\n\n}}  // namespace\n\n"
        "const char* text(Text t) {\n"
        "    const char* own = kTexts[kRow[lgal::display::language()]][static_cast<int>(t)];\n"
        "    return own ? own : kTexts[0][static_cast<int>(t)];\n}\n\n"
        f"}}  // namespace {space}\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:5]))
