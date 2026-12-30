# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Mock of /api/v1/mqtt (settings, status, CA). Host names steer the simulated connection:
# "...fail..." -> dns error, "...auth..." -> auth error, "...slow..." -> stays connecting;
# everything else connects after 2 s.
import re
import time

import sys_mock
from sys_mock import device, err, field

CFG = {"enabled": False, "host": "", "port": 0, "tls": "off", "username": "", "password": "",
       "base_topic": "", "discovery": True, "discovery_prefix": "homeassistant", "control": False}
CA = {"pem": ""}
ST = {"connects": 0, "saved": time.time()}
HOST = re.compile(r"^(?=.{1,64}$)([A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?)(\.[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*$")


def _base(host):
    """Default base topic of a host name (mqtt::default_base)"""
    return f"lg-aquatic-life/{device.device_type()}/{host}"


def _topic_ok(t, mx):
    return 0 < len(t) <= mx and not t.startswith("/") and not t.endswith("/") and "//" not in t and \
        all(33 <= ord(c) < 127 and c not in "+#" for c in t)


def _status():
    host = CFG["host"]
    if not CFG["enabled"]:
        return {"state": "disabled", "error": None}
    if "fail" in host:
        return {"state": "connecting", "error": "dns"}
    if "auth" in host:
        return {"state": "connecting", "error": "auth"}
    if "slow" in host or time.time() - ST["saved"] < 2:
        return {"state": "connecting", "error": None}
    return {"state": "connected", "error": None}


def _doc():
    settings = {k: v for k, v in CFG.items() if k != "password"}
    ca = {"present": bool(CA["pem"])}
    if CA["pem"]:
        ca.update(count=CA["pem"].count("-----BEGIN CERTIFICATE-----"), subject="Test Root CA", valid_to="2036-11-07")
    return {"settings": {**settings, "password_set": bool(CFG["password"])},
            "base_topic": CFG["base_topic"] or _base(sys_mock.DEFAULT_HOST), "name_topic": _base(sys_mock.hostname()),
            "port": CFG["port"] or (1883 if CFG["tls"] == "off" else 8883),
            "status": {**_status(), "since_s": int(time.time() - ST["saved"]), "connects": ST["connects"]}, "ca": ca}


def _put(h, body):
    c = dict(CFG)
    for k in ("enabled", "discovery", "control"):
        c[k] = body.get(k, c[k])
        if not isinstance(c[k], bool):
            return field(h, k)
    for k, mx in (("host", 64), ("username", 64), ("password", 64), ("base_topic", 64), ("discovery_prefix", 32)):
        c[k] = body.get(k, c[k])
        if not isinstance(c[k], str) or len(c[k]) > mx:
            return field(h, k)
    c["port"], c["tls"] = body.get("port", c["port"]), body.get("tls", c["tls"])
    if not isinstance(c["port"], int) or isinstance(c["port"], bool) or not 0 <= c["port"] <= 65535:
        return field(h, "port")
    if c["tls"] not in ("off", "bundle", "custom"):
        return field(h, "tls")
    if not c["username"]:
        c["password"] = ""
    if c["host"] and not HOST.match(c["host"]) or c["enabled"] and not c["host"]:
        return field(h, "host")
    if c["base_topic"] and not _topic_ok(c["base_topic"], 64):
        return field(h, "base_topic")
    if not _topic_ok(c["discovery_prefix"], 32):
        return field(h, "discovery_prefix")
    if c["enabled"] and c["tls"] == "custom" and not CA["pem"]:
        return err(h, 400, "ca_missing", field="tls")
    CFG.update(c)
    ST["saved"] = time.time()
    if c["enabled"]:
        ST["connects"] += 1
    return h.send(200, _doc())


def _put_ca(h, pem):
    if "-----BEGIN CERTIFICATE-----" not in pem or "-----END CERTIFICATE-----" not in pem or len(pem) >= 8192:
        return err(h, 400, "invalid_certificate", "No valid PEM certificate")
    CA["pem"] = pem
    ST["saved"] = time.time()
    return h.send(200, _doc())


def route(h, method, path, q, body):
    """Answers a request to /api/v1/mqtt; True when the path belongs to it"""
    if path == "/api/v1/mqtt" and method in ("GET", "PUT"):
        _put(h, body) if method == "PUT" else h.send(200, _doc())
    elif path == "/api/v1/mqtt/ca" and method == "PUT":
        _put_ca(h, body.decode("utf-8", "replace"))
    elif path == "/api/v1/mqtt/ca" and method == "DELETE":
        if CFG["enabled"] and CFG["tls"] == "custom":
            err(h, 409, "ca_in_use", "The certificate is used by the active connection")
        else:
            CA["pem"] = ""
            h.send(200, _doc())
    else:
        return False
    return True
