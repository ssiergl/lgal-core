# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Contract between the firmware of a device, its web pages and its mock (tools/mock): the browser tests
run against the mock only, so a mock that drifts from the firmware lets them pass while the device
fails. These tests read the routes, field names and error codes from the firmware sources and check
the pages and the mock against them:

  - every API path and method the pages call exists in the firmware,
  - the mock answers every firmware route (not with "no such route"),
  - the mock knows no API path the firmware does not have,
  - every field the mock answers and every error code it sends is a name the firmware uses,
  - every API route asks for the sign-in, in the firmware and in the mock, and both want the same access
    of an API key for it.

The check of the names is loose on purpose (the name occurs in the firmware as a string), but it
catches a renamed or invented field. The WebSocket gets the same check for its status message and its
replies.

A device runs them for its own API as well. Its tests/tools/test_api_contract.py names the device and
its mock and takes the tests over; test_api_contract.py in this folder does it for tests/firmware:

  sys.path.append(".../components/lgal_core/tests/tools")
  pytest.register_assert_rewrite("api_contract")
  import api_contract
  from api_contract import *

  @pytest.fixture(scope="module")
  def contract():
      return api_contract.Contract(ROOT, ROOT / "tools/mock/tank.py")
"""
import base64
import contextlib
import http.cookiejar
import json
import os
import pathlib
import re
import socket
import struct
import subprocess
import sys
import urllib.error
import urllib.request

import pytest

CORE = pathlib.Path(__file__).resolve().parents[2]
ACCESS = ("read", "control", "full")  # of an API key, each step including the ones before it

# http::route(server, "/path", HTTP_GET, fn) and reg(server, ...); the handlers of raw data set uri/method/handler
ROUTE = re.compile(r'\b(?:route|reg)\(\s*server,\s*"([^"]+)",\s*HTTP_([A-Z]+),\s*(\w+)|'
                   r'\.uri\s*=\s*"([^"]+)";\s*\w+\.method\s*=\s*HTTP_([A-Z]+);\s*\w+\.handler\s*=\s*(\w+)')
PATH = r"""['"`](api/v1/[^'"`?$\s]*)"""  # in the pages, relative to their start page


def _read(paths):
    return "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in paths)


def _routes(text):
    """(path, method, handler) of every route a source file registers"""
    return [m[:3] if m[0] else m[3:] for m in ROUTE.findall(text)]


class Contract:
    """The three sides of one device. root: its folder; mock: the script that starts its mock; query:
    parameters a route needs to answer (path -> "?tank=1")"""

    def __init__(self, root, mock, query=None):
        self.root, self.script, self.query = pathlib.Path(root), pathlib.Path(mock), query or {}
        # with the optional parts of the core: the pages only ask for what the device has (/api/v1/system/info)
        folders = [CORE / "src", CORE / "include", *sorted(CORE.glob("optional/*/src")), self.root / "main",
                   *(d for d in sorted((self.root / "components").glob("*")) if d.name != "lgal_core")]
        # without the web files, they are the other side of the contract
        self.sources = [p for d in folders for p in sorted(d.rglob("*"))
                        if p.suffix in (".cpp", ".h", ".c") and not {"www", "tests", "fonts"} & set(p.relative_to(d).parts)]
        self.firmware = _read(self.sources)
        self.routes = {(path, method) for path, method, _ in _routes(self.firmware)}
        # every name in quotes, also inside the text of a format (\"heap_free\":%u)
        self.names = set(re.findall(r'\\?"([A-Za-z0-9_]+)\\?"', self.firmware))
        settings = (self.root / "sdkconfig.defaults").read_text(encoding="utf-8")
        own = re.search(r'^CONFIG_LGAL_WEB_UI_DIR="([^"]+)"', settings, re.M)
        web = [CORE / "www", *sorted(CORE.glob("optional/*/www")), *([self.root / own[1]] if own else [])]
        self.pages = _read(p for d in web for p in sorted(d.rglob("*"))
                           if p.suffix in (".js", ".html") and "vendor" not in p.parts)
        self.mocks = {p.name: p.read_text(encoding="utf-8")
                      for d in (CORE / "tools/mock", self.script.parent) for p in sorted(d.glob("*.py"))}

    def value(self, name):
        """A test value of the mock (ADMIN_PW, LABEL_PW, ENG_KEY)"""
        return re.search(rf'^{name} = "([^"]+)"', self.mocks["sys_mock.py"], re.M)[1]

    def unknown_fields(self, value):
        """Members of an answer whose name the firmware does not have"""
        found = set()

        def walk(v, where):
            if isinstance(v, dict):
                for k, x in v.items():
                    if k not in self.names and not k.isdigit():
                        found.add(f"{k} ({where or '/'})")
                    walk(x, f"{where}.{k}")
            elif isinstance(v, list):
                for x in v:
                    walk(x, where + "[]")
        walk(value, "")
        return sorted(found)

    # --- what an API key needs ---

    def _check_of(self, text, handler):
        """The check a handler makes first, also through a helper of its file it hands the request to:
        "" (http::authorize), "_full" or "_engineering"; None without one"""
        head = re.search(rf"^(?:\w+ )+{handler}\(httpd_req_t\* req\b[^)]*\) \{{", text, re.M)
        if not head:
            return None
        line = text[head.end():text.index("\n", head.end())]
        code = line if line.endswith("}") else text[head.end():text.index("\n}", head.end())]
        for name, end in re.findall(r"\b(\w+?)(_full|_engineering)?\(req\b", code):
            found = end if name == "authorize" else self._check_of(text, name + end) if name + end != handler else None
            if found is not None:
                return found
        return None

    def needs(self):
        """(path, method) of the API -> access a key needs for it, None without a check"""
        needs = {}
        for text in (p.read_text(encoding="utf-8", errors="replace") for p in self.sources):
            for path, method, handler in _routes(text):
                if path.startswith("/api/"):
                    check = self._check_of(text, handler)
                    needs[path, method] = (None if check is None else "full" if check
                                           else "read" if method == "GET" else "control")
        return needs

    # --- the mock ---

    @contextlib.contextmanager
    def running(self, **settings):
        """The mock as a process of its own, settings as MOCK_...; gives a client that is signed in, except
        with MOCK_FACTORY, where there is no password yet"""
        env = dict(os.environ, LGAL_DEVICE_ROOT=str(self.root), **settings)
        with subprocess.Popen([sys.executable, str(self.script), "0"], env=env, stdout=subprocess.PIPE, text=True) as proc:
            try:
                address = re.search(r"http://127\.0\.0\.1:(\d+)/", proc.stdout.readline())
                assert address, "the mock did not start"
                client = Client(int(address[1]))
                if "MOCK_FACTORY" not in settings:
                    client.login(self.value("ADMIN_PW"))
                yield client
            finally:
                proc.terminate()


class Client:
    """A browser or a tool: requests with its cookies"""

    def __init__(self, port):
        self.port = port
        self.jar = http.cookiejar.CookieJar()
        self.op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(self.jar))

    def call(self, method, path, body=None, headers=None):
        """body: bytes are sent as they are, else JSON -> status, headers, bytes of the answer"""
        data = body if isinstance(body, bytes) or body is None else json.dumps(body).encode()
        req = urllib.request.Request(f"http://127.0.0.1:{self.port}{path}", method=method, data=data,
                                     headers={"Content-Type": "application/json", **(headers or {})})
        try:
            with self.op.open(req, timeout=10) as r:
                return r.status, r.headers, r.read()
        except urllib.error.HTTPError as e:
            with e:
                return e.code, e.headers, e.read()

    def json(self, method, path, body=None, headers=None):
        """-> status, answer"""
        status, _, answer = self.call(method, path, body, headers)
        return status, json.loads(answer or b"{}")

    def code(self, method, path, body=None, headers=None):
        """The status, or the error code of a refused request"""
        status, answer = self.json(method, path, body, headers)
        return status if status < 400 else answer["error"]["code"]

    def login(self, password):
        assert self.code("POST", "/api/v1/auth/login", {"password": password}) == 200

    def key(self, access):
        """Header with a new API key"""
        status, answer = self.json("POST", "/api/v1/auth/keys", {"name": access, "access": access})
        assert status == 200, answer
        return {"X-API-Key": answer["key"]}


class WebSocket:
    """Just enough of RFC 6455 for text frames: masked frames out, unmasked frames in."""

    def __init__(self, client, headers=None):
        self.s = socket.create_connection(("127.0.0.1", client.port), timeout=5)
        cookie = "; ".join(f"{c.name}={c.value}" for c in client.jar)
        more = "".join(f"{k}: {v}\r\n" for k, v in (headers or {}).items())
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall((f"GET /api/v1/ws HTTP/1.1\r\nHost: 127.0.0.1:{client.port}\r\nUpgrade: websocket\r\n"
                        f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n"
                        f"Cookie: {cookie}\r\n{more}\r\n").encode())
        head = b""
        while b"\r\n\r\n" not in head:
            head += self._exact(1)
        assert head.startswith(b"HTTP/1.1 101"), head

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.s.close()

    def _exact(self, n):
        buf = b""
        while len(buf) < n:
            c = self.s.recv(n - len(buf))
            assert c, "connection closed"
            buf += c
        return buf

    def _message(self):
        _, b1 = self._exact(2)
        n = b1 & 127
        if n == 126:
            n = struct.unpack(">H", self._exact(2))[0]
        elif n == 127:
            n = struct.unpack(">Q", self._exact(8))[0]
        return json.loads(self._exact(n))

    def status(self):
        """The next status message"""
        while (m := self._message()).get("type") != "status":
            pass
        return m

    def ask(self, message):
        """The reply to a message (text is sent as it is)"""
        b, mask = (message if isinstance(message, str) else json.dumps(message)).encode(), os.urandom(4)
        head = bytes([0x81, 0x80 | len(b)]) if len(b) < 126 else bytes([0x81, 0xFE]) + struct.pack(">H", len(b))
        self.s.sendall(head + mask + bytes(c ^ mask[i % 4] for i, c in enumerate(b)))
        while (m := self._message()).get("type") == "status":
            pass
        return m


def refused(client, requests):
    """Parameters the device refuses: {"POST /api/v1/tank?n=1": ("level=x", "level=-1")} -> those the mock takes"""
    wrong = []
    for request, queries in requests.items():
        method, path = request.split(" ")
        for q in queries:
            code = client.code(method, path + ("&" if "?" in path else "?") + q, None if method == "GET" else {})
            if code != "invalid_param":
                wrong.append(f"{request} {q} -> {code}")
    return wrong


@contextlib.contextmanager
def everything(contract):
    """The mock with all it can answer: a measured supply voltage, the engineering area open"""
    with contract.running(MOCK_BOARD_REV="1.1", MOCK_SUPPLY="24") as client:
        assert client.code("POST", "/api/v1/auth/engineering", {"key": contract.value("ENG_KEY")}) == 200
        yield client


@pytest.fixture(scope="module")
def mock(contract):
    """One mock for all tests of a module"""
    with everything(contract) as client:
        yield client


# --- The sources ----------------------------------------------------------------------------------

def test_firmware_routes_found(contract):
    # guards the patterns above: when the firmware registers routes differently, they find nothing
    assert {("/api/v1/ws", "GET"), ("/api/v1/ota/firmware", "POST"), ("/ui/*", "GET"), ("/", "GET")} <= contract.routes
    named = set(re.findall(r'"(/api/v1/\w[^"\s?]*[^"\s?/])"', contract.firmware))
    prefixes = {"/api/v1/ota"}  # setup_core.h
    assert sorted(named - prefixes - {path for path, _ in contract.routes}) == []


def test_pages_call_firmware_routes(contract):
    paths = {"/" + p for p in re.findall(PATH, contract.pages)}
    assert len(paths) > 30
    assert sorted(paths - {p for p, _ in contract.routes}) == []
    calls = {("/" + p, m) for m, p in re.findall(r"\(\s*'(GET|PUT|POST|DELETE)',\s*" + PATH, contract.pages)}
    assert len(calls) > 30
    assert sorted(calls - contract.routes) == []


def test_pages_use_relative_paths(contract):
    """No page names an address from the root ("/api/...", "/ui/...", "/login"): behind a proxy path
    (Home Assistant) that would leave the device"""
    absolute = re.findall(r"""['"`(]/(?:api|ui|login|setup|recovery|flags\.js|i18n\.js)\b[^'"`)\s]*""", contract.pages)
    assert absolute == []


def test_mock_paths_exist_in_firmware(contract):
    paths = {p for p, _ in contract.routes}
    found = {(name, p) for name, text in contract.mocks.items() for p in re.findall(r'"(/api/v1/[^"?\s]*)', text)}
    # a path ending in "/" is a prefix (startswith)
    assert sorted((name, p) for name, p in found
                  if not (p in paths or p.endswith("/") and any(q.startswith(p) for q in paths))) == []


def test_mock_error_codes_exist_in_firmware(contract):
    codes = {(name, c) for name, text in contract.mocks.items()
             for c in re.findall(r'\berr\(\s*(?:h|self),\s*\d+,\s*"([a-z_0-9]+)"', text)}
    assert len(codes) > 25
    assert sorted((name, c) for name, c in codes if c not in contract.names) == []


def test_firmware_refuses_malformed_optional_parameters(contract):
    """http::query_str/-int/-decimal answer "no" for a missing parameter and for a malformed one alike,
    so they are for the required ones, where both are refused: every call is checked with "!". An
    optional one is read with http::optional_*, or a typing error would pass as "not given"."""
    assert [c for c in re.findall(r"(\S*)http::query_(?:str|int|decimal)\(", contract.firmware) if not c.endswith("!")] == []


# --- What an API key may do -----------------------------------------------------------------------

def test_every_api_route_asks_for_the_sign_in(contract):
    needs = contract.needs()
    assert needs.keys() == {r for r in contract.routes if r[0].startswith("/api/")}
    # these look at the session themselves (auth.cpp) or answer everybody; the WebSocket has a test of its own
    own = {("/api/v1/system/language", "GET"), ("/api/v1/ws", "GET")}
    assert {r for r, access in needs.items() if access is None and not r[0].startswith("/api/v1/auth/")} == own
    # one of each kind, or the search above finds the wrong lines
    assert (needs["/api/v1/system/info", "GET"], needs["/api/v1/system/reboot", "POST"]) == ("read", "control")
    assert (needs["/api/v1/mqtt", "PUT"], needs["/api/v1/ota/url", "POST"]) == ("full", "full")


def test_mock_refuses_like_the_firmware(contract):
    wrong = []
    with contract.running(MOCK_STRICT_AUTH="1") as browser:
        keys = {access: browser.key(access) for access in ACCESS}
        app = Client(browser.port)  # without the session, which would count before the key
        for (path, method), need in contract.needs().items():
            if need and app.code(method, path, b"{") != "unauthorized":
                wrong.append(f"{method} {path}: answers without a sign-in")
            for access in ACCESS if need else ():
                # a body that is no JSON: an accepted request ends there, before it does anything
                no = app.code(method, path, b"{", keys[access]) == "key_not_allowed"
                if no != (ACCESS.index(access) < ACCESS.index(need)):
                    wrong.append(f"{method} {path}: a key for {access} is {'refused' if no else 'accepted'}, it needs {need}")
    assert wrong == []


def test_access_of_api_keys(contract):
    with contract.running(MOCK_STRICT_AUTH="1") as browser:
        assert browser.code("POST", "/api/v1/auth/keys", {"name": "test", "access": "all"}) == "invalid_param"
        assert browser.json("POST", "/api/v1/auth/keys", {"name": "test"})[1]["access"] == "control"  # the default
        assert browser.code("DELETE", "/api/v1/auth/keys?slot=2") == 200
        keys = {access: browser.key(access) for access in ACCESS}
        listed = browser.json("GET", "/api/v1/auth/keys")[1]["keys"]
        assert [k["access"] for k in listed if k["name"] in ACCESS] == list(ACCESS)

        app = Client(browser.port)
        assert app.code("GET", "/api/v1/system/info") == "unauthorized"
        for access, key in keys.items():
            assert app.json("GET", "/api/v1/auth/status", headers=key)[1]["access"] == access
            assert app.code("GET", "/api/v1/system/info", headers=key) == 200
            with WebSocket(app, key) as ws:  # also a key that only reads gets the live values
                assert ws.status()["type"] == "status"
                assert ws.ask({"type": "ping", "id": 1}) == {"type": "ping", "id": 1, "ok": True}
        # the engineering area opens for a key with full access and the engineering key
        url = ("POST", "/api/v1/ota/url", {"url": "x"})
        assert app.code(*url, keys["full"]) == "engineering_locked"
        assert app.code(*url, {**keys["full"], "X-Engineering-Key": contract.value("ENG_KEY")}) == "invalid_url"


def test_setup_comes_first(contract):
    """Before the first setup is completed only the setup itself is open (setup_core.h)"""
    with contract.running(MOCK_FACTORY="1") as client:
        password = contract.value("ADMIN_PW")
        claim = {"device_password": contract.value("LABEL_PW"), "new": password}
        assert client.code("POST", "/api/v1/auth/claim", claim) == 200
        client.login(password)
        assert client.code("GET", "/api/v1/net/status") == 200
        assert client.code("GET", "/api/v1/mqtt") == "setup_required"
        assert client.code("POST", "/api/v1/setup/complete") == 200
        assert client.code("GET", "/api/v1/mqtt") == 200


# --- The mock as it runs --------------------------------------------------------------------------

def test_websocket_messages(mock, contract):
    with WebSocket(mock) as ws:
        status = ws.status()  # the first message, with the head ws_core.cpp writes
        assert {"type", "seq", "utc", "time_valid"} <= status.keys()
        assert contract.unknown_fields(status) == []
        assert ws.ask({"type": "ping", "id": 1}) == {"type": "ping", "id": 1, "ok": True}
        assert ws.ask({"type": "dance", "id": 6}) == {"type": "error", "ok": False, "error": "unknown_type"}
        assert ws.ask("{not json") == {"type": "error", "ok": False, "error": "invalid_json"}


# Routes that end the session or restart the device go last (the mock then is "down" for a few seconds, so
# the restart is the very last); before some of them it takes a new sign-in
LAST = [("/api/v1/auth/engineering", "DELETE"), ("/api/v1/system/factory_reset", "POST"),
        ("/api/v1/auth/logout_all", "POST"), ("/api/v1/auth/logout", "POST"), ("/api/v1/system/reboot", "POST")]
SIGN_IN = {("/api/v1/auth/logout", "POST"), ("/api/v1/system/reboot", "POST")}
RAW = {("/api/v1/ota/firmware", "POST"): bytes(64), ("/api/v1/mqtt/ca", "PUT"): b"x"}


def test_mock_answers_firmware_routes(contract):
    wrong = []
    rest = contract.routes - set(LAST) - {("/api/v1/ws", "GET")}  # the WebSocket needs an upgrade
    with everything(contract) as client:
        for path, method in [*sorted(rest), *LAST]:
            if (path, method) in SIGN_IN:
                client.login(contract.value("ADMIN_PW"))
            address = "/ui/app.js" if path == "/ui/*" else path + contract.query.get(path, "")
            body = RAW.get((path, method), None if method in ("GET", "DELETE") else {})
            try:
                status, headers, answer = client.call(method, address, body)
            except OSError as e:  # an error in the mock
                wrong.append(f"{method} {path} -> {e}")
                continue
            if headers.get("X-Mock-No-Route") or b'"unauthorized"' in answer:
                wrong.append(f"{method} {path} is not answered ({status})")
            elif headers.get("Content-Type", "").startswith("application/json"):
                wrong += [f"{method} {path}: the firmware has no field {f}" for f in contract.unknown_fields(json.loads(answer or b"{}"))]
    assert wrong == []
