#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Mock of the test device: what main/main.cpp adds to the core, added to the mock of the core
(tools/mock/server.py). The browser tests of the core use it, and it shows how a device does this.

Usage: mock.py [port]
"""
import os
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
os.environ.setdefault("LGAL_DEVICE_ROOT", str(HERE))  # only needed here: a device has the core in components/lgal_core
sys.path.append(str(HERE.parents[1] / "tools/mock"))
import params  # noqa: E402
import server  # noqa: E402


class Test(server.Device):
    display = True
    texts = (HERE / "main/texts.js").read_text(encoding="utf-8")

    def __init__(self):
        super().__init__()
        self.work = False
        self.messages = {"busy": self.on_busy}

    def on_busy(self, client, message, reply):
        if not isinstance(message.get("on"), bool):
            return "invalid_param"
        self.work = reply["busy"] = message["on"]
        return None

    def live(self):
        return {"uptime_s": server.sys_mock.uptime(), "busy": self.work}

    def info(self):
        return {"busy": self.work}

    def busy(self):
        return "busy" if self.work else None

    def stop(self):
        self.work = False

    def route(self, h, method, path, q, body):
        if (method, path) != ("GET", "/api/v1/sample"):
            return False
        h.send(200, {"name": q.get("name", "sample"), "renamed": "name" in q, "level": params.whole(q, "level", 0, 2, 1),
                     "ml": params.decimal(q, "ml", 0.001, 1000, 1), "on": params.word(q, "state", ("on", "off"), "on") == "on",
                     "raw": "raw" in q})
        return True


if __name__ == "__main__":
    server.serve(Test())
