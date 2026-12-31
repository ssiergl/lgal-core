#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Mock of a device for its web pages (Python standard library only, on this computer only): serves
the pages straight from the working tree, so an edit shows after a reload, and plays the API and the
WebSocket of the core with a state in memory. The end-to-end tests (tests/e2e) use it.

  python3 components/lgal_core/tools/mock/server.py [port]     -> http://127.0.0.1:8767/

Name, kinds, model and web UI come from the files of the device repository (tools/device.py). A device
with an API of its own adds it in a script like this, which is then the one to start:

  sys.path.append(".../components/lgal_core/tools/mock")
  import server

  class Tank(server.Device):
      def live(self):
          return {"level_cm": 12}
  server.serve(Tank())

tests/firmware/mock.py is one. Test values only: admin password "test-admin-pw", device password
"test-label-pw", engineering key "test-eng-key". The environment sets the state it starts in:

  MOCK_STRICT_AUTH=1       a sign-in per browser, as on the device; else everybody is signed in
  MOCK_FACTORY=1           not set up yet
  MOCK_KIND=ph             kind of a device that is built in several
  MOCK_LANGUAGE=de         language of the device
  MOCK_BOARD_REV=1.1       revision of the circuit board
  MOCK_SUPPLY=18           measured supply voltage in V
  MOCK_FIRMWARE=rolledback the last update did not start; =unconfirmed: it is still being checked
  MOCK_PREFIX=/proxy/d1/   the pages only under this path, as behind a proxy (Home Assistant); every
                           other address answers 404, so a page that names one from the root fails
  MOCK_DEMO=1              a clean device for screenshots
  LGAL_BRAND_DIR=<folder>  the brand repository, else brand/ of the device repository

POST /mock/kill drops all WebSocket connections, like a lost network.
"""
import base64
import hashlib
import itertools
import json
import os
import pathlib
import socket
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import quote

import mqtt_mock
import params
import sys_mock
from sys_mock import CORE, device, env, err

import csp
import pack_web

BRAND = pathlib.Path(os.environ.get("LGAL_BRAND_DIR") or device.ROOT / "brand").resolve()
WWW = CORE / "www"
PREFIX = env("PREFIX")
LOCK = threading.RLock()  # state of the device and writing to the WebSockets
CLIENTS = {}              # number of a WebSocket -> its connection
NUMBERS = itertools.count(1)

# As on the device: without a session only the sign-in, the setup and the files they need are open
OPEN = {("GET", "/login"), ("GET", "/setup"), ("GET", "/i18n.js"), ("GET", "/flags.js"), ("GET", "/favicon.ico"),
        ("GET", "/apple-touch-icon.png"), ("GET", "/apple-touch-icon-precomposed.png"),
        ("GET", "/api/v1/auth/status"), ("GET", "/api/v1/system/language"),
        ("POST", "/api/v1/auth/login"), ("POST", "/api/v1/auth/claim"), ("POST", "/api/v1/auth/recover")}
RAW = {"/api/v1/ota/firmware", "/api/v1/mqtt/ca"}  # bodies that are no JSON


class Device:
    """What a device adds to the mock; each member stands for a hook of the firmware. This class alone is
    a device without an API of its own."""
    # Messages of the WebSocket: type -> function(client, message, reply). It adds to the reply and
    # returns an error code or None (ws::on_message).
    messages = {}
    # Texts for the pages of the core, JavaScript (sysapi::add_i18n)
    texts = ""
    board_rev = "1.0"
    # Measured supply voltage in V, None for a device that does not measure it, and its limits: below
    # the first one it is missing, below the second too low (start::check_supply)
    volts = None
    limits = (12, 20)
    # True for a device with a display (LGAL_OPTIONAL lgal_display); shown: how bright it is right now in
    # percent, None: as the settings say
    display = False
    shown = None

    def __init__(self):
        self.board_rev = env("BOARD_REV") or self.board_rev
        if env("SUPPLY"):
            self.volts = float(env("SUPPLY"))

    def route(self, h, method, path, q, body):
        """A request, before the core sees it: answer it with h.send() and return True. body: the JSON
        value, {} without one."""
        return False

    def full(self, method, path):
        """True for a route of the device that needs an API key with full access (http::authorize_full,
        http::authorize_engineering)"""
        return False

    def live(self):
        """Members of the status message (ws::set_status_writer), called with LOCK held"""
        return {}

    def tick(self):
        """Moves on what the device does, before each live(), four times a second"""

    def closed(self, client):
        """A WebSocket ended (ws::on_close), called with LOCK held"""

    def info(self):
        """Members of /api/v1/system/info (sysapi::add_info)"""
        return {}

    def busy(self):
        """Error code why an update has to wait, None when it may start (ota::set_guard)"""
        return None

    def stop(self):
        """Before a restart (sysapi::set_restart_hook)"""


# --- WebSocket ------------------------------------------------------------------------------------

def frame(text):
    b = text.encode()
    n = len(b)
    head = bytes([n]) if n < 126 else b"\x7e" + struct.pack(">H", n) if n < 65536 else b"\x7f" + struct.pack(">Q", n)
    return b"\x81" + head + b


def receive(s, n):
    buf = b""
    while len(buf) < n:
        c = s.recv(n - len(buf))
        if not c:
            raise ConnectionError
        buf += c
    return buf


def drop_clients():
    for s in list(CLIENTS.values()):
        try:
            s.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass


def status(seq, members):
    clock = sys_mock.time_json()
    return frame(json.dumps({"type": "status", "seq": seq, "utc": clock["utc"], "time_valid": clock["valid"], **members}))


def push(dev):
    """Sends the status to all clients when it changed, at least every 10 s"""
    last, sent, seq, was_down = None, 0, 0, False
    while True:
        time.sleep(0.25)
        if sys_mock.down() and not was_down:
            drop_clients()
        was_down = sys_mock.down()
        with LOCK:
            dev.tick()
            members = dev.live()
            text = json.dumps(members, sort_keys=True)
            if text == last and time.time() - sent < 10:
                continue
            last, sent, seq = text, time.time(), seq + 1
            message = status(seq, members)
            for s in list(CLIENTS.values()):
                try:
                    s.sendall(message)
                except OSError:
                    pass


# --- HTTP -----------------------------------------------------------------------------------------

def web_file(path):
    """The file behind an address below /ui/, as CMakeLists.txt of the core packs them; None: there is none"""
    ui = device.web_ui()
    named = {"lgal.css": BRAND / "web/lgal.css", "lib/reef.js": BRAND / "web/reef.js", "logo.svg": BRAND / "logo/lgal-plaque.svg",
             "icon.svg": WWW / "icon.svg", "apple-touch-icon.png": WWW / "apple-touch-icon.png",
             "licenses/gpl-3.0.txt": CORE / "LICENSE", "licenses/third-party.txt": device.ROOT / "THIRD-PARTY-NOTICES.txt"}
    if path in named:
        return named[path]
    folder, name = (WWW / "ui", path[5:]) if path.startswith("core/") else (ui, path)
    if not folder:
        return None
    file = (folder / name).resolve()
    return file if file.is_file() and file.is_relative_to(folder.resolve()) and file.suffix in pack_web.MIME else None


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    dev = None

    def log_message(self, *args):
        pass

    def parse_request(self):
        if not super().parse_request():
            return False
        if PREFIX:
            if not self.path.startswith(PREFIX):
                self.send_error(404, "Outside the proxy path")
                return False
            self.path = "/" + self.path[len(PREFIX):]
        return True

    # --- answers ---

    def send(self, code, body, ctype="application/json", headers=()):
        b = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        for k, v in (("Content-Type", ctype), ("Content-Length", str(len(b))), ("Cache-Control", "no-store"), *headers):
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(b)

    def redirect(self, code, location):
        """Relative, as in the firmware: also behind a proxy path"""
        self.send(code, b"", headers=[("Location", location)])

    def no_route(self):
        """As the device answers an unknown address; the header marks it for tests/tools/api_contract.py"""
        self.send(404, {"error": {"code": "not_found", "message": "Not found"}}, headers=[("X-Mock-No-Route", "1")])

    def file(self, path, served_as=None):
        """served_as: the address, when the file itself has no ending that tells its type"""
        if not path or not path.is_file():
            return err(self, 404, "not_found", "No such file")
        return self.send(200, path.read_bytes(), pack_web.MIME[pathlib.PurePosixPath(served_as or path).suffix])

    def page(self, name):
        """A page of the core with the headers of http::page_headers"""
        policy = csp.policy([(WWW / f"{n}.html").read_text(encoding="utf-8") for n in ("index", "login", "recovery", "setup")])
        self.send(200, (WWW / f"{name}.html").read_bytes(), pack_web.MIME[".html"],
                  [("Content-Security-Policy", policy), ("Referrer-Policy", "same-origin")])

    # --- requests ---

    def foreign(self):
        """A change from a page of another site (http::same_origin)"""
        origin, host = self.headers.get("Origin"), (self.headers.get("Host") or "").lower()
        return origin is not None and origin.lower() not in ("http://" + host, "https://" + host)

    def refused(self, method, path):
        """True when the request was answered, as http::authorize does it: a page leads to the sign-in or
        the setup, the API answers with an error"""
        page = "text/html" in (self.headers.get("Accept") or "")
        root = "../" * path[1:].count("/")  # relative: also behind a proxy path
        if method != "GET" and self.foreign():
            err(self, 403, "forbidden_origin", "Changes only from the device's own pages")
        elif (method, path) in OPEN or path.startswith(("/ui/", "/mock/")):
            return False
        elif path == "/" and not sys_mock.SETUP["completed"]:  # not set up yet: the start page is the setup
            self.redirect(302, "setup")
        elif not sys_mock.via(self):
            if page:
                self.redirect(302, root + "login?next=" + quote(self.path[1:], safe="/-_.~"))
            else:
                err(self, 401, "unauthorized", "Login required")
        elif sys_mock.key_refused(self, method, path):
            err(self, 403, "key_not_allowed", "This API key may not do this")
        elif sys_mock.setup_first(path):
            if page:
                self.redirect(302, root + "setup")
            else:
                err(self, 409, "setup_required", "Complete the first setup first")
        else:
            return False
        return True

    def body(self, path):
        """The body of the request: bytes for the paths in RAW, else JSON; None when it is none"""
        raw = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if path in RAW:
            return raw
        try:
            value = json.loads(raw or b"{}")
        except ValueError:
            return None
        return value if isinstance(value, dict) else None

    def handle_request(self):
        if sys_mock.down():  # it restarts: no answer
            self.close_connection = True
            self.connection.shutdown(socket.SHUT_RDWR)
            return
        method, path, q = self.command, self.path.split("?")[0], params.query(self.path)
        body = self.body(path)
        if self.refused(method, path):
            return
        if body is None:
            err(self, 400, "invalid_json", "Invalid JSON")
            return
        try:
            if self.dev.route(self, method, path, q, body) or mqtt_mock.route(self, method, path, q, body) or \
                    path != "/api/v1/ws" and sys_mock.route(self, method, path, q, body):
                return
        except params.Invalid as e:  # as lgal::http::optional_int
            err(self, 400, "invalid_param", str(e))
            return
        if method == "GET":
            self.get(path)
        elif path == "/mock/kill":
            drop_clients()
            self.send(200, {"status": "ok"})
        else:
            self.no_route()

    do_GET = do_POST = do_PUT = do_DELETE = handle_request

    def get(self, path):
        if path == "/api/v1/ws":
            self.websocket()
        elif path == "/":  # without a web UI the maintenance page is the start page
            self.page("index" if device.web_ui() else "recovery")
        elif path in ("/login", "/setup", "/recovery"):
            self.page(path[1:])
        elif path == "/i18n.js":
            self.send(200, (WWW / "i18n.js").read_bytes() + b"\n" + self.dev.texts.encode(), pack_web.MIME[".js"])
        elif path == "/flags.js":
            self.file(BRAND / "web/flags.js")
        elif path == "/favicon.ico":  # browsers ask for it on their own
            self.redirect(301, "ui/icon.svg")
        elif path in ("/apple-touch-icon.png", "/apple-touch-icon-precomposed.png"):  # as does Safari for these
            self.file(WWW / "apple-touch-icon.png")
        elif path.startswith("/ui/"):
            self.file(web_file(path[4:]), path)
        else:
            self.no_route()

    def websocket(self):
        if self.foreign():
            err(self, 403, "forbidden_origin", "Only from the device's own pages")
            return
        key = self.headers.get("Sec-WebSocket-Key", "") + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", base64.b64encode(hashlib.sha1(key.encode()).digest()).decode())
        self.end_headers()
        self.wfile.flush()
        self.close_connection = True
        s, client = self.connection, next(NUMBERS)
        may_control = not sys_mock.key_refused(self, "POST", "/api/v1/ws")  # an API key that only reads
        with LOCK:  # push() must not write into the middle of this frame
            CLIENTS[client] = s
            s.sendall(status(0, self.dev.live()))
        try:
            while True:
                b0, b1 = receive(s, 2)
                n = b1 & 127
                if n == 126:
                    n = struct.unpack(">H", receive(s, 2))[0]
                elif n == 127:
                    n = struct.unpack(">Q", receive(s, 8))[0]
                mask = receive(s, 4) if b1 & 128 else bytes(4)
                data = bytes(c ^ mask[k % 4] for k, c in enumerate(receive(s, n)))
                if b0 & 15 == 8:
                    break
                if b0 & 15 == 1:
                    reply = json.dumps(self.message(client, data, may_control))
                    with LOCK:
                        s.sendall(frame(reply))
        except OSError:  # gone without a goodbye
            pass
        with LOCK:
            CLIENTS.pop(client, None)
            self.dev.closed(client)

    def message(self, client, data, may_control):
        """The reply to a message, as ws.cpp: a broken one or one of an unknown type gets an "error"
        without its id"""
        try:
            m = json.loads(data)
        except ValueError:
            m = None
        kind = m.get("type") if isinstance(m, dict) else None
        if kind != "ping" and kind not in self.dev.messages:
            return {"type": "error", "ok": False, "error": "unknown_type" if isinstance(kind, str) else "invalid_json"}
        reply = {"type": kind, **({"id": m["id"]} if isinstance(m.get("id"), int) else {})}
        code = None
        if kind != "ping":
            code = self.dev.messages[kind](client, m, reply) if may_control else "key_not_allowed"
        return {**reply, "ok": code is None, **({"error": code} if code else {})}


class Server(ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        if not isinstance(sys.exception(), OSError):  # a browser that left is none
            super().handle_error(request, client_address)


def serve(dev, port=8767):
    """Runs the mock until it is stopped; port 0 takes a free one. The first line it prints has the address."""
    if len(sys.argv) > 1:
        port = int(sys.argv[1])
    sys_mock.DEV = Handler.dev = dev
    server = Server(("127.0.0.1", port), Handler)
    threading.Thread(target=push, args=(dev,), daemon=True).start()
    print(f"{device.name()} (mock) on http://127.0.0.1:{server.server_port}{PREFIX or '/'}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    serve(Device())
