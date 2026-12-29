#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Uploads firmware to an LGAL device via OTA.

Usage:
    tools/ota_upload.py lgal-doser-eeff.local            # asks for the admin password
    tools/ota_upload.py lgal-doser-eeff.local --key      # asks for an API key with full access
    tools/ota_upload.py 192.168.1.50 --bin build/<project>.bin

Without --bin it takes the image of the last build in the build/ folder of the
device repository.

Login: the admin password or an API key that may do everything (created in the
web UI settings). The script asks for it without showing it; for scripts it
takes LGAL_API_KEY or LGAL_PASSWORD from the environment. A value right after --key or --password
works too, but stays in the history of the shell and shows in the list of
processes. The device password from the label never signs in: on a new device
choose the admin password in the setup wizard first (steps 1 and 2,
http://192.168.4.1/setup); updates work from then on, also before the rest of
the setup is done.
Afterwards the script waits until the device answers with the new version.
"""
import argparse
import getpass
import json
import os
import pathlib
import sys
import time
import urllib.error
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import device  # noqa: E402


class Client:
    """API key or session login (sessions live in RAM: after the reboot the
    client signs in again)."""

    def __init__(self, base, key=None, password=None):
        self.base, self.key, self.password, self.cookie = base, key, password, None

    def login(self):
        body = json.dumps({"password": self.password}).encode()
        req = urllib.request.Request(f"{self.base}/api/v1/auth/login", data=body, method="POST")
        req.add_header("Content-Type", "application/json")
        with urllib.request.urlopen(req, timeout=10) as r:
            cookie = r.headers.get("Set-Cookie", "")
        self.cookie = cookie.split(";", 1)[0]

    def request(self, path, data=None, method="GET", timeout=10, retry=True):
        if not self.key and not self.cookie:
            self.login()
        req = urllib.request.Request(f"{self.base}{path}", data=data, method=method)
        if self.key:
            req.add_header("X-API-Key", self.key)
        else:
            req.add_header("Cookie", self.cookie)
        if data is not None:
            req.add_header("Content-Type", "application/octet-stream")
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return r.status, r.read()
        except urllib.error.HTTPError as e:
            if e.code == 401 and retry and not self.key:
                self.cookie = None  # session lost (reboot)
                return self.request(path, data, method, timeout, retry=False)
            raise


def credentials(args):
    """(API key, admin password), one of them: from the option, else from the environment, else typed in."""
    if args.key is not None:
        return args.key or getpass.getpass("API key: "), None
    if args.password is not None:
        return None, args.password or getpass.getpass("Admin password of the device: ")
    key, password = os.environ.get("LGAL_API_KEY"), os.environ.get("LGAL_PASSWORD")
    if key or password:
        return key, password
    if not sys.stdin.isatty():
        sys.exit("Login missing: LGAL_API_KEY or LGAL_PASSWORD "
                 "(a new device needs its admin password from the setup first)")
    return None, getpass.getpass("Admin password of the device: ")


def info(client):
    _, body = client.request("/api/v1/system/info", timeout=5)
    return json.loads(body)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("host")
    ap.add_argument("--bin", help="firmware image (default: build/<project>.bin of the device repository)")
    ap.add_argument("--key", nargs="?", const="", help="sign in with an API key; asked for without a value")
    ap.add_argument("--password", nargs="?", const="",
                    help="sign in with the admin password (default); asked for without a value")
    args = ap.parse_args()

    image = pathlib.Path(args.bin or device.ROOT / "build" / f"{device.project()}.bin").read_bytes()
    key, password = credentials(args)
    client = Client(f"http://{args.host}", key=key, password=password)

    try:
        before = info(client)
    except urllib.error.HTTPError as e:
        sys.exit(f"Login failed ({e.code}): {e.read().decode(errors='replace')}")
    print(f"Device {before['device']['hostname']}: Firmware {before['firmware']['version']} "
          f"({before['firmware']['partition']})")
    print(f"Uploading {len(image) / 1024:.0f} KiB …")
    t0 = time.time()
    try:
        status, body = client.request("/api/v1/ota/firmware", data=image, method="POST", timeout=180)
    except urllib.error.HTTPError as e:
        sys.exit(f"Error {e.code}: {e.read().decode(errors='replace')}")
    print(f"Upload done after {time.time() - t0:.1f} s: {body.decode()}")

    print("Waiting for reboot …")
    time.sleep(5)
    deadline = time.time() + 90
    while time.time() < deadline:
        try:
            after = info(client)
            fw = after["firmware"]
            print(f"Device running: firmware {fw['version']} ({fw['partition']}, {fw['ota_state']})")
            if fw["partition"] == before["firmware"]["partition"]:
                print("WARNING: same partition as before – update was not applied or was rolled back.")
                sys.exit(1)
            print(f"The image is confirmed automatically after stable runtime (state now: {fw['ota_state']}).")
            return
        except Exception:
            time.sleep(2)
    sys.exit("Device does not answer after the update – wait for rollback and check the log.")


if __name__ == "__main__":
    main()
