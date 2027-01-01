# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Mock of the core's API: system, time, network, setup, sign-in and updates (test values only). The
# environment sets the state it starts in, see server.py.
import os
import pathlib
import re
import secrets
import sys
import threading
import time

import params

CORE = pathlib.Path(__file__).resolve().parents[2]
sys.path.append(str(CORE / "tools"))
import device  # noqa: E402

DEV = None  # the device (server.Device), set by server.serve()


def strings(header, name):
    """The texts of a constant array of the firmware, so that the mock has the same ones"""
    text = (CORE / "include/lgal" / header).read_text(encoding="utf-8")
    return re.findall(r'"([^"]+)"', re.search(name + r"\[\] = \{([^}]*)\}", text)[1])


LANGUAGES = strings("settings.h", "kLanguages")
SETUP_PATHS = strings("setup_core.h", "kOpen")  # open before the first setup is completed


def env(name):
    return os.environ.get("MOCK_" + name, "")


# --- State ----------------------------------------------------------------------------------------

DEMO = env("DEMO") == "1"        # a clean device for screenshots: clock in step, no crash report, no newer release
FACTORY = env("FACTORY") == "1"  # not set up yet: no admin password, the device password is LABEL_PW
STRICT = env("STRICT_AUTH") == "1"  # a sign-in per browser, as on the device, instead of one shared by all
KIND = env("KIND")               # kind of the device (CONFIG_LGAL_DEVICE_KINDS), "" = none stored
if KIND and KIND not in device.kinds():
    sys.exit(f"MOCK_KIND={KIND}: no kind of this device ({', '.join(device.kinds()) or 'it has none'})")

LANG = {"code": env("LANGUAGE") or LANGUAGES[0]}
CLOCK = {"ahead": 0 if DEMO else 600}  # the device clock runs 10 min ahead: "differs from this browser"
TIME = {"timezone": "CET-1CEST,M3.5.0,M10.5.0/3", "ntp_server": "pool.ntp.org", "source": "rtc", "valid": True,
        "rtc_ok": True, "last_ntp": time.time() - 3 * 3600}
NET = {"mode": "auto",
       "lan": {"dhcp": True, "ip": "", "netmask": "", "gateway": "", "dns1": "", "dns2": ""},
       "wlan": {"ssid": "HomeNet", "password_set": True, "dhcp": True, "ip": "", "netmask": "", "gateway": "", "dns1": "", "dns2": ""}}
AP = {"until": 0}  # the setup Wi-Fi: only a device with a display can switch it on (net::start_setup_ap)
SCAN = {"state": "idle", "t": 0}
TEST = {"state": "idle", "t": 0, "ok": True}
LED = {"enabled": False, "start": "22:00", "end": "07:00", "brightness": 0}
DISPLAY = {"brightness": 25, "night": {**LED, "brightness": 5}}
SETUP = {"completed": not FACTORY}
SYS = {"coredump": not DEMO, "boot": time.time(), "down_until": 0, "restarted": False, "version": "0.5.0-dev",
       "partition": "ota_0", "invalid": None, "unconfirmed": False}
if DEMO:  # the release of version.txt, without "-rc.N"
    SYS["version"] = (device.ROOT / "version.txt").read_text(encoding="utf-8").strip().split("-")[0]
if env("FIRMWARE") == "rolledback":   # the last update did not start, the device went back
    SYS["invalid"] = "ota_1"
if env("FIRMWARE") == "unconfirmed":  # the first minute after an update
    SYS["unconfirmed"] = True


def down():
    """The device restarts and answers nobody"""
    return time.time() < SYS["down_until"]


def uptime():
    """Seconds since the start: the mock begins as if up for 2 days 3 hours, after a restart from 0"""
    return int(max(0, time.time() - SYS["boot"])) + (0 if SYS["restarted"] else 2 * 86400 + 3 * 3600)


def restart(delay=6):
    DEV.stop()
    SYS.update(down_until=time.time() + delay, boot=time.time() + delay, restarted=True)
    ENG.clear()
    SESSIONS.intersection_update(REMEMBERED)  # normal sessions live in RAM, remembered ones are stored


def err(h, status, code, msg=None, **extra):
    h.send(status, {"error": dict(code=code, message=msg or code, **extra)})


def field(h, name):
    """A member of the body the device refuses; the page marks its field"""
    err(h, 400, "invalid_param", name, field=name)


# --- Sign-in --------------------------------------------------------------------------------------

ADMIN_PW = "test-admin-pw"
LABEL_PW = "test-label-pw"
ENG_KEY = "test-eng-key"
AUTH = {"password": "" if FACTORY else ADMIN_PW, "password_set": not FACTORY}
KEYS = [{"slot": 1, "name": "Home Assistant", "access": "control", "created": int(time.time()) - 86400 * 12}]
MAX_KEYS = 4
SHARED = "shared"  # the one session of all browsers without STRICT; it is there from the start
SESSIONS = set() if STRICT or FACTORY else {SHARED}
REMEMBERED = set()  # sessions that stay signed in
ENG = {}  # session -> until when the engineering area is open
ENG_S = 15 * 60

ACCESS = ("read", "control", "full")  # of an API key, each step including the ones before it
# What needs "full" (http::authorize_full and authorize_engineering, compared with the firmware by
# tests/tools/api_contract.py), besides Device.full(); of the rest a GET needs "read" and all else "control"
FULL = {("POST", "/api/v1/ota/firmware"), ("PUT", "/api/v1/ota/settings"), ("POST", "/api/v1/ota/url"),
        ("PUT", "/api/v1/net/settings"), ("POST", "/api/v1/net/wlan/test"),
        ("PUT", "/api/v1/mqtt"), ("PUT", "/api/v1/mqtt/ca"), ("DELETE", "/api/v1/mqtt/ca"),
        ("GET", "/api/v1/system/coredump"), ("DELETE", "/api/v1/system/coredump")}


def session_of(h):
    if not STRICT:
        return SHARED if SESSIONS else None
    for part in (h.headers.get("Cookie") or "").split(";"):
        k, _, v = part.strip().partition("=")
        if k == "lgal_session" and v in SESSIONS:
            return v
    return None


def key_of(h):
    k, a = h.headers.get("X-API-Key") or "", h.headers.get("Authorization") or ""
    if a.startswith("Bearer "):
        k = a[7:]
    return next((x for x in KEYS if k and x.get("token") == k), None)


def via(h):
    """How the request is signed in: "session", "api_key" or None"""
    return "session" if session_of(h) else "api_key" if key_of(h) else None


def key_refused(h, method, path):
    """The API key of this request may not do this (auth::check)"""
    if via(h) != "api_key" or path.startswith("/api/v1/auth/"):
        return False  # those look at the session themselves
    full = (method, path) in FULL or DEV.full(method, path)
    return ACCESS.index(key_of(h)["access"]) < (2 if full else 0 if method == "GET" else 1)


def setup_first(path):
    """The first setup is not completed, and the path is not part of it (setup::open_during_setup)"""
    return not SETUP["completed"] and not any(path.startswith(p) and (p[-1] == "/" or path[len(p):][:1] in ("", "/"))
                                              for p in SETUP_PATHS)


def eng_left(h):
    return int(max(0, ENG.get(session_of(h), 0) - time.time()))


def eng_active(h):
    """Engineering area open: unlocked in this session, or an API key with X-Engineering-Key (tools)"""
    return eng_left(h) > 0 or via(h) == "api_key" and h.headers.get("X-Engineering-Key") == ENG_KEY


def eng_locked(h):
    """True when the request was refused because the engineering area is locked"""
    if eng_active(h):
        return False
    err(h, 403, "engineering_locked", "Engineering area is locked")
    return True


# Failed sign-ins like lgal/auth_core.h Throttle (one client): 5 are free, then the wait doubles
# from 1 s up to 300 s; a successful sign-in resets it
THROTTLE = {"failures": 0, "until": 0}


def failed():
    THROTTLE["failures"] += 1
    n = THROTTLE["failures"] - 6
    if n >= 0:
        THROTTLE["until"] = time.time() + min(300, 1 << min(n, 9))


def throttled(h):
    wait = THROTTLE["until"] - time.time()
    if wait <= 0:
        return False
    err(h, 429, "too_many_attempts", "Too many failed attempts", retry_after_s=max(1, int(wait + 0.999)))
    return True


def password_error(h, new):
    """True when the device refused the new password"""
    if 8 <= len(new) <= 64:
        return False
    code = "password_too_short" if len(new) < 8 else "password_too_long"
    err(h, 400, code)
    return True


def sign_in(remember):
    """Starts a session; headers of the answer"""
    token = secrets.token_hex(16) if STRICT else SHARED
    SESSIONS.add(token)
    REMEMBERED.discard(token)
    if remember:
        REMEMBERED.add(token)
    age = "; Max-Age=7776000" if remember else ""  # 90 days, like the firmware
    return [("Set-Cookie", f"lgal_session={token}; Path=/; HttpOnly; SameSite=Lax{age}")]


NO_COOKIE = [("Set-Cookie", "lgal_session=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0")]


def auth_route(h, method, name, q, body):
    ok = {"status": "ok"}
    session = session_of(h)
    if name in ("password", "keys", "engineering", "logout_all") and not session and (method, name) != ("DELETE", "engineering"):
        return err(h, 401, "unauthorized", "Login required")  # an API key cannot do these
    if (method, name) == ("GET", "status"):
        how = via(h)
        return h.send(200, {
            "logged_in": how is not None, "via": how, **({"access": key_of(h)["access"]} if how == "api_key" else {}),
            "password_set": AUTH["password_set"], "setup_completed": SETUP["completed"],
            "engineering": eng_left(h) > 0, "engineering_left_s": eng_left(h), "remember": session in REMEMBERED,
            "remembered": len(REMEMBERED), "recovery": False, "device": hostname()})
    if (method, name) == ("POST", "login"):
        if not AUTH["password_set"]:
            return err(h, 409, "password_not_set", "Choose the admin password in the setup first")
        if throttled(h):
            return None
        if body.get("password") != AUTH["password"]:
            failed()
            return err(h, 401, "wrong_password", "Wrong password")
        THROTTLE.update(failures=0, until=0)
        return h.send(200, {**ok, "password_set": True}, headers=sign_in(body.get("remember") is True))
    if (method, name) == ("POST", "logout"):
        SESSIONS.discard(session)
        REMEMBERED.discard(session)
        return h.send(200, ok, headers=NO_COOKIE)
    if (method, name) == ("POST", "logout_all"):
        SESSIONS.clear()
        REMEMBERED.clear()
        return h.send(200, ok, headers=NO_COOKIE)
    if (method, name) == ("POST", "password"):
        if AUTH["password_set"] and body.get("current") != AUTH["password"]:
            return err(h, 403, "wrong_password", "Current password is wrong")
        if password_error(h, body.get("new", "")):
            return None
        AUTH.update(password=body["new"], password_set=True)
        remember = session in REMEMBERED
        SESSIONS.clear()  # every other browser signs in again
        REMEMBERED.clear()
        return h.send(200, ok, headers=sign_in(remember))
    if (method, name) == ("POST", "claim"):
        if AUTH["password_set"]:
            return err(h, 409, "password_already_set", "An admin password is already set")
        if throttled(h):
            return None
        if body.get("device_password") != LABEL_PW:
            failed()
            return err(h, 403, "wrong_password", "Wrong device password")
        if password_error(h, body.get("new", "")):
            return None
        AUTH.update(password=body["new"], password_set=True)
        if body.get("language") in LANGUAGES:
            LANG["code"] = body["language"]
        return h.send(200, ok)
    if (method, name) == ("POST", "recover"):  # the mock is never reached through the setup Wi-Fi
        return err(h, 403, "recovery_unavailable", "Only via the setup Wi-Fi (hold the button for 3 s)")
    if name == "engineering":
        if method == "DELETE":
            ENG.pop(session, None)
            return h.send(200, ok)
        if method == "POST":
            if throttled(h):
                return None
            if body.get("key") != ENG_KEY:
                failed()
                return err(h, 403, "wrong_key", "Wrong engineering key")
            ENG[session] = time.time() + ENG_S
            return h.send(200, ok)
    if name == "keys":
        if method == "GET":
            return h.send(200, {"max": MAX_KEYS, "keys": [{k: v for k, v in x.items() if k != "token"} for x in KEYS]})
        if method == "POST":
            if not SETUP["completed"]:
                return err(h, 409, "setup_required", "Complete the first setup first")
            label, access = (body.get("name") or "").strip(), body.get("access") or "control"
            if not label or len(label) > 23:
                return err(h, 400, "invalid_param", "name (1..23 characters)")
            if access not in ACCESS:
                return err(h, 400, "invalid_param", "access=read|control|full")
            if len(KEYS) >= MAX_KEYS:
                return err(h, 409, "too_many_keys", "All key slots are in use")
            slot = min(set(range(1, MAX_KEYS + 1)) - {k["slot"] for k in KEYS})
            token = "lgal_test_" + secrets.token_hex(16)
            KEYS.append({"slot": slot, "name": label, "access": access, "created": int(time.time()), "token": token})
            KEYS.sort(key=lambda k: k["slot"])
            return h.send(200, {"slot": slot, "name": label, "access": access, "key": token})
        if method == "DELETE":
            slot = params.whole(q, "slot", 1, MAX_KEYS, params.REQUIRED)
            if slot not in {k["slot"] for k in KEYS}:
                return err(h, 404, "not_found", "No such key")
            KEYS[:] = [k for k in KEYS if k["slot"] != slot]
            return h.send(200, ok)
    return h.no_route()


# --- System ---------------------------------------------------------------------------------------

ID = "e4f5"  # of the device in its factory host name, from the MAC address
MAC = "AA:BB:CC:DD:E4:F5"
NAMES = {"name": "", "own": ""}
DEFAULT_HOST = device.hostname(ID, KIND)
MODEL = " ".join(part for part in (device.model(), device.kinds().get(KIND)) if part)
_LATIN = {"ä": "ae", "ö": "oe", "ü": "ue", "ß": "ss", "æ": "ae"}
LINKS = [{"id": "app", "name": "Web interface", "path": "/"}, {"id": "setup", "name": "Setup wizard", "path": "/setup"}]
HM = re.compile(r"^([01]\d|2[0-3]):[0-5]\d$")
LOG = "I (1234) lgal: boot\nI (1250) net: LAN up 192.168.1.50\nW (5000) mqtt: broker not reachable\n" * 30


def slug(name):
    """Host name of a device name (lgal/device_name.h)"""
    import unicodedata
    out, dash = "", False
    for ch in name.lower():
        s = None
        if ch.isascii() and ch.isalnum():
            s = ch
        elif ch in _LATIN:
            s = _LATIN[ch]
        elif "\u00e0" <= ch <= "\u00ff":
            b = unicodedata.normalize("NFD", ch)[0]
            if b.isascii() and b.isalpha():
                s = b
        if s is None:
            dash = True
            continue
        if dash and out:
            out += "-"
        dash = False
        out += s
    return out[:32].rstrip("-")


def hostname():
    return NAMES["own"] or slug(NAMES["name"]) or DEFAULT_HOST


def names_json():
    return {"name": NAMES["name"], "hostname": hostname(), "own_hostname": NAMES["own"], "default_hostname": DEFAULT_HOST}


def supply_state():
    """None without a measured supply, else "ok", "low" or "missing" (lgal/supply_core.h)"""
    if DEV.volts is None:
        return None
    missing, low = DEV.limits
    return "missing" if DEV.volts < missing else "low" if DEV.volts < low else "ok"


def info_json():
    status = net_status()
    lan, wlan = status["lan"], status["wlan"]
    return {
        "device": {"vendor": "LG Aquatic Life", "model": MODEL, **({"kind": KIND} if KIND else {}), "board": device.board(),
                   "hostname": hostname(), "mac": MAC, "setup_completed": SETUP["completed"]},
        "firmware": {"project": device.project(), "version": SYS["version"], "idf": "v6.1.1", "built": "Nov  7 2026 10:00:00",
                     "partition": SYS["partition"], "ota_state": "PENDING_VERIFY" if SYS["unconfirmed"] else "VALID",
                     "last_invalid_partition": SYS["invalid"]},
        "system": {"uptime_s": uptime(), "reset_reason": "SW", "heap_free": 182000, "heap_min_free": 151000,
                   "heap_largest_block": 98000, "psram_free": 8200000, "coredump": SYS["coredump"]},
        "network": {"active": status["active"], "eth_present": True, "eth_link": True, "eth_ip": lan["ip"],
                    "wlan": wlan["state"], "wlan_ip": wlan["ip"], "ap_active": status["ap"]["active"], "ap_clients": 0},
        "time": time_json(), **language_json(), "device_name": NAMES["name"], "links": LINKS, "board_rev": DEV.board_rev,
        **({} if DEV.volts is None else {"supply": {"state": supply_state(), "volts": DEV.volts}}),
        **({"display": True} if DEV.display else {}), **DEV.info()}


def language_json():
    return {"language": LANG["code"], "languages": LANGUAGES}


def time_json():
    now = time.time() + CLOCK["ahead"]
    return {"valid": TIME["valid"], "utc": int(now) if TIME["valid"] else 0,
            "local": time.strftime("%Y-%m-%d %H:%M:%S CET", time.localtime(now)) if TIME["valid"] else "",
            "source": TIME["source"] if TIME["valid"] else "none", "last_ntp_sync": int(TIME["last_ntp"]),
            "rtc_ok": TIME["rtc_ok"], "rtc_lost": False, "timezone": TIME["timezone"], "ntp_server": TIME["ntp_server"]}


def night_json(night):
    """A night mode (sysapi::write_night)"""
    lt = time.localtime(time.time() + CLOCK["ahead"])
    m = lt.tm_hour * 60 + lt.tm_min
    st, en = (int(night[k][:2]) * 60 + int(night[k][3:]) for k in ("start", "end"))
    return {**night, "active": night["enabled"] and st != en and ((st <= m < en) if st < en else (m >= st or m < en))}


def led_json():
    night = night_json(LED)
    return {"shown": "warning", "active_name": device.led_active(), "idle_brightness": LED["brightness"] if night["active"] else 100, "night": night}


def display_json():
    night = night_json(DISPLAY["night"])
    bright = night["brightness"] if night["active"] else DISPLAY["brightness"]
    return {"brightness": DISPLAY["brightness"], "shown": bright if DEV.shown is None else DEV.shown, "night": night}


def put_names(h, body):
    name, own = NAMES["name"], NAMES["own"]
    if "name" in body:
        name = str(body["name"]).strip(" ")
        if len(name.encode()) > 32 or any(ord(c) < 32 or ord(c) == 127 for c in name) or (name and not name.strip()):
            return field(h, "name")
    if "own_hostname" in body:
        own = str(body["own_hostname"]).strip(" ").lower()
        if own and not re.match(r"^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$", own):
            return field(h, "own_hostname")
    NAMES.update(name=name, own=own)
    return h.send(200, names_json())


def percent(v, least=0):
    return isinstance(v, int) and not isinstance(v, bool) and least <= v <= 100


def read_night(n, night):
    """The members in n go into night (sysapi::read_night) -> the name of a wrong one"""
    if not isinstance(n, dict):
        return "night"
    new = {**night, **{k: n[k] for k in night if k in n}}
    if not isinstance(new["enabled"], bool):
        return "night.enabled"
    for k in ("start", "end"):
        if not isinstance(new[k], str) or not HM.match(new[k]):
            return "night." + k
    if new["enabled"] and new["start"] == new["end"]:
        return "night.end"
    if not percent(new["brightness"]):
        return "night.brightness"
    night.update(new)
    return None


def put_led(h, body):
    wrong = read_night(body.get("night"), LED)
    return field(h, wrong) if wrong else h.send(200, led_json())


def put_display(h, body):
    bright = body.get("brightness", DISPLAY["brightness"])
    wrong = "brightness" if not percent(bright, 5) else read_night(body["night"], DISPLAY["night"]) if "night" in body else None
    if wrong:
        return field(h, wrong)
    DISPLAY["brightness"] = bright
    return h.send(200, display_json())


def put_time(h, body):
    zone, server, utc = body.get("timezone"), body.get("ntp_server"), body.get("utc")
    if zone is not None and (not zone or len(zone) > 63 or not re.match(r"^[A-Za-z<]", zone)):
        return field(h, "timezone")
    if server is not None and (len(server) > 63 or " " in server):
        return field(h, "ntp_server")
    if utc is not None and not 1735689600 <= utc <= 4102444799:  # 2025..2099
        return field(h, "utc")
    if "local" in body:
        m = re.match(r"^(\d{4}-\d{2}-\d{2})[T ](\d{2}:\d{2})(:\d{2})?$", str(body["local"]))
        try:
            if utc is not None or not m:
                raise ValueError
            lt = time.strptime(m[1] + " " + m[2] + (m[3] or ":00"), "%Y-%m-%d %H:%M:%S")
            if not 2025 <= lt.tm_year <= 2099:
                raise ValueError
            utc = int(time.mktime(lt))  # the time zone of this computer stands in for the device's
        except ValueError:
            return field(h, "local")
    if zone is not None:
        TIME["timezone"] = zone
    if server is not None:
        TIME["ntp_server"] = server
    if utc is not None:
        CLOCK["ahead"] = utc - time.time()
        TIME.update(valid=True, source="manual")
    return h.send(200, time_json())


def system_route(h, method, name, q, body):
    if name == "info" and method == "GET":
        return h.send(200, info_json())
    if name == "language":
        if method == "POST":
            lang = q.get("lang")
            if lang not in LANGUAGES:
                return err(h, 400, "invalid_param", "lang: unsupported language")
            LANG["code"] = lang
        return h.send(200, language_json())
    if name == "device":
        return put_names(h, body) if method == "PUT" else h.send(200, names_json())
    if name == "led":
        return put_led(h, body) if method == "PUT" else h.send(200, led_json())
    if name == "display":  # also without one: the pages only ask for it when there is one
        return put_display(h, body) if method == "PUT" else h.send(200, display_json())
    if name == "time":
        return put_time(h, body) if method == "PUT" else h.send(200, time_json())
    if name == "log" and method == "GET":
        return h.send(200, LOG.encode(), "text/plain; charset=utf-8")
    if name == "coredump":
        if method == "GET":
            if not SYS["coredump"]:
                return err(h, 404, "no_coredump", "No coredump stored")
            return h.send(200, b"\x7fELF-test-dump", "application/octet-stream")
        if method == "DELETE":
            SYS["coredump"] = False
            return h.send(200, {"status": "deleted"})
    if name == "reboot" and method == "POST":
        h.send(200, {"status": "rebooting"})
        return restart()
    if name == "factory_reset" and method == "POST":
        if body.get("password") != AUTH["password"]:
            return err(h, 403, "wrong_password", "Wrong password")
        SYS["coredump"] = False
        h.send(200, {"status": "rebooting"})
        return restart()  # the mock keeps the rest of its state
    return h.no_route()


# --- Network and setup ----------------------------------------------------------------------------

IPV4 = re.compile(r"^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$")
IP_FIELDS = ("ip", "netmask", "gateway", "dns1", "dns2")
NEAR = [{"ssid": "HomeNet", "rssi": -58, "channel": 6, "secure": True}, {"ssid": "HomeNet-Guest", "rssi": -66, "channel": 6, "secure": True},
        {"ssid": "Neighbour 5G", "rssi": -82, "channel": 11, "secure": True}, {"ssid": "Cafe Open", "rssi": -88, "channel": 1, "secure": False}]


def ip_ok(s):
    m = IPV4.match(s)
    return bool(m) and all(int(x) < 256 for x in m.groups())


def check_ip(part, c):
    """Field with a wrong address, None when all are right"""
    if c.get("dhcp", True):
        return None
    for k in ("ip", "netmask"):
        if not ip_ok(c.get(k, "")):
            return part + "." + k
    for k in ("gateway", "dns1", "dns2"):
        if c.get(k) and not ip_ok(c[k]):
            return part + "." + k
    return None


def net_status():
    lan, on_wlan = NET["lan"], NET["mode"] == "wlan"
    by_dhcp = {"dhcp": True, "netmask": "255.255.255.0", "gateway": "192.168.1.1", "dns1": "192.168.1.1", "dns2": ""}
    addr = {**by_dhcp, "ip": "192.168.1.50"} if lan["dhcp"] else dict(lan)
    return {"active": "wlan" if on_wlan else "lan", "mode": NET["mode"],
            "lan": {"present": True, "running": not on_wlan, "link": True, "ip": addr["ip"], "address": addr, "down_s": 0},
            "wlan": {"configured": bool(NET["wlan"]["ssid"]), "ssid": NET["wlan"]["ssid"], "state": "connected" if on_wlan else "off",
                     "ip": "192.168.1.77" if on_wlan else None, **({"rssi": -61} if on_wlan else {}),
                     "address": {**by_dhcp, "ip": "192.168.1.77"} if on_wlan else None},
            "ap": {"active": time.time() < AP["until"], "clients": 0}}


def put_net(h, body):
    # as net_config::parse: what the body leaves out is kept, null or "" clears an address
    mode = body.get("mode", NET["mode"])
    if mode not in ("auto", "lan", "wlan"):
        return field(h, "mode")

    def merged(part):
        c, new = dict(NET[part]), body.get(part) or {}
        for k in IP_FIELDS:
            if k in new:
                c[k] = new[k] or ""
        c["dhcp"] = new.get("dhcp", c["dhcp"])
        return c
    lan, wlan = merged("lan"), merged("wlan")
    if wrong := check_ip("lan", lan) or check_ip("wlan", wlan):
        return field(h, wrong)
    w = body.get("wlan") or {}
    if w.get("password") and len(w["password"]) < 8:
        return field(h, "wlan.password")
    if "ssid" in w:
        wlan["ssid"] = w["ssid"] or ""
    known = bool(w["password"]) if "password" in w else NET["wlan"]["password_set"]
    wlan["password_set"] = known and bool(wlan["ssid"])  # no network, no password
    if mode == "wlan" and not wlan["ssid"]:
        return err(h, 400, "wlan_not_configured", "Wi-Fi only needs a network")
    NET.update(mode=mode, lan=lan, wlan=wlan)
    return h.send(200, NET)


def net_route(h, method, name, q, body):
    if name == "status" and method == "GET":
        return h.send(200, net_status())
    if name == "settings":
        return put_net(h, body) if method == "PUT" else h.send(200, NET)
    if name == "scan":
        if method == "POST":
            if SCAN["state"] == "running" and time.time() - SCAN["t"] <= 1.5:
                return err(h, 409, "busy", "Scan already running")
            SCAN.update(state="running", t=time.time())
            return h.send(202, {"state": "running"})
        if SCAN["state"] == "running" and time.time() - SCAN["t"] > 1.5:
            SCAN["state"] = "done"
        nets = [n for n in NEAR if not DEMO or n["ssid"] != "Neighbour 5G"]  # three networks fit the setup card
        return h.send(200, {"state": SCAN["state"], "networks": nets if SCAN["state"] == "done" else []})
    if name == "wlan/test":
        if method == "POST":
            if not body.get("ssid"):
                return field(h, "wlan.ssid")
            if wrong := check_ip("wlan", body):
                return field(h, wrong)
            TEST.update(state="running", t=time.time(), ok=body["ssid"] != "Neighbour 5G" and body.get("password") != "wrongpass1")
            return h.send(202, {"state": "running"})
        if TEST["state"] == "running" and time.time() - TEST["t"] > 2:
            TEST["state"] = "ok" if TEST["ok"] else "failed"
        more = {"ok": {"ip": "192.168.1.77"}, "failed": {"reason": "wrong_password", "reason_id": 15}}
        return h.send(200, {"state": TEST["state"], **more.get(TEST["state"], {})})
    return h.no_route()


def setup_route(h, method, name, q, body):
    status = net_status()
    urls = [f"http://{hostname()}.local/", f"http://{status[status['active']]['ip']}/"]
    if method == "GET" and not name:
        return h.send(200, {"completed": SETUP["completed"], "password_set": AUTH["password_set"], "connected": True,
                            "hostname": hostname(), "urls": urls})
    if method == "POST" and name == "complete":
        SETUP["completed"] = True
        return h.send(200, {"status": "ok", "ap_off_in_s": 20, "urls": urls})
    return h.no_route()


# --- Updates --------------------------------------------------------------------------------------

# From an address: one ending in ".bin" downloads 1.6 MB in 6 s and restarts, anything else gets HTTP
# 404 after 2 s. The update source has release 0.6.0, its beta channel 0.7.0-rc.1, last checked 3 h ago; a
# check takes 2 s, a source not ending in ".json" fails. The channel can be chosen while the source is
# the one of the factory.
OTA_FACTORY = "https://example.com/releases/latest/download/manifest.json"
OTA = {"allow_http": False, "auto_check": True, "source": OTA_FACTORY, "beta": False,
       "t0": 0, "url": "", "by": "api", "rebooted": 0, "new_version": ""}
REL = {"checked_at": time.time() - 3 * 3600, "checking_until": 0, "error": None}
URL = re.compile(r"^https?://[^/\s:?#][^\s]{0,511}$", re.I)
IMAGE = 1658880  # bytes


def other_slot():
    return "ota_1" if SYS["partition"] == "ota_0" else "ota_0"


def ver_key(v):
    m = re.match(r"^v?(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?", v or "")
    return m and (int(m[1]), int(m[2]), int(m[3]), not m[4], m[4] or "")


def channel():
    return ("beta" if OTA["beta"] else "stable") if OTA["source"] == OTA_FACTORY else None


def ota_settings():
    return {"source": OTA["source"], "channel": channel(), "auto_check": OTA["auto_check"], "allow_http": OTA["allow_http"]}


def release_json():
    now = time.time()
    checking = now < REL["checking_until"]
    if REL["checking_until"] and not checking and REL["checked_at"] < REL["checking_until"]:  # check finished
        REL["checked_at"] = REL["checking_until"]
        REL["error"] = None if OTA["source"].endswith(".json") else "http_status"
    newest = SYS["version"] if DEMO else "0.7.0-rc.1" if channel() == "beta" else "0.6.0"
    known = bool(REL["checked_at"])
    j = {"source": bool(OTA["source"]), "channel": channel(), "board": device.board(), "variant": "N16R8", "current": SYS["version"],
         "auto_check": OTA["auto_check"], "checking": checking, "checked_at": int(REL["checked_at"]) if known else None,
         "latest": newest if known else None, "available": known and ver_key(newest) > ver_key(SYS["version"])}
    if known:
        j["notes"] = "https://example.com/releases/tag/v" + newest
    if REL["error"] and not checking:
        j.update(error=REL["error"], detail="HTTP 404")
    return j


def ota_status():
    if not OTA["t0"]:
        return {"state": "idle"}
    dt = time.time() - OTA["t0"]
    s = {"source": OTA["by"], "http": OTA["url"].lower().startswith("http://"), "received": 0, "total": IMAGE}
    if OTA["url"] == "no_update":
        return {"state": "failed", **s, "error": "no_update", "detail": ""}
    if not OTA["url"].lower().endswith(".bin"):
        if dt < 2:
            return {"state": "running", **s, "received": int(dt * 30000), "total": None}
        return {"state": "failed", **s, "error": "http_status", "detail": "HTTP 404"}
    if dt < 6:
        return {"state": "running", **s, "received": int(IMAGE * dt / 6)}
    if OTA["rebooted"] and time.time() > OTA["rebooted"]:  # the new firmware is up
        OTA["t0"] = 0
        return {"state": "idle"}
    if not OTA["rebooted"]:
        OTA["rebooted"] = time.time() + 7
        SYS.update(version=OTA["new_version"], partition=other_slot())
        threading.Timer(1.0, restart).start()
    return {"state": "rebooting", **s, "received": IMAGE}


def update_refused(h):
    """As the core before every update: one at a time, the last one has to be confirmed, and the device
    may be at work"""
    if ota_status()["state"] == "running":
        err(h, 409, "ota_in_progress", "An update is already in progress")
    elif SYS["unconfirmed"]:
        err(h, 409, "ota_unconfirmed", "The last update is still being checked, try again in a minute")
    elif reason := DEV.busy():
        err(h, 409, reason, "Update not allowed right now")
    else:
        return False
    return True


def download(h, url, version):
    OTA.update(t0=time.time(), url=url, rebooted=0, new_version=version)
    h.send(202, {"status": "started"})


def check_now():
    REL.update(checked_at=0, error=None, checking_until=time.time() + 2 if OTA["source"] else 0)


def put_ota(h, body):
    if ("source" in body or "allow_http" in body) and eng_locked(h):
        return None
    for k in ("auto_check", "allow_http"):
        if k in body and not isinstance(body[k], bool):
            return err(h, 400, "invalid_param", k)
    source, chosen = body.get("source", OTA["source"]), body.get("channel")
    if not isinstance(source, str) or source and not URL.match(source):
        return err(h, 400, "invalid_url", "source")
    if chosen is not None:
        if chosen not in ("stable", "beta"):
            return err(h, 400, "invalid_param", "channel")
        if source != OTA_FACTORY:
            return err(h, 409, "no_channel", "No channel to choose (own update source)")
    new_source = source != OTA["source"]
    beta = chosen == "beta" if chosen else OTA["beta"] and not new_source  # a new source starts on its stable channel
    new_channel = beta != OTA["beta"]
    OTA.update(source=source, beta=beta, **{k: body[k] for k in ("auto_check", "allow_http") if k in body})
    if new_source or new_channel:
        check_now()
    return h.send(200, ota_settings())


def ota_route(h, method, name, q, body):
    if name == "settings":
        return put_ota(h, body) if method == "PUT" else h.send(200, ota_settings())
    if name == "status" and method == "GET":
        return h.send(200, ota_status())
    if name == "release" and method == "GET":
        return h.send(200, release_json())
    if name in ("release/check", "release/install") and method == "POST":
        if not OTA["source"]:
            return err(h, 400, "no_source", "No update source set")
        if name == "release/check":
            if time.time() >= REL["checking_until"]:
                REL["checking_until"] = time.time() + 2
            return h.send(202, {"status": "started"})
        if update_refused(h):
            return None
        rel = release_json()
        return download(h, "https://example.com/firmware.bin" if rel["available"] else "no_update", rel["latest"])
    if name == "url" and method == "POST":
        if eng_locked(h):
            return None
        url = str(body.get("url", "")).strip()
        if not URL.match(url):
            return err(h, 400, "invalid_url", "Invalid URL (http:// or https://)")
        if url.lower().startswith("http://") and not OTA["allow_http"]:
            return err(h, 400, "http_not_allowed", "Plain http is not allowed (setting allow_http)")
        return None if update_refused(h) else download(h, url, "0.5.1-dev")
    if name == "firmware" and method == "POST":
        if update_refused(h):
            return None
        if len(body) < 32:
            return err(h, 413, "invalid_size", "Invalid file size")
        if body[0] != 0xE9:
            return err(h, 400, "not_esp_image", "Not an ESP image")
        time.sleep(1.0)  # writing
        SYS.update(version="0.5.1-dev", partition=other_slot())
        h.send(200, {"status": "ok", "reboot": True})
        return restart()
    return h.no_route()


# --------------------------------------------------------------------------------------------------

ROUTES = {"system": system_route, "auth": auth_route, "net": net_route, "ota": ota_route, "setup": setup_route}


def route(h, method, path, q, body):
    """Answers a request to the API of the core; True when the path belongs to it"""
    if not path.startswith("/api/v1/"):
        return False
    area, _, name = path[8:].partition("/")
    if area not in ROUTES:
        return False
    ROUTES[area](h, method, name, q, body)
    return True
