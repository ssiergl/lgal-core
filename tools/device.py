#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""The device repository the tools in this folder work for: the one that holds the core as
components/lgal_core, or the folder in LGAL_DEVICE_ROOT.

What differs from device to device is read from its own files, so that no tool has to know a
device: the name of the firmware image from project() in CMakeLists.txt, the device type of the
host name from CONFIG_LGAL_DEVICE_TYPE, the kinds of the device from CONFIG_LGAL_DEVICE_KINDS, the name
of the LED state at work from CONFIG_LGAL_LED_ACTIVE_NAME and the folder of the web UI from
CONFIG_LGAL_WEB_UI_DIR in sdkconfig.defaults, the model name from boards/.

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


def _optional(key: str, default: str = "") -> str:
    """Value of a text option in sdkconfig.defaults, the default when it is not set (and for a core on its own)."""
    path = ROOT / "sdkconfig.defaults"
    if not path.is_file():
        return default
    m = re.search(rf'^{key}="([^"]*)"', path.read_text(encoding="utf-8"), re.M)
    return m[1] if m else default


def kinds() -> dict[str, str]:
    """Kinds the device is built in, id and text: {"ph": "pH", "ec": "EC"}, {} for a device without."""
    listed = _optional("CONFIG_LGAL_DEVICE_KINDS")
    return dict(one.split("=", 1) for one in listed.split(",")) if listed else {}


def hostname(short_id: str, kind: str = "") -> str:
    """Factory host name of a device, as in lgal::devname::factory_host: "lgal-meter-ph-eeff"."""
    return "-".join(part for part in ("lgal", device_type(), kind, short_id) if part)


def led_active() -> str:
    """Name of the LED state while the device is at work: "dosing", "" for a device without that state."""
    return _optional("CONFIG_LGAL_LED_ACTIVE_NAME", "active")


def board() -> str:
    """Board the firmware is built for when none is named: "d5v1"."""
    return _read("CMakeLists.txt", r'^\s*set\(\s*BOARD\s+"(\w+)"')


def model() -> str:
    """Model name of that board: "LGAL Doser 5"."""
    return _read(f"boards/{board()}.cmake", r'^\s*set\(\s*LGAL_BOARD_MODEL\s+"([^"]+)"')


def web_ui() -> pathlib.Path | None:
    """Folder of the web UI of the device, None for one without (and for a core on its own)."""
    folder = _optional("CONFIG_LGAL_WEB_UI_DIR")
    return ROOT / folder if folder else None


if __name__ == "__main__":
    known = {"root": lambda: ROOT, "project": project, "type": device_type}
    if len(sys.argv) != 2 or sys.argv[1] not in known:
        sys.exit(__doc__)
    print(known[sys.argv[1]]())
