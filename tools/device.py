#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""The device repository the tools in this folder work for: the one that holds the core as
components/lgal_core, or the folder in LGAL_DEVICE_ROOT.

What differs from device to device is read from its own files, so that no tool has to know a
device: the name of the firmware image from project() in CMakeLists.txt, the device type of the
host name from CONFIG_LGAL_DEVICE_TYPE and the folder of the web UI from CONFIG_LGAL_WEB_UI_DIR in
sdkconfig.defaults.

Usage: device.py root|project|type     (for shell scripts)
"""
import os
import pathlib
import re
import sys

CORE = pathlib.Path(__file__).resolve().parents[1]


def _root() -> pathlib.Path:
    if named := os.environ.get("LGAL_DEVICE_ROOT"):
        return pathlib.Path(named).resolve()
    # a core checked out on its own belongs to no device: its own folder, where project() then says so
    return CORE.parents[1] if CORE.parent.name == "components" else CORE


ROOT = _root()


def _read(name, pattern):
    path = ROOT / name
    if not path.is_file():
        sys.exit(f"{path} is missing: the tools need a device repository with the core in components/lgal_core")
    m = re.search(pattern, path.read_text(encoding="utf-8"), re.M)
    if not m:
        sys.exit(f"{path}: no line matches {pattern}")
    return m[1]


def project() -> str:
    """Project name, also the name of the firmware image: "lgal_doser"."""
    return _read("CMakeLists.txt", r"^\s*project\(\s*(\w+)")


def name() -> str:
    """Name of the device as people write it: "LGAL Doser"."""
    return " ".join(w.upper() if w == "lgal" else w.capitalize() for w in project().split("_"))


def device_type() -> str:
    """Device type in host names and MQTT topics: "doser"."""
    return _read("sdkconfig.defaults", r'^CONFIG_LGAL_DEVICE_TYPE="([^"]+)"')


def web_ui() -> pathlib.Path | None:
    """Folder of the web UI of the device, None for one without (and for a core on its own)."""
    path = ROOT / "sdkconfig.defaults"
    if not path.is_file():
        return None
    m = re.search(r'^CONFIG_LGAL_WEB_UI_DIR="([^"]+)"', path.read_text(encoding="utf-8"), re.M)
    return ROOT / m[1] if m else None


if __name__ == "__main__":
    known = {"root": lambda: ROOT, "project": project, "type": device_type}
    if len(sys.argv) != 2 or sys.argv[1] not in known:
        sys.exit(__doc__)
    print(known[sys.argv[1]]())
