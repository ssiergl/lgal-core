# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The size check reads the slot from the partition table the build used and the image named after
# the project.
import subprocess
import sys

import pytest

from conftest import TOOLS


@pytest.fixture
def build(repo):
    folder = repo / "build-t1v1-N8R8"
    folder.mkdir()
    (folder / "sdkconfig").write_text('CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"\n')
    return folder


@pytest.mark.parametrize("size,args,rc", [
    (0x100000 * 85 // 100, [], 0), (0x100000 * 86 // 100, [], 1), (0x100000 * 86 // 100, ["--limit", "90"], 0)])
def test_limit(build, size, args, rc):
    (build / "lgal_test.bin").write_bytes(b"\xff" * size)
    r = subprocess.run([sys.executable, str(TOOLS / "check_image_size.py"), str(build), *args],
                       capture_output=True, text=True)
    assert r.returncode == rc, r.stdout + r.stderr
    assert f"{size} of {0x100000} bytes (partitions.csv, ota_0)" in r.stdout


def test_table_without_a_slot(build, repo):
    (repo / "partitions.csv").write_text("factory, app, factory, 0x10000, 0x100000\n")
    r = subprocess.run([sys.executable, str(TOOLS / "check_image_size.py"), str(build)], capture_output=True, text=True)
    assert r.returncode != 0 and "no ota_0" in r.stderr
