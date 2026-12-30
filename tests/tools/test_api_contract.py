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
