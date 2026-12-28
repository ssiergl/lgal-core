#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Writes the device secret into the factory partition "fctry" of a freshly
flashed LGAL device and prints the label values.

The secret is HMAC-SHA256(master, b"LGAL-DEVICE" + base MAC) with the
manufacturer master from factory.secret (root of the device repository, not
in git, never in the firmware), so tools/ap_password.py can compute the
passwords again later from the MAC alone. The firmware reads the secret at
every start; neither the factory reset nor an OTA update touches the partition.

--board-rev also stores the revision of the circuit board, 1.0 without it.

Run it after the firmware flash: a merged image (…-full.bin written at 0x0)
also overwrites "fctry", so provision again with the same values. Needs the
ESP-IDF environment (export.sh).

Usage:
    tools/provision.py -p /dev/cu.usbmodem1101
    tools/provision.py -p /dev/cu.usbmodem1101 --board-rev 1.1
    tools/provision.py -p /dev/cu.usbmodem1101 --master-file /path/to/master
    tools/provision.py --mac AA:BB:CC:DD:EE:FF --dry-run   # only build and print
"""
import argparse
import csv
import os
import pathlib
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import ap_password  # noqa: E402
import device  # noqa: E402

# read by lgal::device (src/device.cpp)
PARTITION = "fctry"
NAMESPACE = "lgal"
KEY = "secret"
KEY_BOARD_REV = "board_rev"  # revision times ten


def parse_board_rev(text: str) -> int:
    """'1.1' -> 11 (revision times ten)."""
    m = re.fullmatch(r"\s*([1-9])\.([0-9])\s*", text)
    if not m:
        raise ValueError(f"board revision as major.minor, e.g. 1.1: {text!r}")
    return int(m.group(1)) * 10 + int(m.group(2))


def factory_partition():
    """Offset and size of "fctry", equal in all partition tables."""
    found = set()
    for table in sorted(device.ROOT.glob("partitions*.csv")):
        for row in csv.reader(line for line in table.read_text().splitlines() if not line.startswith("#")):
            if row and row[0].strip() == PARTITION:
                found.add((int(row[3], 0), int(row[4], 0)))
    if len(found) != 1:
        sys.exit(f"partition '{PARTITION}' is not the same in all partition tables: {found}")
    return found.pop()


def esptool(args, port, capture=False):
    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "-p", port] + args
    r = subprocess.run(cmd, check=False, text=True, capture_output=capture)
    if r.returncode != 0:
        sys.exit(f"esptool failed: {' '.join(args)}" + (f"\n{r.stdout}{r.stderr}" if capture else ""))
    return r.stdout if capture else ""


def read_mac(port) -> bytes:
    out = esptool(["read-mac"], port, capture=True)
    m = re.search(r"^BASE MAC:\s*([0-9a-fA-F:]{17})", out, re.M) or re.search(r"^MAC:\s*([0-9a-fA-F:]{17})", out, re.M)
    if not m:
        sys.exit("no MAC in the esptool output:\n" + out)
    return ap_password.parse_mac(m.group(1))


def nvs_image(secret: str, board_rev: int, size: int, out: pathlib.Path) -> None:
    idf = os.environ.get("IDF_PATH")
    if not idf:
        sys.exit("IDF_PATH is not set (source export.sh first)")
    gen = pathlib.Path(idf) / "components" / "nvs_flash" / "nvs_partition_generator" / "nvs_partition_gen.py"
    src = out.with_suffix(".csv")
    rows = f"key,type,encoding,value\n{NAMESPACE},namespace,,\n{KEY},data,string,{secret}\n"
    if board_rev:
        rows += f"{KEY_BOARD_REV},data,u8,{board_rev}\n"
    src.write_text(rows)
    try:
        r = subprocess.run([sys.executable, str(gen), "generate", str(src), str(out), hex(size)],
                           check=False, text=True, capture_output=True)
    finally:
        src.unlink()
    if r.returncode != 0 or not out.exists():
        sys.exit("nvs_partition_gen failed:\n" + r.stdout + r.stderr)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-p", "--port", help="serial port of the device")
    ap.add_argument("--mac", help="base MAC instead of reading it from the device")
    ap.add_argument("--master-file", default=str(ap_password.MASTER_FILE),
                    help="manufacturer master (default: factory.secret)")
    ap.add_argument("--board-rev", help="revision of the circuit board, e.g. 1.1 (default: 1.0)")
    ap.add_argument("--dry-run", action="store_true", help="build the partition image, write nothing")
    args = ap.parse_args()
    if not args.port and not (args.dry_run and args.mac):
        sys.exit("--port is needed (or --mac with --dry-run)")
    try:
        board_rev = parse_board_rev(args.board_rev) if args.board_rev else 0
    except ValueError as e:
        sys.exit(str(e))

    master = ap_password.read_master(args.master_file)
    offset, size = factory_partition()
    mac = ap_password.parse_mac(args.mac) if args.mac else read_mac(args.port)
    secret = ap_password.device_secret(master, mac)

    with tempfile.TemporaryDirectory() as tmp:
        image = pathlib.Path(tmp) / "fctry.bin"
        nvs_image(secret, board_rev, size, image)
        if args.dry_run:
            print(f"Partition image ok ({image.stat().st_size} bytes for 0x{offset:X}), nothing written.")
        else:
            esptool(["write-flash", hex(offset), str(image)], args.port)
            print(f"Device secret written to '{PARTITION}' at 0x{offset:X}.")
    rev = board_rev or 10
    print(f"Board revision: {rev // 10}.{rev % 10}")
    print()
    ap_password.print_label(mac, secret, engineering=True)


if __name__ == "__main__":
    main()
