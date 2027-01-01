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
- **Web server:** HTTP API with sign-in (admin password, API keys for reading, control or
  everything, engineering area), WebSocket, the maintenance, setup and login pages with their
  translations and the shared design of the brand repository.
- **Web UI:** the frame for the pages of a device: header with the menu and the switch between
  Simple and Pro, messages, dialogs, languages, live data, and the pages for everything the core
  does: settings, maintenance with updates and factory reset, access to the engineering area
  ([Web UI](#web-ui)).
- **Updates over the network:** upload, release manifest with stable and beta channel,
  rollback when a new image does not become reachable.
- **MQTT** with TLS, and over it [Home Assistant](#home-assistant): every device announces itself
  there with its entities.
- Settings, RAM log, event hook, status LED, button, supply voltage.
- **Display** with two buttons, for the devices that have one: brightness, a night mode and the pictures that
  every such device needs. A device without a display does not even build it ([Display](#display)).
- **Start:** the steps that every device takes, in the order the device calls them. After three
  crashes in a row it starts without the network and goes on with its work ([Start](#start)).
- **Build:** the ESP-IDF settings of all devices, and the choice of the circuit board and the module
  variant ([Build](#build)). The steps of the CI and of a release are there as well
  ([CI and releases](#ci-and-releases)).

Everything a device does on its own (its hardware, its API, its pages of the web UI) stays in the
device repository.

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
| `CONFIG_LGAL_DEVICE_KINDS` (e.g. `ph=pH,ec=EC`), only when several devices are built from the same board and firmware: the host name is then `lgal-<type>-<kind>-xxxx`, the model name `LGAL Meter pH`. `tools/provision.py --kind` stores which one a device is and changes it later | `sdkconfig.defaults` |
| `CONFIG_LGAL_PRODUCT_NAME`: mDNS service name until the device has a name | `sdkconfig.defaults` |
| `CONFIG_LGAL_LED_ACTIVE_NAME` (e.g. `dosing`): API name of the LED state while the device is at work, `active` by default, empty for a device without that state | `sdkconfig.defaults` |
| `CONFIG_LGAL_OTA_SOURCE`, `CONFIG_LGAL_OTA_SOURCE_BETA`: release manifests | `sdkconfig.defaults` |
| The circuit boards with model name and pins, the module variants, the partition table ([Build](#build)) | `boards/`, `variants/`, `partitions.csv` |
| `LGAL_OPTIONAL`: parts of the core that not every device has, so far the [display](#display) | `CMakeLists.txt` |
| `CONFIG_LGAL_WEB_UI_DIR` (e.g. `components/webui/www`): folder of its [web UI](#web-ui); without one the start page is the maintenance page | `sdkconfig.defaults` |
| The [brand repository](https://github.com/ssiergl/lgal-brand) as submodule `brand/` (or `LGAL_BRAND_DIR`) | device repository |
| Hooks: OTA guard and lock, restart and factory reset, links and info of the maintenance page, its own texts (`sysapi::add_i18n`), its entities, topics and commands for [Home Assistant](#home-assistant) | application code |

The headers in `include/lgal/` describe each module. The pins that all boards of the series share
are in `lgal/base_pins.h`, the device names those of its own parts. ESP-IDF 6.1 or newer; the
managed components are listed in `idf_component.yml`. A minimal device with all of it is
`tests/firmware/`: its `main.cpp` starts every module and sets each hook.

## Build

`cmake/device.cmake` sets up the build of every device the same way. The `CMakeLists.txt` of a device
includes it before the file of ESP-IDF, which reads the settings right away:

```cmake
cmake_minimum_required(VERSION 3.22)
set(BOARD "x1v1" CACHE STRING "Board the firmware is built for, see boards/")
include(components/lgal_core/cmake/device.cmake)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lgal_example)
```

- **Settings:** `sdkconfig.defaults` of the core has what all devices share: flash and PSRAM, the way
  back after an update, crash report, watchdogs, stack check, network and web server. Then come the
  `sdkconfig.defaults` of the device and the file of the module variant; what comes later wins. The
  target (`CONFIG_IDF_TARGET="esp32s3"`) stands in the file of the device, `idf.py` looks for it there.
- **Module variant** (flash size): `idf.py -B build-N8R8 -DVARIANT=N8R8 build` adds
  `variants/N8R8.defaults`, which names the flash size and the partition table. Without `VARIANT` the
  build is for 16 MB flash and `partitions.csv`.
- **Circuit board:** `idf.py -DBOARD=x1v1 build` reads `boards/x1v1.cmake`. It sets
  `LGAL_BOARD_MODEL`, the model name, and `LGAL_BOARD_HEADER`, the header with the pins of the device
  (`#include LGAL_BOARD_HEADER`). The code gets both, and the board ID as `LGAL_BOARD_ID`.
- **Partition table:** a file of each device, since an update over the network cannot change it. The
  core needs the partitions of `tests/firmware/partitions.csv`.
- **Optional parts:** every device uses all of the core, except for the folders in `optional/`. A device that
  needs one names it in `LGAL_OPTIONAL` before the `include()`; the others do not build it, do not load the
  components it needs and have nothing of it in their web UI. Its settings come after those of the core.

## Start

`lgal/start.h` has the steps that every device takes from power-on to its loop. The device calls
them in its `app_main` and puts its own in between, so the order stays readable there:

```cpp
#include "lgal/start.h"

extern "C" void app_main(void) {
    outputs_off();                         // the device: safe before anything else
    lgal::start::basics();                 // light, log, settings, names, sign-in
    lgal::start::Supply supply;
    supply.limits = {.missing_mv = 12000, .low_mv = 20000};
    supply.lost = outputs_off;             // the supply went away while the device runs
    const bool powered = lgal::start::check_supply(supply);
    lgal::start::clock_module();
    if (powered) start_sensors();          // the device
    lgal::start::network();
    lgal::start::time_sync();
    lgal::start::mqtt({.product = "LGAL Example"});  // Home Assistant, with what the device adds to it
    if (httpd_handle_t server = lgal::start::web_server()) register_api(server);  // the device
    lgal::start::confirm_update(works);    // a new firmware only counts once works() is true
    lgal::start::watch_button();
    lgal::start::ready();
    for (;;) {
        lgal::start::poll(busy());         // supply and emergency mode
        lgal::start::status_light(alarm(), warning());
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
```

A part that does not start is only missing, the device goes on without it: LAN or Wi-Fi, the clock
module, the web server. **Emergency mode:** when a device crashes three times in a row, each time
less than 10 minutes after its start, it starts without the network and all that belongs to it (LAN,
Wi-Fi, web server, MQTT, updates), because that is where most can go wrong. It goes on with its work,
the light blinks red. After an hour, as soon as the device is not busy, it restarts with the network;
one more crash leads back at once. Three crashes without the network as well mean that it is not the
cause, and it starts with it again. A power cut or the button held for 3 seconds ends the emergency
mode at once. A device that is not set up yet never goes into it (`lgal/emergency.h`).

## Home Assistant

As soon as the settings name an MQTT broker, a device sends its states there and announces itself in Home
Assistant (MQTT discovery). `lgal/ha.h` does what is the same for all of them: the entities alarm,
warning, supply voltage and update of the firmware with their topics, the command that installs an
update, and when which message is due. The device adds its own:

```cpp
#include "lgal/ha.h"
using namespace lgal;

void add_entities(ha::Entities& e) {
    if (Json* j = e.add("level", "sensor"))
        j->kv("name", "Water level").kv("state_topic", e.topic("tank/level")).kv("unit_of_measurement", "cm").end();
    // only while the user allows control over MQTT; without it Home Assistant removes the button
    if (Json* j = e.add("refill", "button", e.info().control))
        j->kv("name", "Refill").kv("command_topic", e.topic("tank/refill/set")).end();
}

bool put_topics(ha::Topics& t) {
    t.put("tank/level", std::to_string(level_cm()));  // only sent when it changed, and every 5 minutes
    return false;                                     // nothing more to send right now
}

bool run_command(std::string_view topic, std::string_view payload) {
    if (topic != "tank/refill/set" || payload != "PRESS") return false;  // is logged as ignored
    refill();
    return true;
}
```

It hands them over at the [start](#start): `start::mqtt({.product = "LGAL Example", .entities =
add_entities, .topics = put_topics, .commands = {"tank/refill/set"}, .command = run_command})`. Alarm and
warning come from `start::status_light()`, so Home Assistant says the same as the light.

## Display

For devices with a display with ST7796S (480 × 320) on an SPI bus of its own and two buttons below it, drawn with
[LVGL](https://lvgl.io). The device switches it on in its `CMakeLists.txt`:

```cmake
set(LGAL_OPTIONAL lgal_display)
include(components/lgal_core/cmake/device.cmake)
```

What the display shows is up to the device. A task calls it regularly, with the two buttons:

```cpp
#include "lgal/display/display.h"

namespace ui = lgal::display;

class Tank : public ui::Show {
public:
    explicit Tank(lv_obj_t* screen) : frame_(screen, {}), info_(frame_) { frame_.buttons({"Setup"}, {}); }

    void update(ui::Keys& keys, uint32_t now_ms) override {
        const ui::Device device = ui::this_device();
        frame_.state(ui::kOk, "All OK");
        frame_.corner(ui::corner(device).c_str());
        info_.update(device);
        if (keys.pressed() == ui::Key::Left) lgal::net::start_setup_ap(true);
        frame_.pressed(static_cast<int>(keys.down()), keys.progress());
    }
    bool alarm() const override { return false; }  // true: it is bright
    bool busy() const override { return false; }   // somebody works with it: it stays bright

private:
    ui::Frame frame_;
    ui::Info info_;
};

ui::start(kPins, [](lv_obj_t* screen) -> std::unique_ptr<ui::Show> { return std::make_unique<Tank>(screen); });
ui::register_handlers(server);  // after start::web_server()
```

- **Pictures:** `lgal/display/look.h` has colours, fonts and the frame with the state at the top and what the two
  buttons do at the bottom, `lgal/display/pictures.h` the pictures of every device: its start with the logo, a menu,
  a table, a message, what it knows about itself, the setup Wi-Fi and an update.
- **Buttons:** pressed, or held for 3 seconds for what must not happen by accident; the frame shows how long that
  still takes. Both together for 5 seconds start the display again, which it also does once a day by itself.
- **Brightness:** 25 % at first, because its light ages, and full for a minute after a press, during an alarm and
  as long as somebody works with it. At night it can be darker or off, then the first press only switches it on. The
  web UI has a card for it (`www/`, `GET/PUT /api/v1/system/display`).
- **Texts** are in the language of the web UI. Those of the device are in `lang/<code>.json` of a component,
  English in `en.json`. `lgal_display_texts("${COMPONENT_DIR}/lang" "tank" "tank_texts")` in its `CMakeLists.txt`
  makes `tank_texts.h` out of them, with `text(Text::name)`. The build stops at a character that is in no font.
- **Fonts:** [Inter](https://rsms.me/inter/) in five sizes, for Chinese
  [Noto Sans CJK](https://github.com/notofonts/noto-cjk). Of the Chinese characters there are only those that the texts
  need, `src/fonts/characters_zh.txt` lists them. `tools/fonts.sh` makes the fonts out of the font files.
- **On a computer:** `host/` draws the same pictures without a device, for a mock and for tests. The
  [LGAL Meter](https://github.com/ssiergl/lgal-meter) shows how, in `tools/mock/display/` and `tests/display/`.

## Web UI

The web UI runs in the browser without a build step: JavaScript modules with
[Preact](https://preactjs.com) and [htm](https://github.com/developit/htm). `www/index.html` and
`www/ui/` are the same for every device; an optional part that the device uses adds its own files and
texts to them (`optional/<part>/www/`). The folder named in `CONFIG_LGAL_WEB_UI_DIR` holds what the
device adds:

| File of the device | What |
|---|---|
| `app.js` | starts the web UI with the pages of the device |
| `style.css` | its styles, after those of the core |
| `lang/<code>.json` | the translations of its texts |
| any other | its modules, served under `/ui/` |

`app.js` hands the pages to the frame, `lib/device.js` lists all that a device can set. A module of
the core is imported as `lgal/…`:

```js
import { startApp } from 'lgal/app.js';
import { html } from 'lgal/lib/html.js';
import { add, t } from 'lgal/lib/i18n.js';

add({ en: { 'nav.history': 'History', 'tank.title': 'Tank {n}' } });

startApp({
  name: 'LGAL Example',  // in the header until the device has a name
  pages: {
    home: { icon: 'M4 4h16v16H4z', view: () => html`<h1>${t('tank.title', { n: 1 })}</h1>` },
    history: { icon: 'M4 20h16', view: () => html`<h1>${t('nav.history')}</h1>` },
  },
});
```

- **Texts:** English stands in the code, the other languages in `lang/<code>.json` with the same
  keys. A device replaces a text of the core by adding one with the same key, for example to say in
  a message what it stops doing.
- **Settings:** the page has the cards of the core (appearance, time, status LED, the display of a device
  that has one, sign-in, network, MQTT, API keys, device name). `settings` is a component with the cards
  of the device, `topics` lists the MQTT topics it adds. The status LED calls the state of the device at
  work `led.s.active` and `led.n.active`, texts to replace. Without such a state
  (`CONFIG_LGAL_LED_ACTIVE_NAME` is empty) the explanation of the colours leaves it out.
- **Maintenance and engineering:** `busy` tells the update cards when the device is at work.
  `engineering` is a component with the sections of the engineering page, which the core shows once
  the area is unlocked.
- **Data:** `lib/store.js` holds what several pages show and loads it again on its own; the device
  adds its data with `addData()` and takes the live values from `onLive()` of `lib/api.js`.
- **Addresses** are relative (`api/v1/…`, `ui/…`), so the web UI also works behind a proxy path, as
  in Home Assistant.
- **Scripts** run only from the files of the firmware (Content Security Policy): attributes with
  code (`onclick="…"`) and scripts of other sites do not work.

`tests/firmware/www/` is the smallest web UI.

### Pages without a device

`tools/mock/server.py` plays a device on the computer: it serves the pages straight from the working
tree, so an edit shows after a reload, and answers the API and the WebSocket of the core from memory.
Name, kinds and web UI come from the files of the device repository:

```sh
python3 components/lgal_core/tools/mock/server.py   # http://127.0.0.1:8767/
```

A device with an API of its own adds it in a script, which is then the one to start:

```python
class Tank(server.Device):
    def live(self):  # its part of the status message
        return {"level_cm": 12}

    def route(self, h, method, path, q, body):
        if (method, path) != ("GET", "/api/v1/tank"):
            return False
        h.send(200, {"level_cm": 12})
        return True

server.serve(Tank())
```

`class Device` in `server.py` lists all a device can add, `tests/firmware/mock.py` is a complete
example. The environment sets the state in which the mock starts, for example `MOCK_FACTORY=1` for a
device before its setup.

## Tools

The tools in `tools/` work for the device repository in which the core is checked out. What differs
between devices they read from its files: `CMakeLists.txt`, `sdkconfig.defaults`, `version.txt`,
`boards/` and `variants/`.

| Tool | What it does |
|---|---|
| `provision.py` | writes the device secret, the kind of the device and the revision of the circuit board into the factory partition after the first USB flash, or later to change them, and prints the values for the label; a device can add numbers of its own (class `Value`) |
| `ap_password.py` | computes the values for the label again from the MAC address |
| `ota_upload.py` | installs a build over the network |
| `release.sh` | builds the release files of every board and module variant into `dist/`, with the update manifest (`make_manifest.py`) and the SBOM of each build (`sbom.py`) |
| `publish_release.py` | publishes these files as GitHub release, with a text from `CHANGELOG.md` and the commits (`release_notes.py`), and updates the beta channel (`channel_manifest.py`). A run that stopped halfway can be started again |
| `check_image_size.py` | fails when an image fills its OTA slot beyond a limit |
| `mock/server.py` | plays a device for its web pages, see "Pages without a device" |
| `pack_web.py` | packs files of the web pages for the firmware, the build calls it |
| `csp.py` | writes the Content Security Policy of the pages, the build calls it |
| `check_translations.py` | compares the translations of the web UI and of a display with the English texts, those of the core and of the device |
| `third_party_notices.py` | writes `THIRD-PARTY-NOTICES.txt` from the license files of all parts of the firmware |

## Tests

| What | Run |
|---|---|
| Host tests of the parts without ESP-IDF calls: JSON, sign-in, query parameters, network and MQTT settings, DNS answers, names, WebSocket, OTA manifest, time zones, clock module, supply voltage, random source, emergency mode, buttons and brightness of the display; the common start and Home Assistant with stand-ins for the other modules | `tests/host/run.sh` (`SAN=1`: with AddressSanitizer and UndefinedBehaviorSanitizer) |
| Fuzzer of the parsers that see input from outside the device | `tests/fuzz/run.sh [rounds] [seed]` |
| Static analysis | `tests/lint/cppcheck.sh`, for the web UI ESLint (`tests/lint/eslint.config.js`) and `python3 tools/check_translations.py` |
| The tools, against a made-up device repository; the mock and the pages against the firmware | `python3 -m pytest tests/tools` |
| The pages in the browser, against the mock: Chromium, WebKit (Safari, iPhone) and Firefox | Playwright, see `tests/e2e/playwright.config.js` |
| Build check of the minimal device (the folder of the core must be named `lgal_core`) | `idf.py -C tests/firmware -DLGAL_BRAND_DIR=<lgal-brand checkout> build` |

The CI runs all of it on each push and pull request, every job in Debian
(`.github/workflows/ci.yml`).

A device takes over what the core has, so that its own tests cover only what it adds itself:

- **Fuzzer:** it builds on the engine in `tests/fuzz/fuzz.h`.
- **API:** `tests/tools/api_contract.py` compares firmware, pages and mock, for the core and for the API of
  the device. Every address the pages call exists in the firmware, and the mock answers each one with
  the names and the access the firmware has. The file says how a device takes these tests over.
- **Browser:** the pages of the core are tested here, a device tests its own ones with the same set-up.
  `tests/e2e/playwright.config.js` of the device names the script of its mock, the tests lie in
  `tests/e2e/specs/`, and a `package.json` beside them says `"type": "module"`. `fixtures.js` of the core
  gives every test a mock of its own, set up and signed in, and lets it fail when the page logs an error;
  `checks.js` looks at accessibility and at the size of a phone. Playwright is installed once, in the
  core; `config.js` says how to start it.

```js
import { expect, open, test } from '../../../components/lgal_core/tests/e2e/fixtures.js';

test('the level is shown', async ({ page }) => {
  await open(page);
  await expect(page.getByText('12 cm')).toBeVisible();
});
```

## CI and releases

The steps of the CI and of a release are the same for every device and come from the core, as actions
in `.github/actions/`. The workflows of a device say which of them it runs and with what. Every job
runs in a Debian container, which needs git for the checkout with the submodules:

```yaml
jobs:
  checks:
    runs-on: ubuntu-24.04
    container: debian:trixie
    steps:
      - name: Install git
        run: |
          apt-get update -qq
          DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends ca-certificates git
      - uses: actions/checkout@v7
        with:
          submodules: true
      - uses: ./components/lgal_core/.github/actions/checks
        with:
          python-tests: tests/tools
          web-ui: components/webui/www
```

| Action | What it does |
|---|---|
| `host-tests` | runs `tests/host/run.sh` under both sanitizers and a short round of `tests/fuzz/run.sh` |
| `checks` | runs `tests/lint/cppcheck.sh`; with `python-tests` the tests of the Python tools in that folder; with `web-ui` ESLint for these folders and the check of the translations |
| `e2e` | runs the browser tests of the web UI in `tests/e2e` (Playwright) in Chromium, WebKit and Firefox |
| `firmware` | builds the firmware for one `board` and one `variant`, checks its size and writes its SBOM |
| `release-build` | builds the files of a release for the pushed tag (`tools/release.sh`) |
| `release-publish` | publishes them and updates the beta channel (`tools/publish_release.py`). The job needs `contents: write` and a checkout with `fetch-depth: 0` |
| `esp-idf` | installs ESP-IDF; the actions that build use it |

The workflows of the [doser](https://github.com/ssiergl/lgal-doser/tree/main/.github/workflows) use all
of them.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). The logo belongs to the brand repository and is not
covered by this license.
