# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# What the tools read from the files of the device repository.
import subprocess
import sys

import pytest

import device
from conftest import TOOLS


def test_reads_the_device_repository():
    assert device.project() == "lgal_test"
    assert device.device_type() == "test"
    assert device.name() == "LGAL Test"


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
