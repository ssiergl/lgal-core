# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Upload over the network against a simulated device: it takes the image, restarts from the other
# partition (its sessions are gone then) and reports the new version.
import http.server
import json
import sys
import threading

import pytest

import ota_upload


class FakeDevice(http.server.BaseHTTPRequestHandler):
    state = {}

    def answer(self, code, body, cookie=None):
        self.send_response(code)
        if cookie:
            self.send_header("Set-Cookie", cookie + "; HttpOnly; Path=/")
        self.end_headers()
        self.wfile.write(json.dumps(body).encode())

    def signed_in(self):
        s = self.state
        return self.headers.get("X-API-Key") == "lgal_test" or self.headers.get("Cookie") == f"session={s['boots']}"

    def do_GET(self):
        s = self.state
        if not self.signed_in():
            return self.answer(401, {"error": "unauthorized"})
        old = s["image"] is None or s["rolled_back"]
        self.answer(200, {"device": {"hostname": "lgal-test-e4f5"},
                          "firmware": {"version": "0.1.0" if old else "0.2.0", "ota_state": "pending",
                                       "partition": "ota_0" if old else "ota_1"}})

    def do_POST(self):
        s = self.state
        data = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/api/v1/auth/login":
            if json.loads(data) != {"password": "test-admin-pw"}:
                return self.answer(401, {"error": "wrong_password"})
            return self.answer(200, {}, cookie=f"session={s['boots']}")
        if not self.signed_in():
            return self.answer(401, {"error": "unauthorized"})
        s["image"] = data
        s["boots"] += 1
        self.answer(200, {"status": "rebooting"})

    def log_message(self, *args):
        pass


@pytest.fixture
def host(repo, monkeypatch):
    (repo / "build").mkdir()
    (repo / "build" / "lgal_test.bin").write_bytes(b"image" * 100)
    FakeDevice.state = {"image": None, "boots": 1, "rolled_back": False}
    server = http.server.HTTPServer(("127.0.0.1", 0), FakeDevice)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    monkeypatch.setattr(ota_upload.time, "sleep", lambda s: None)
    for name in ("LGAL_API_KEY", "LGAL_PASSWORD"):
        monkeypatch.delenv(name, raising=False)
    yield f"127.0.0.1:{server.server_port}"
    server.shutdown()
    server.server_close()


def upload(monkeypatch, *args):
    monkeypatch.setattr(sys, "argv", ["ota_upload.py", *args])
    ota_upload.main()


@pytest.mark.parametrize("login", [("--key", "lgal_test"), ("--password", "test-admin-pw")])
def test_uploads_the_last_build(host, monkeypatch, capsys, login):
    upload(monkeypatch, host, *login)
    assert FakeDevice.state["image"] == b"image" * 100
    assert "firmware 0.2.0 (ota_1" in capsys.readouterr().out


@pytest.mark.parametrize("args,prompt,typed", [
    ([], "password", "test-admin-pw"),
    (["--password"], "password", "test-admin-pw"),
    (["--key"], "API key", "lgal_test"),
])
def test_asks_for_the_login(host, monkeypatch, capsys, args, prompt, typed):
    asked = []
    monkeypatch.setattr(ota_upload.getpass, "getpass", lambda text: asked.append(text) or typed)
    monkeypatch.setattr(sys.stdin, "isatty", lambda: True, raising=False)
    upload(monkeypatch, host, *args)
    assert FakeDevice.state["image"] == b"image" * 100
    assert len(asked) == 1 and prompt in asked[0]
    assert typed not in capsys.readouterr().out


@pytest.mark.parametrize("name,value", [("LGAL_API_KEY", "lgal_test"), ("LGAL_PASSWORD", "test-admin-pw")])
def test_takes_the_login_from_the_environment(host, monkeypatch, name, value):
    monkeypatch.setenv(name, value)
    upload(monkeypatch, host)
    assert FakeDevice.state["image"] == b"image" * 100


def test_an_option_goes_before_the_environment(host, monkeypatch):
    monkeypatch.setenv("LGAL_API_KEY", "lgal_of_another_device")
    upload(monkeypatch, host, "--password", "test-admin-pw")
    assert FakeDevice.state["image"] == b"image" * 100


def test_takes_a_named_image(host, monkeypatch, tmp_path):
    (tmp_path / "other.bin").write_bytes(b"other")
    upload(monkeypatch, host, "--key", "lgal_test", "--bin", str(tmp_path / "other.bin"))
    assert FakeDevice.state["image"] == b"other"


def test_reports_a_rollback(host, monkeypatch):
    FakeDevice.state["rolled_back"] = True
    with pytest.raises(SystemExit) as e:
        upload(monkeypatch, host, "--key", "lgal_test")
    assert e.value.code == 1


def test_wrong_or_missing_login(host, monkeypatch):
    with pytest.raises(SystemExit, match="Login failed"):
        upload(monkeypatch, host, "--password", "wrong")
    with pytest.raises(SystemExit, match="Login missing"):
        upload(monkeypatch, host)
    assert FakeDevice.state["image"] is None
