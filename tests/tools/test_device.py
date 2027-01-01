# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# What the tools read from the files of the device repository.
import subprocess
import sys

import pytest

import device
from conftest import KINDS, TOOLS


def test_reads_the_device_repository():
    assert device.project() == "lgal_test"
    assert device.device_type() == "test"
    assert device.name() == "LGAL Test"


def test_kinds(repo):
    assert device.kinds() == {} and device.hostname("eeff") == "lgal-test-eeff"
    settings = repo / "sdkconfig.defaults"
    settings.write_text(settings.read_text() + KINDS)
    assert device.kinds() == {"ph": "pH", "ec": "EC", "temp": "Temp"}
    assert device.hostname("eeff", "ph") == "lgal-test-ph-eeff"
    settings.write_text('CONFIG_LGAL_DEVICE_KINDS=""\n')
    assert device.kinds() == {}
    settings.unlink()  # the core on its own
    assert device.kinds() == {}


def test_led_active(repo):
    config = repo / "sdkconfig.defaults"
    text = config.read_text(encoding="utf-8")
    assert device.led_active() == "active"  # the default of Kconfig
    for name in ("dosing", ""):
        config.write_text(f'{text}CONFIG_LGAL_LED_ACTIVE_NAME="{name}"\n', encoding="utf-8")
        assert device.led_active() == name


def test_board(repo):
    with (repo / "CMakeLists.txt").open("a") as f:
        f.write('set(BOARD "x1v1" CACHE STRING "Board the firmware is built for, see boards/")\n')
    (repo / "boards").mkdir()
    (repo / "boards" / "x1v1.cmake").write_text('set(LGAL_BOARD_MODEL "LGAL Test 5")\n')
    assert (device.board(), device.model()) == ("x1v1", "LGAL Test 5")


def test_web_ui(repo):
    assert device.web_ui() is None
    (repo / "sdkconfig.defaults").write_text('CONFIG_LGAL_WEB_UI_DIR="components/webui/www"\n')
    assert device.web_ui() == repo / "components" / "webui" / "www"
    (repo / "sdkconfig.defaults").unlink()  # the core on its own
    assert device.web_ui() is None


def test_for_shell_scripts(repo):
    for what, want in (("root", str(repo.resolve())), ("project", "lgal_test"), ("type", "test")):
        r = subprocess.run([sys.executable, str(TOOLS / "device.py"), what], capture_output=True, text=True)
        assert (r.returncode, r.stdout) == (0, want + "\n")


def test_says_what_is_missing(repo):
    (repo / "sdkconfig.defaults").write_text("CONFIG_LGAL_DEVICE_TYPE=\n")
    with pytest.raises(SystemExit, match="CONFIG_LGAL_DEVICE_TYPE"):
        device.device_type()
    (repo / "CMakeLists.txt").unlink()
    with pytest.raises(SystemExit, match="device repository"):
        device.project()
