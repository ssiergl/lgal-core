#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Checks the translations of the web UI against the English texts: those of the core (www/ui), of its
optional parts (optional/<part>/www) and, in a device with a web UI (CONFIG_LGAL_WEB_UI_DIR), those of
the device.

English is defined in the JavaScript sources, in the core with addCore({ en: { 'key': 'text', … } }),
in the device with add({ en: { … } }), every other language in lang/<code>.json beside them. Fails when
  - a key is defined twice in one of them, or in the core and in one of its parts,
  - a language file misses a key or has a key its English texts do not know,
  - a translation uses other placeholders ({n}, {v} …) than the English text,
  - the device replaces a text of the core by one with a placeholder that text does not have,
  - the code calls t('key') with a literal key without an English text.
The texts of a display are in files only, lang/en.json has the English ones: of the core in optional/, of the
device in its components.

    python3 tools/check_translations.py     (in a device: components/lgal_core/tools/…)
"""
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import device  # noqa: E402

CORE_UI = device.CORE / "www" / "ui"
OPTIONAL = device.CORE / "optional"
PLACEHOLDER = re.compile(r"\{(\w+)\}")


def skip_string(src, i):
    """Index after the JS string literal that starts at src[i]."""
    quote = src[i]
    i += 1
    while src[i] != quote:
        i += 2 if src[i] == "\\" else 1
    return i + 1


def add_blocks(src, call):
    """Source text of every object given to add({ … }) or addCore({ … })."""
    for m in re.finditer(rf"\b{call}\(\{{", src):
        i, depth = m.end() - 1, 0
        while True:
            c = src[i]
            if c in "'\"`":
                i = skip_string(src, i)
                continue
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    yield src[m.end() - 1:i + 1]
                    break
            i += 1


def js_string(lit):
    """Value of a simple JS string literal ('…' or "…")."""
    body = lit[1:-1]
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), body)


STR = r"""'(?:\\.|[^'\\])*'|"(?:\\.|[^"\\])*\""""
PAIR = re.compile(r"""(['"])([\w.\-]+)\1\s*:\s*(""" + STR + r"|\[\s*(?:(?:" + STR + r")\s*,?\s*)*\])")


def placeholders(text):
    return set(PLACEHOLDER.findall(" ".join(text) if isinstance(text, list) else text))


def compare(en, code, tr):
    """The errors of one language against the English texts"""
    errors = [f"{code}: missing {k}" for k in sorted(set(en) - set(tr))]
    errors += [f"{code}: unknown key {k}" for k in sorted(set(tr) - set(en))]
    for k in sorted(set(en) & set(tr)):
        if isinstance(en[k], list) or isinstance(tr[k], list):
            if not (isinstance(tr[k], list) and isinstance(en[k], list) and len(tr[k]) == len(en[k])):
                errors.append(f"{code}: {k} must be a list of {len(en[k]) if isinstance(en[k], list) else 0}")
                continue
        a, b = placeholders(en[k]), placeholders(tr[k])
        if a != b:
            errors.append(f"{code}: {k} has placeholders {sorted(b)}, English {sorted(a)}")
    return errors


def check_display(folder):
    """The same as check() for the texts of a display in this folder"""
    texts = {p.stem: json.loads(p.read_text(encoding="utf-8")) for p in sorted(folder.glob("*.json"))}
    en = texts.pop("en")
    return en, list(texts), [e for code, tr in texts.items() for e in compare(en, code, tr)]


def check(ui, call, core=None):
    """Checks the web UI in the folder ui, whose sources define their texts with call(); core: the
    English texts of the core for a device. Returns its English texts, its languages and the errors."""
    en, sources, errors = {}, [], []
    for path in sorted(ui.rglob("*.js")):
        if "vendor" in path.relative_to(ui).parts:
            continue
        name, src = path.relative_to(ui.parent), path.read_text(encoding="utf-8")
        sources.append((name, src))
        for block in add_blocks(src, call):
            for m in PAIR.finditer(block):
                key, v = m.group(2), m.group(3)
                if key in en:
                    errors.append(f"{name}: key {key} defined twice")
                en[key] = [js_string(s) for s in re.findall(STR, v)] if v.startswith("[") else js_string(v)
    if not en:
        errors.append(f"{ui.name}: no English texts found: the parser no longer matches the sources")
    core = core or {}
    for k in sorted(set(en) & set(core)):
        if extra := placeholders(en[k]) - placeholders(core[k]):
            errors.append(f"{k}: the text of the core has no placeholder {sorted(extra)}")

    languages = sorted((ui / "lang").glob("*.json"))
    for path in languages:
        errors += compare(en, path.stem, json.loads(path.read_text(encoding="utf-8")))

    for name, src in sources:
        for m in re.finditer(r"\bt\((['\"])([\w.\-]+)\1\s*[,)]", src):
            if m.group(2) not in en and m.group(2) not in core:
                errors.append(f"{name}:{src.count(chr(10), 0, m.start()) + 1}: t('{m.group(2)}') has no English text")
    return en, [p.stem for p in languages], errors


def main():
    parts = [("core", *check(CORE_UI, "addCore"))]
    core = dict(parts[0][1])
    for folder in sorted(OPTIONAL.glob("*/www")):
        en, languages, errors = check(folder, "addCore", core)
        errors += [f"key {k} defined twice, also in the core" for k in sorted(set(en) & set(core))]
        parts.append((f"{folder.parent.name} (web UI)", en, languages, errors))
        core.update(en)
    if own := device.web_ui():
        parts.append((device.name(), *check(own, "add", core)))
    for english in sorted([*OPTIONAL.glob("*/lang/en.json"), *device.ROOT.glob("components/*/lang/en.json")]):
        parts.append((english.parts[-3], *check_display(english.parent)))
    failed = False
    for name, en, languages, errors in parts:
        for e in errors:
            print(f"{name}: {e}")
        print(f"{name}: {len(en)} strings, {len(languages)} languages, {len(errors)} problems")
        failed = failed or bool(errors)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
