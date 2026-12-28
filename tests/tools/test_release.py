# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# release.sh with a simulated idf.py: every board and module variant of the device repository
# gets its files, named after the project, and one entry in the manifest.
import json
import os
import subprocess

import pytest

from conftest import TOOLS

FAKE_IDF = """#!/usr/bin/env python3
import pathlib, sys
args = sys.argv[1:]
opt = dict(a[2:].split("=", 1) for a in args if a.startswith("-D"))
build = pathlib.Path(args[args.index("-B") + 1])
if args[-1] == "build":
    build.mkdir()
    (build / "sdkconfig").write_text('CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"\\n')
    (build / "lgal_test.bin").write_text(f"{opt['BOARD']} {opt['VARIANT']}")
else:
    pathlib.Path(args[args.index("-o") + 1]).write_text("full")
"""


@pytest.fixture
def device_repo(repo, tmp_path, monkeypatch):
    for name in ("boards/t1v1.cmake", "boards/t2v1.cmake", "variants/N8R8.defaults", "variants/N16R8.defaults",
                 "variants/N32R8.defaults", "LICENSE", "THIRD-PARTY-NOTICES.txt"):
        (repo / name).parent.mkdir(exist_ok=True)
        (repo / name).write_text("x\n")
    (repo / "version.txt").write_text("0.2.0\n")
    (tmp_path / "bin").mkdir()
    (tmp_path / "bin" / "idf.py").write_text(FAKE_IDF)
    (tmp_path / "bin" / "idf.py").chmod(0o755)
    (tmp_path / "bin" / "python").write_text("#!/bin/sh\nexit 1\n")  # esp-idf-sbom not installed
    (tmp_path / "bin" / "python").chmod(0o755)
    monkeypatch.setenv("PATH", f"{tmp_path / 'bin'}:{os.environ['PATH']}")
    for name in ("GITHUB_ACTIONS", "BOARDS", "VARIANTS", "NOTES"):
        monkeypatch.delenv(name, raising=False)
    return repo


def release(tool, **env):
    return subprocess.run(["sh", str(tool)], cwd="/", capture_output=True, text=True, env={**os.environ, **env})


def test_all_boards_and_variants(device_repo):
    r = release(TOOLS / "release.sh", NOTES="https://example.com/v0.2.0")
    assert r.returncode == 0, r.stdout + r.stderr
    dist = device_repo / "dist"
    doc = json.loads((dist / "manifest.json").read_text())
    assert doc["version"] == "0.2.0" and doc["notes"] == "https://example.com/v0.2.0"
    builds = [(b["board"], b["variant"]) for b in doc["builds"]]
    assert builds == [(b, v) for b in ("t1v1", "t2v1") for v in ("N8R8", "N16R8", "N32R8")]
    for board, variant in builds:
        name = f"lgal_test-0.2.0-{board}-{variant}"
        assert (dist / f"{name}.bin").read_text() == f"{board} {variant}"
        assert (dist / f"{name}-full.bin").exists()
    assert (dist / "LICENSE").exists() and (dist / "THIRD-PARTY-NOTICES.txt").exists()


def test_only_some_and_through_a_link(device_repo, tmp_path):
    (tmp_path / "release.sh").symlink_to(TOOLS / "release.sh")
    (device_repo / "dist").mkdir()
    (device_repo / "dist" / "old.bin").write_text("old")
    r = release(tmp_path / "release.sh", BOARDS="t2v1", VARIANTS="N16R8")
    assert r.returncode == 0, r.stdout + r.stderr
    assert sorted(p.name for p in (device_repo / "dist").iterdir()) == [
        "LICENSE", "THIRD-PARTY-NOTICES.txt", "lgal_test-0.2.0-t2v1-N16R8-full.bin", "lgal_test-0.2.0-t2v1-N16R8.bin",
        "manifest.json"]
