# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The license list names what the device has, with the texts of the ESP-IDF tree and the
# components, and refuses to leave one out. ESP-IDF and the components are made up here.
import pytest

import third_party_notices as notices

BSD = "BSD license:\n\nRedistribution is permitted.\n\n\nMore text\n"
IDF_FILES = {
    "LICENSE": "Apache License text\n",
    "tools/cmake/version.cmake": "set(IDF_VERSION_MAJOR 6)\nset(IDF_VERSION_MINOR 1)\nset(IDF_VERSION_PATCH 1)\n",
    "components/wpa_supplicant/README": BSD,
    "components/wpa_supplicant/COPYING": "wpa_supplicant\n\nCopyright (c) Jouni Malinen\n",
    "components/freertos/FreeRTOS-Kernel/LICENSE.md": "FreeRTOS MIT text\n",
    "components/lwip/lwip/COPYING": "lwIP BSD text\n",
    "components/http_parser/LICENSE.txt": "/* Copyright Joyent\n * MIT text\n */\n",
    "components/xtensa/include/xtensa/coreasm.h": "/*\n * Copyright (c) Tensilica Inc.\n * THE SOFTWARE.\n */\n",
    "components/esp_libc/COPYING.picolibc": "Picolibc texts\n",
}


def write(root, files):
    for name, content in files.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_text(content)


@pytest.fixture
def tree(repo, tmp_path, monkeypatch):
    write(tmp_path, IDF_FILES)
    write(repo, {"managed_components/espressif__mdns/idf_component.yml": 'version: "1.16.1"\n'})
    monkeypatch.setattr(notices, "IDF", str(tmp_path))
    return repo


def add_web_ui(repo):
    with open(repo / "sdkconfig.defaults", "a") as f:
        f.write('CONFIG_LGAL_WEB_UI_DIR="www"\n')


def test_lists_what_the_device_has(tree):
    notices.main()
    text = (tree / "THIRD-PARTY-NOTICES.txt").read_text()
    assert text.startswith("LGAL Test firmware - license and third-party notices\n====")
    assert "- ESP-IDF (framework, drivers, Wi-Fi/PHY libraries) v6.1.1\n" in text
    assert "- espressif/mdns 1.16.1\n" in text
    assert "FreeRTOS MIT text" in text and "Apache License text" in text
    for absent in ("espressif/mqtt", "littlefs", "Preact", "htm"):
        assert absent not in text


def test_optional_parts(tree):
    write(tree, {
        "managed_components/joltwallet__littlefs/idf_component.yml": "version: 1.20.0\n",
        "managed_components/joltwallet__littlefs/LICENSE": "littlefs port MIT text\n",
        "managed_components/joltwallet__littlefs/src/littlefs/LICENSE.md": "littlefs BSD text\n",
    })
    notices.main()
    text = (tree / "THIRD-PARTY-NOTICES.txt").read_text()
    for present in ("- joltwallet/littlefs (ESP-IDF port) 1.20.0\n", "littlefs port MIT text", "littlefs BSD text"):
        assert present in text
    assert "LVGL" not in text


def test_display(tree):
    write(tree, {
        "managed_components/espressif__cmake_utilities/idf_component.yml": "version: 0.5.3\n",
        "managed_components/espressif__esp_lcd_st7796/idf_component.yml": "version: 1.5.0\n",
        "managed_components/lvgl__lvgl/idf_component.yml": "version: 9.6.1\n",
        "managed_components/lvgl__lvgl/LICENCE.txt": "LVGL MIT text\n",
    })
    notices.main()
    text = (tree / "THIRD-PARTY-NOTICES.txt").read_text()
    for present in ("- LVGL (display) 9.6.1\n", "LVGL MIT text", "- espressif/esp_lcd_st7796 1.5.0\n",
                    "- Inter (font of the display) 4", "Copyright 2016 The Inter Project Authors", "SIL OPEN FONT LICENSE",
                    "- Noto Sans CJK (Chinese font of the display) 2", "Copyright 2014-2019 Adobe"):
        assert present in text
    assert "cmake_utilities" not in text  # not in the image


def test_web_ui(tree):
    """A device with a web UI has the libraries of the core in its image"""
    add_web_ui(tree)
    notices.main()
    text = (tree / "THIRD-PARTY-NOTICES.txt").read_text()
    versions = notices.vendored()
    assert sorted(versions) == ["htm", "preact"]
    assert f"- Preact and preact/hooks (web UI) {versions['preact']}\n" in text
    assert f"- htm (web UI) {versions['htm']}\n" in text
    assert "Copyright (c) 2015-present Jason Miller" in text


@pytest.mark.parametrize("name,content", [
    ("managed_components/acme__widget/idf_component.yml", "version: 1.0.0\n"),
    ("www/vendor/README.md", "| widget.mjs | acme-widget 1.0.0 | dist/widget.mjs |\n"),
])
def test_unknown_part_stops(tree, name, content):
    add_web_ui(tree)
    write(tree, {name: content})
    with pytest.raises(SystemExit, match="acme"):
        notices.main()
    assert not (tree / "THIRD-PARTY-NOTICES.txt").exists()


def test_needs_a_build_first(repo, tree):
    (repo / "managed_components" / "espressif__mdns" / "idf_component.yml").unlink()
    (repo / "managed_components" / "espressif__mdns").rmdir()
    (repo / "managed_components").rmdir()
    with pytest.raises(SystemExit, match="build the firmware"):
        notices.main()
