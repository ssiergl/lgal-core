# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# The contract of tests/tools/api_contract.py for the device of tests/firmware, and what this device adds
# itself (main/main.cpp).
import pathlib

import pytest

pytest.register_assert_rewrite("api_contract")
import api_contract  # noqa: E402
from api_contract import *  # noqa: E402, F403 - the tests every device takes over

FIRMWARE = pathlib.Path(__file__).resolve().parents[1] / "firmware"


@pytest.fixture(scope="module")
def contract():
    return api_contract.Contract(FIRMWARE, FIRMWARE / "mock.py")


def test_sample(mock):
    assert mock.json("GET", "/api/v1/sample") == (200, {"name": "sample", "renamed": False, "level": 1, "ml": 1, "on": True, "raw": False})
    status, sample = mock.json("GET", "/api/v1/sample?name=x&level=2&ml=2.5&state=off&raw")
    assert (status, sample) == (200, {"name": "x", "renamed": True, "level": 2, "ml": 2.5, "on": False, "raw": True})
    assert api_contract.refused(mock, {"GET /api/v1/sample": ("level=3", "level=x", "level=", "ml=0", "ml=1001", "state=maybe")}) == []


def test_display(mock):
    path, night = "/api/v1/system/display", {"enabled": False, "start": "22:00", "end": "07:00", "brightness": 5}
    assert mock.json("GET", "/api/v1/system/info")[1]["display"] is True
    assert mock.json("GET", path) == (200, {"brightness": 25, "shown": 25, "night": {**night, "active": False}})
    for wrong, name in (({"brightness": 4}, "brightness"), ({"brightness": "9"}, "brightness"), ({"night": {"end": "7:00"}}, "night.end"),
                        ({"night": {"enabled": True, "start": "07:00"}}, "night.end"), ({"night": {"brightness": 101}}, "night.brightness")):
        assert mock.json("PUT", path, wrong)[1]["error"] == {"code": "invalid_param", "message": name, "field": name}
    # what is missing stays as it is; for a whole day it is night
    status, answer = mock.json("PUT", path, {"night": {"enabled": True, "start": "00:00", "end": "23:59"}})
    assert (status, answer["brightness"], answer["shown"]) == (200, 25, 5 if answer["night"]["active"] else 25)
    assert mock.json("PUT", path, {"brightness": 50, "night": night})[1] == {"brightness": 50, "shown": 50, "night": {**night, "active": False}}
    assert mock.code("PUT", path, {"brightness": 25}) == 200


def test_web_files_of_the_display(mock):
    """Its card and the texts of it are only in the web UI of a device that has one"""
    with api_contract.Contract(FIRMWARE, FIRMWARE.parents[1] / "tools/mock/server.py").running() as plain:
        for client, has in ((mock, True), (plain, False)):
            assert client.json("GET", "/api/v1/system/info")[1].get("display", False) is has
            assert client.call("GET", "/ui/core/views/display.js")[0] == (200 if has else 404)
            texts = client.json("GET", "/ui/core/lang/de.json")[1]
            assert ("dp.title" in texts) is has and "set.title" in texts


def test_busy(contract):
    with contract.running(MOCK_STRICT_AUTH="1") as browser:
        app = api_contract.Client(browser.port)
        with api_contract.WebSocket(app, browser.key("read")) as ws:
            assert ws.ask({"type": "busy", "id": 1, "on": True}) == {"type": "busy", "id": 1, "ok": False, "error": "key_not_allowed"}
        with api_contract.WebSocket(browser) as ws:
            assert ws.status()["busy"] is False
            assert ws.ask({"type": "busy", "id": 2}) == {"type": "busy", "id": 2, "ok": False, "error": "invalid_param"}
            assert ws.ask({"type": "busy", "id": 3, "on": True}) == {"type": "busy", "id": 3, "busy": True, "ok": True}
            while not ws.status()["busy"]:
                pass
        # an update waits until the device has finished
        assert browser.code("POST", "/api/v1/ota/release/install") == "busy"
