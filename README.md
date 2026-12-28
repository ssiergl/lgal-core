<!-- SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

<p align="center"><a href="https://github.com/ssiergl/lgal-brand"><img src="https://raw.githubusercontent.com/ssiergl/lgal-brand/main/logo/lgal-plaque.svg" width="200" alt="LG Aquatic Life"></a></p>

# LGAL Core

*English · [Deutsch](README.de.md)*

The shared firmware base of the **LG Aquatic Life** devices: an ESP-IDF component for the
ESP32-S3 that each device repository includes as a Git submodule under
`components/lgal_core`. It started in the [LGAL Doser](https://github.com/ssiergl/lgal-doser)
and keeps its history from there.

## What it does

- **Network:** Ethernet (W5500) as the main connection, Wi-Fi as fallback, setup access point
  with captive portal, mDNS.
- **Clock:** time via NTP, a DS3231 module on the I²C bus that keeps it without a network and
  whose drift is trimmed, time zones with summer time.
- **Web server:** HTTP API with sign-in (admin password, API keys, engineering area),
  WebSocket, the maintenance, setup and login pages with their translations and the shared
  design of the brand repository.
- **Updates over the network:** upload, release manifest with stable and beta channel,
  rollback when a new image does not become reachable.
- **MQTT** with TLS, settings, RAM log, event hook, status LED, button, supply voltage.

Everything a device does on its own (its hardware, its API, its web UI) stays in the device
repository.

## Use in a device

```sh
# in the device repository
git submodule add https://github.com/ssiergl/lgal-core.git components/lgal_core
```

Clone a device with `git clone --recursive`, or run `git submodule update --init` in an
existing checkout. A newer core: `git submodule update --remote components/lgal_core` and a
commit in the device repository.

The device provides:

| What | Where |
|---|---|
| `CONFIG_LGAL_DEVICE_TYPE` (e.g. `doser`): host name `lgal-<type>-xxxx`, MQTT namespace | `sdkconfig.defaults` |
| `CONFIG_LGAL_PRODUCT_NAME`: mDNS service name until the device has a name | `sdkconfig.defaults` |
| `CONFIG_LGAL_LED_ACTIVE_NAME` (e.g. `dosing`): API name of the LED state while the device is at work, `active` by default | `sdkconfig.defaults` |
| `CONFIG_LGAL_OTA_SOURCE`, `CONFIG_LGAL_OTA_SOURCE_BETA`: release manifests | `sdkconfig.defaults` |
| `LGAL_BOARD_ID`, `LGAL_BOARD_MODEL`: compile definitions of the board | project `CMakeLists.txt` |
| `CONFIG_LGAL_WEB_UI_DIR` (e.g. `components/webui/www`): folder of its web UI, whose `index.html` becomes the start page; without one that is the maintenance page | `sdkconfig.defaults` |
| The [brand repository](https://github.com/ssiergl/lgal-brand) as submodule `brand/` (or `LGAL_BRAND_DIR`) | device repository |
| Hooks: OTA guard and lock, links and info of the maintenance page, its own texts (`sysapi::add_i18n`) | application code |

The headers in `include/lgal/` describe each module. The pins that all boards of the series share
are in `lgal/base_pins.h`, the device names those of its own parts. ESP-IDF 6.1 or newer; the
managed components are listed in `idf_component.yml`. A minimal device with all of it is
`tests/firmware/`: its `sdkconfig.defaults` lists the ESP-IDF options the core needs, its
`main.cpp` starts every module and sets each hook.

## Tools

The tools in `tools/` work for the device repository in which the core is checked out. What differs
between devices they read from its files: `CMakeLists.txt`, `sdkconfig.defaults`, `version.txt`,
`boards/` and `variants/`.

| Tool | What it does |
|---|---|
| `provision.py` | writes the device secret and the revision of the circuit board into the factory partition after the first USB flash and prints the values for the label; a device can add numbers of its own (class `Value`) |
| `ap_password.py` | computes the values for the label again from the MAC address |
| `ota_upload.py` | installs a build over the network |
| `release.sh` | builds the release files of every board and module variant into `dist/`, with the update manifest (`make_manifest.py`) and the SBOM of each build (`sbom.py`) |
| `release_notes.py`, `channel_manifest.py` | the text of a GitHub release from `CHANGELOG.md` and the commits, the manifest of the beta channel |
| `check_image_size.py` | fails when an image fills its OTA slot beyond a limit |
| `pack_web.py` | packs files of the web pages for the firmware, the build calls it |
| `third_party_notices.py` | writes `THIRD-PARTY-NOTICES.txt` from the license files of all parts of the firmware |

## Tests

| What | Run |
|---|---|
| Host tests of the parts without ESP-IDF calls: JSON, sign-in, query parameters, network and MQTT settings, DNS answers, names, WebSocket, OTA manifest, time zones, clock module, supply voltage, random source | `tests/host/run.sh` (`SAN=1`: with AddressSanitizer and UndefinedBehaviorSanitizer) |
| Fuzzer of the parsers that see input from outside the device | `tests/fuzz/run.sh [rounds] [seed]` |
| Static analysis | `tests/lint/cppcheck.sh` |
| The tools, against a made-up device repository | `python3 -m pytest tests/tools` |
| Build check of the minimal device (the folder of the core must be named `lgal_core`) | `idf.py -C tests/firmware -DLGAL_BRAND_DIR=<lgal-brand checkout> build` |

The CI runs all of it on each push and pull request, every job in Debian
(`.github/workflows/ci.yml`). For the devices: their fuzzer builds on the engine in
`tests/fuzz/fuzz.h`, their CI installs ESP-IDF with `.github/actions/esp-idf`.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). The logo belongs to the brand repository and is not
covered by this license.
