# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Tests of the Python tools in tools/ (pytest):  python3 -m pytest tests/tools
# Every test runs against a device repository made up for it, never against the one the core
# happens to be checked out in.
import pathlib
import sys

import pytest

TOOLS = pathlib.Path(__file__).resolve().parents[2] / "tools"
sys.path.insert(0, str(TOOLS))

import device  # noqa: E402

PARTITIONS = """# Name,   Type, SubType, Offset,   Size
nvs,        data, nvs,      0x9000,   0x10000
fctry,      data, nvs,      0x1C000,  0x4000
ota_0,      app,  ota_0,    0x20000,  0x100000
"""


KINDS = 'CONFIG_LGAL_DEVICE_KINDS="ph=pH,ec=EC,temp=Temp"\n'  # of a device that is built in several


@pytest.fixture(autouse=True)
def repo(tmp_path_factory, monkeypatch):
    root = tmp_path_factory.mktemp("device")
    (root / "CMakeLists.txt").write_text("cmake_minimum_required(VERSION 3.22)\nproject(lgal_test)\n")
    (root / "sdkconfig.defaults").write_text('CONFIG_IDF_TARGET="esp32s3"\nCONFIG_LGAL_DEVICE_TYPE="test"\n')
    (root / "partitions.csv").write_text(PARTITIONS)
    monkeypatch.setattr(device, "ROOT", root)
    monkeypatch.setenv("LGAL_DEVICE_ROOT", str(root))  # for tools started as a process
    return root


@pytest.fixture
def kinds(repo):
    """The same repository, of a device in several kinds."""
    with (repo / "sdkconfig.defaults").open("a") as f:
        f.write(KINDS)
