#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Writes THIRD-PARTY-NOTICES.txt of the device repository from the license files of the
components that end up in its firmware image.

The texts are copied from the local ESP-IDF tree ($IDF_PATH), the managed components of the device,
the fonts of a display (optional/lgal_display) and, when it has a web UI, the vendored web libraries
(www/ui/vendor of the core, vendor/ in the folder of its own web UI), so nothing is typed by hand.
The list below names every part the LG Aquatic Life devices use, a device gets those it has. A
component the list does not know stops the tool, so no license is forgotten.

Build the firmware once before (managed_components/), run the tool again after an update of
ESP-IDF or of a component and commit the result:

  source ~/esp/esp-idf-v6.1.1/export.sh   # sets IDF_PATH
  python3 tools/third_party_notices.py
"""
import os
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import device  # noqa: E402

IDF = os.environ.get("IDF_PATH", "")

HEADER = """\
Copyright (C) 2026 Lars Greiss / LG Aquatic Life

This program is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 3 of the License, or (at your option)
any later version. It is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License (file
LICENSE in the source repository, licenses/gpl-3.0.txt in the web UI) for
more details.

Additional permission under GNU GPL version 3 section 7: if you modify this
Program, or any covered work, by linking or combining it with the binary-only
libraries that Espressif Systems ships with ESP-IDF for its chips (Wi-Fi,
PHY, coexistence, Bluetooth and ROM code), the licensors of this Program
grant you additional permission to convey the resulting work. Corresponding
Source for a non-source form of such a combination shall not include the
source code for the parts of those libraries that Espressif does not publish.

The firmware contains the following third-party software. Each part keeps
its own license; all of them allow use in a GPLv3 program. The full license
texts follow the list.

"""

APACHE = "Apache-2.0"
ESPRESSIF = "Espressif Systems (Shanghai) CO LTD"


def idf(*p):
    return os.path.join(IDF, "components", *p)


def mc(*p):
    return os.path.join(device.ROOT, "managed_components", *p)


def vendor(*p):
    return os.path.join(device.CORE, "www", "ui", "vendor", *p)


def component_version(name):
    with open(mc(name, "idf_component.yml"), encoding="utf-8") as f:
        m = re.search(r"^version:\s*\"?([^\"\s]+)", f.read(), re.M)
    return m.group(1) if m else "?"


def vendored():
    """Versions of the vendored web libraries by package, from the tables in their READMEs: those of
    the core for a device with a web UI and those it adds."""
    ui, found = device.web_ui(), {}
    for readme in (vendor("README.md"), ui / "vendor" / "README.md") if ui else ():
        if os.path.isfile(readme):
            with open(readme, encoding="utf-8") as f:
                found.update(re.findall(r"^\|[^|]+\| ([\w@/.-]+) ([0-9][^ |]*) \|", f.read(), re.M))
    return found


def header_comment(path, last_line):
    """License block of a source file header, without comment markers."""
    out = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = re.sub(r"^\s*/?\*+/?\s?", "", line.rstrip()).rstrip()
            if line.startswith("Copyright") or out:
                out.append(line)
            if out and last_line in line:
                break
    return "\n".join(out)


def text(path):
    with open(path, encoding="utf-8") as f:
        return f.read().strip("\n")


def collect(idf_ver):
    """(name, version, license, copyright, license text or None for Apache-2.0) of every part."""
    components = {n for n in os.listdir(mc()) if os.path.isdir(mc(n))}
    libraries = vendored()

    # Generic BSD-3-Clause terms ("the above-listed copyright holder(s)"), for
    # parts whose files carry only an SPDX tag (TLSF, MQTT encoder)
    with open(idf("wpa_supplicant", "README"), encoding="utf-8") as f:
        bsd3 = f.read().split("BSD license:\n\n", 1)[1].split("\n\n\n")[0].strip("\n")

    known = set()

    def managed(folder, name, lic, holder, body=None, version=None):
        known.add(folder)
        if folder in components:
            parts.append((name, version or component_version(folder), lic, holder, body and body()))

    def library(package, name, lic, holder, body=None):
        known.add(package)
        if package in libraries:
            parts.append((name, libraries[package], lic, holder, body and body()))

    parts = [
        ("ESP-IDF (framework, drivers, Wi-Fi/PHY libraries)", idf_ver, APACHE, ESPRESSIF, None),
        ("Mbed TLS (in ESP-IDF)", idf_ver, APACHE, "ARM Limited and the Mbed TLS contributors", None),
    ]
    known.add("espressif__cmake_utilities")  # only takes part in the build
    managed("espressif__esp_lcd_st7796", "espressif/esp_lcd_st7796", APACHE, ESPRESSIF)
    managed("espressif__mdns", "espressif/mdns", APACHE, ESPRESSIF)
    managed("espressif__mqtt", "espressif/mqtt", APACHE, ESPRESSIF)
    managed("espressif__w5500", "espressif/w5500", APACHE, ESPRESSIF)
    managed("espressif__wiznet_common", "espressif/wiznet_common", APACHE, ESPRESSIF)
    library("htm", "htm (web UI)", APACHE, "Google Inc.")
    managed("espressif__mqtt", "MQTT message encoder (in espressif/mqtt)", "BSD-3-Clause", "Stephen Robinson",
            lambda: "Copyright (c) 2014 Stephen Robinson\nAll rights reserved.\n\n" + bsd3)
    parts += [
        ("FreeRTOS kernel (in ESP-IDF)", idf_ver, "MIT", "Amazon.com, Inc. or its affiliates",
         "Copyright (C) 2017 Amazon.com, Inc. or its affiliates\n\n"
         + text(idf("freertos", "FreeRTOS-Kernel", "LICENSE.md"))),
        ("lwIP TCP/IP stack (in ESP-IDF)", idf_ver, "BSD-3-Clause", "Swedish Institute of Computer Science",
         text(idf("lwip", "lwip", "COPYING"))),
        ("wpa_supplicant (in ESP-IDF)", idf_ver, "BSD-3-Clause", "Jouni Malinen and contributors",
         text(idf("wpa_supplicant", "COPYING")).split("\n\n")[1] + "\n\n" + bsd3),
        ("TLSF allocator (in ESP-IDF)", idf_ver, "BSD-3-Clause", "Matthew Conte",
         "Copyright (c) 2006-2016 Matthew Conte\nAll rights reserved.\n\n" + bsd3),
        ("HTTP parser (in ESP-IDF)", idf_ver, "MIT", "Igor Sysoev, Joyent, Inc. and other Node contributors",
         "\n".join(l[3:] if l.startswith(" * ") else l.lstrip(" /*")
                   for l in text(idf("http_parser", "LICENSE.txt")).splitlines()).strip()),
        ("Xtensa HAL headers (in ESP-IDF)", idf_ver, "MIT", "Tensilica Inc.",
         header_comment(idf("xtensa", "include", "xtensa", "coreasm.h"), "SOFTWARE.")),
        ("Picolibc C library (in ESP-IDF toolchain)", idf_ver, "BSD and others, see below",
         "Keith Packard, The Newlib Project and others", text(idf("esp_libc", "COPYING.picolibc"))),
        ("GCC runtime (libstdc++, libgcc)", "", "GPL-3.0 with GCC Runtime Library Exception", "Free Software Foundation",
         "Covered by the GCC Runtime Library Exception 3.1; no notice is required for the compiled program."),
    ]
    managed("joltwallet__littlefs", "joltwallet/littlefs (ESP-IDF port)", "MIT", "Brian Pugh",
            lambda: text(mc("joltwallet__littlefs", "LICENSE")))
    managed("joltwallet__littlefs", "littlefs", "BSD-3-Clause", "The littlefs authors, Arm Limited",
            lambda: text(mc("joltwallet__littlefs", "src", "littlefs", "LICENSE.md")), "(in joltwallet/littlefs)")
    managed("lvgl__lvgl", "LVGL (display)", "MIT", "LVGL Kft", lambda: text(mc("lvgl__lvgl", "LICENCE.txt")))
    fonts = os.path.join(device.CORE, "optional", "lgal_display", "src", "fonts")
    managed("lvgl__lvgl", "Inter (font of the display)", "OFL-1.1", "The Inter Project Authors",
            lambda: text(os.path.join(fonts, "OFL-Inter.txt")), "4.001")
    managed("lvgl__lvgl", "Noto Sans CJK (Chinese font of the display)", "OFL-1.1", "Adobe",
            lambda: text(os.path.join(fonts, "OFL-NotoSansCJK.txt")), "2.001")
    library("preact", "Preact and preact/hooks (web UI)", "MIT", "Jason Miller", lambda: text(vendor("LICENSE-preact")))

    if missing := sorted((components | set(libraries)) - known):
        sys.exit(f"no license entry for {', '.join(missing)}: add it to {pathlib.Path(__file__).name}")
    return parts


def main():
    if not os.path.isfile(os.path.join(IDF, "LICENSE")):
        sys.exit("IDF_PATH is not set or not an ESP-IDF tree (source export.sh first)")
    if not os.path.isdir(mc()):
        sys.exit(f"{mc()} is missing: build the firmware once first")
    with open(os.path.join(IDF, "tools", "cmake", "version.cmake"), encoding="utf-8") as f:
        idf_ver = "v" + ".".join(re.findall(r"IDF_VERSION_\w+ (\d+)", f.read()))
    parts = collect(idf_ver)

    title = f"{device.name()} firmware - license and third-party notices"
    out = [f"{title}\n{'=' * len(title)}\n\n{HEADER}"]
    for name, ver, lic, holder, _ in parts:
        out.append(f"- {name}{' ' + ver if ver else ''}\n  License: {lic}\n  Copyright: {holder}\n")
    rule = "\n" + "=" * 77 + "\n"
    for name, _, lic, _, body in parts:
        if body is not None:
            out.append(f"{rule}{name} - {lic}{rule}\n{body}\n")
    out.append(f"{rule}Apache License 2.0 - for "
               + ", ".join(n for n, _, l, _, b in parts if l == APACHE and b is None) + rule + "\n"
               + text(os.path.join(IDF, "LICENSE")) + "\n")
    data = "\n".join(out).replace("\r\n", "\n")
    data = re.sub(r"[ \t]+\n", "\n", data)
    (device.ROOT / "THIRD-PARTY-NOTICES.txt").write_text(data, encoding="utf-8")
    print(f"THIRD-PARTY-NOTICES.txt: {len(parts)} components, {len(data)} bytes")


if __name__ == "__main__":
    main()
