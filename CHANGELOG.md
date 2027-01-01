<!-- SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Changelog

All notable changes to LGAL Core. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), versions follow
[Semantic Versioning](https://semver.org/). The current version is in `idf_component.yml`, and
every version has a tag `v<version>`.

## 3.5.0 – 2027-01-01

### Added

- `CONFIG_LGAL_LED_ACTIVE_NAME` may be empty, for a device whose light has no state for being at work. The
  explanation of the colours in the settings does not mention it then (`active_name` of `GET /api/v1/system/led`).
- `settings::set_factory_reset_hook()` takes a second function, called when the settings are erased: there a device
  stores once more what must not get lost with them, such as something it has to put right after the restart.

### Fixed

- Web UI: the green and red messages in the cards have enough contrast in the light theme, too (WCAG AA, 4.5:1).
- Setup: a language that is picked while the page still loads counts. On a slow connection the wizard went back to
  the first step, and it had to be picked again.

## 3.4.1 – 2026-12-31

### Changed

- The card of the display and its texts are only in the web UI of a device with a display. Before, every device had
  them in its firmware (about 3 KB), although it never showed them. The folder `www/` of an optional part holds what
  it adds to the web UI; a device has nothing to change.

## 3.4.0 – 2026-12-31

### Added

- A part of the core that a device can leave out: `set(LGAL_OPTIONAL …)` in its `CMakeLists.txt` names the folders
  of `optional/` it uses (README, "Build"). A device without that line builds as before.
- The display as the first of them (README, "Display"): ST7796S with 480 × 320 on an SPI bus of its own and two
  buttons, drawn with LVGL. It has the pictures that every device needs (start, menu, information, setup Wi-Fi,
  update), dims itself because its light ages, gets bright after a press and on an alarm, can be darker or off at
  night and starts again once a day. `GET/PUT /api/v1/system/display` and a card in the settings set its brightness;
  `GET /api/v1/system/info` tells with `display` that the device has one.
- `timesync::local_minute()`, `sysapi::write_night()` and `read_night()`: the night mode of the status LED, for other
  lights of a device as well. `http::param_error()` answers a wrong value with the name of its field.

### Changed

- `check_translations.py` also compares the texts of a display.

## 3.3.0 – 2026-12-30

### Added

- Kinds of a device: when several devices are built from the same board and firmware, such as a meter
  for pH and one for conductivity, `CONFIG_LGAL_DEVICE_KINDS` lists them, and `tools/provision.py
  --kind` stores which one a device is. Its host name and its MQTT topics tell it
  (`lgal-meter-ph-xxxx`), and so do the model name in the web UI, the name on the network and
  `GET /api/v1/system/info` (`kind`). It can be changed later by running the tool again: the
  firmware, the settings and the passwords stay. Devices without kinds keep their names.
- Home Assistant for every device (`lgal/ha.h`, README, "Home Assistant"): over MQTT the device announces
  itself with its alarm, its warning, its supply voltage and the update of its firmware, sends their
  states and takes the command that installs an update. It adds its own entities, topics and commands
  with a few functions. Their names are German when the device is set to German, otherwise English. All
  of this was only in the doser, the next device would have needed a copy.
- A mock of the device for its web pages (`tools/mock/server.py`, README, "Pages without a device"): it
  serves the pages from the working tree and plays the API and the live values of the core. A device adds
  its own part with a few functions. The tests in `tests/tools/api_contract.py` compare the firmware, the
  pages and the mock, for the core and for every device that takes them over.
- The pages of the core are tested in the browser (`tests/e2e/`), in Chromium, WebKit and Firefox, and
  the layout on a phone in every language. Until now only the doser did that. A device takes the set-up
  over and writes tests only for its own pages (README, "Tests"). The action `e2e` uses the Playwright of
  the core when a device has none of its own.

### Changed

- The common start (`lgal/start.h`) also starts MQTT with Home Assistant (`start::mqtt()`) and the
  WebSocket with the live values, which the web UI of the core needs on every device. A device leaves out
  its own calls of `mqtt::init()` and of `register_handlers()` of `mqtt` and `ws`; what is registered
  twice only writes an error into the log. `start::status_light()` takes the reasons for an alarm or a
  warning as well and tells them to Home Assistant.

### Fixed

- Maintenance page (`/recovery`): the field for the firmware file has a name, so a screen reader says what
  it is for.

## 3.2.0 – 2026-12-30

### Added

- The clock module is checked every minute while the device runs: `rtc_ok` turns false after the
  third failure in a row and true again with the first good answer. A module that failed was only
  noticed at the next start, or within the hour without a time server. A device with
  `timesync::RtcHooks` of its own sets the new hook `ok`; `rtc_trim::hooks()` has it.
- The pages have a Content Security Policy: the browser runs only the scripts that come with the
  firmware. Text from outside, such as the name of a Wi-Fi network, could not bring one along even if
  a page showed it unescaped. `tools/csp.py` writes the policy when building, a page of a device
  outside of the web UI gets it with `http::page_headers()`. Attributes with code (`onclick="…"`) do
  not work any more. Pages can still be shown in a frame. Links to other sites no longer tell them the
  address of the device (`Referrer-Policy`).
- An API key has one of three steps of access, chosen when it is created. "Read only" sees all
  values and changes nothing. "Control", the default, also operates the device, restarts it and
  installs its updates, which is enough for Home Assistant. "Everything" also changes network, MQTT
  and the update channel, uploads firmware files, reads the crash report and, with the engineering
  key, opens the engineering area. Existing keys keep everything. What a key may not do gets 403
  `key_not_allowed`. In the firmware `http::authorize()` lets every key read and asks for control
  when a request changes something, the new `http::authorize_full()` is for what needs everything,
  and the WebSocket messages of a device need control.
- A common start for all devices (`lgal/start.h`): light, log, settings, sign-in, supply, clock module,
  network, time, web server with its pages, the check of a new firmware and the button. Every device
  had these steps as a copy of its own, and a fix reached only one of them. A device calls them in the
  order it needs and puts its own steps in between; a part that does not start no longer keeps the
  device from its work.
- Emergency mode: after three crashes in a row, each within 10 minutes after the start, the device starts
  without the network and goes on with its work; the light blinks red. After an hour it tries the
  network again, at once when the button is held for 3 seconds or after a power cut. Until now it would
  have restarted again and again. A device with `lgal/start.h` has it (`lgal/emergency.h`).
- The build settings of all devices (`sdkconfig.defaults`), and the choice of circuit board and module
  variant (`cmake/device.cmake`, README, "Build"). Every device had a copy of both, and the check for
  buffer overflows on the stack, for one, was only in the copy of the doser. A device keeps the settings
  that only it needs; the board's file in `boards/` now also names the header with its pins.
- The steps of the CI and of a release as actions for all devices (`.github/actions/`, README, "CI and
  releases"): host tests, checks, end-to-end tests, firmware, release files, publishing. Every device had
  a copy of its own. Publishing is a script with tests now (`tools/publish_release.py`): a run that
  stopped halfway can be started again, and when the beta channel cannot be read, it stays as it is
  instead of being overwritten.
- `sysapi::restart()` restarts the device the way the maintenance page does, with the hook of the device,
  and `settings::resetting()` tells that a factory reset is at work.

### Changed

- The way back to the previous firmware, when a new one does not become reachable, waits until the
  device has finished what it is doing, up to 10 minutes. Nothing new starts in that time, and the
  device is locked before the restart, as before an update. Until now the restart came at once and
  cut off a running dose, for example.
- `ota_upload.py` and `ap_password.py` ask for the admin password, the API key or the device secret
  without showing it. On the command line, as the help suggested until now, such a value stays in the
  history of the shell; that still works, and so do `LGAL_API_KEY` and `LGAL_PASSWORD`.
- The setup wizard takes its time zones from the list of the settings page (`www/ui/lib/zones.js`)
  instead of a copy of its own. Every device serves that file, also one without a web UI.
- The managed component `espressif/mdns` is held at `^1.16.1` like the others are at theirs. Until
  now any version was allowed, so the next major one could have come in unnoticed.
- Amount fields ("80 ml") have the clearer border that the brand repository now gives input fields and
  switches (its new colour token `--field`). With an older state of that repository they keep the old one.

### Fixed

- A factory reset now erases the last crash report too. It is a copy of the memory, so the Wi-Fi
  password or a sign-in could be in it, and whoever got the device next could have downloaded it.
- The sign-in works in a browser that sends many cookies of other services on the same host name
  along, for example behind a proxy. The core only read them up to 255 characters and did not find
  its own among more; the web server now takes 2 KB of request headers instead of 1 KB.
- An update right after another one says why it has to wait: "The last update is still being
  checked. Please try again in a minute." (409 `ota_unconfirmed`). It ended in "Flash write error",
  as if the memory of the device was broken.
- The test of another Wi-Fi network works over Wi-Fi too. The device leaves its network for it, so
  the page lost the connection and never showed the result. Now it says so beforehand, waits until
  the device is back and shows the result; the test starts a second after the request, so that its
  answer still arrives.
- Saving the MQTT settings no longer holds up the web server. When the broker did not answer, ending
  the old connection took 10 seconds and more, and the device answered nobody in that time. The
  connection changes in the background now. Storing or removing a certificate only interrupts a
  connection that uses it.
- Web UI: a device that does not answer no longer leaves a page waiting for minutes. A question ends
  after 20 seconds with "No connection to the device", a change after 60. The questions a page asks
  regularly no longer pile up in the browser in the meantime, where they held up the next click.
- A ping sensor in Home Assistant that uses the `.local` name of a device could show it as offline
  most of the time although it was running. Since 3.1.0 LAN and Wi-Fi also had a link-local IPv6
  address (`fe80::…`), and Home Assistant may pick that one. Such an address is only valid together
  with the network interface to send to; that part gets lost there, so the ping did not arrive. The
  devices have IPv4 only again. So that the name still opens without a wait of 5 seconds, mDNS now
  answers the question for an IPv6 address with "only IPv4".
  Temporary: `espressif/mdns` cannot give this answer yet, so the build adds it from pull request
  1245 of `espressif/esp-protocols`. This goes as soon as Espressif has released it;
  `patches/mdns.cmake` says how, and the build stops with a reminder when the time has come.

## 3.1.0 – 2026-12-28

### Added

- `posix_tz.h` evaluates a POSIX time zone rule without the C library: the offset at an instant and
  a local time as UTC, also for the hour that is skipped or repeated when the clocks change.
  `civil_time.h` converts between a calendar date and Unix time. Both come from the LGAL Doser and
  are host tested, the rules are fuzzed.
- The DS3231 clock module, also from the Doser: `i2c_bus.h` starts the I²C bus of the board and
  takes the chips a device adds to it, `rtc.h` reads and sets the module, `rtc_trim.h` keeps it in
  phase with the time server, trims its drift and tells when its battery is empty.
  `rtc_trim::hooks()` connects all of it to `timesync::init()`.
- `nvs_blob.h` keeps a struct with its version in NVS.
- `supply.h`, from the Doser as well, measures the supply voltage of the board behind a voltage
  divider and tells an undervoltage from a missing supply (USB power only). The pin, the divider
  and the thresholds come from the device.
- `base_pins.h` names the pins that all boards of the series share: LAN module, I²C bus, RGB light,
  button and supply sense.
- `device::board_rev()` and `board_version()`: the revision of the circuit board, stored in the
  factory partition, 1.0 when none is there.
- `webfiles.h` serves the files of the web pages, which `tools/pack_web.py` packs when building:
  the shared design from the brand repository (style sheet, logo, background reef) and the icons.
  So far each device had to bring them with its web UI, without them the sign-in and setup pages
  had no style. A device with a web UI names its folder in `CONFIG_LGAL_WEB_UI_DIR`: its files are
  served together with the license texts.
- The web UI of the Doser becomes the one of every device: the core has the frame with the header,
  the menu, the switch between Simple and Pro, messages, dialogs, languages and live data, a device
  hands its pages to `startApp()` and adds its texts and styles. The pages for everything the core
  does come along: settings (appearance, time, status LED, sign-in, network, MQTT, API keys, device
  name), maintenance with updates and factory reset, and the access to the engineering area. A text
  of the core that has to say more on a device can be replaced there. `tools/check_translations.py`
  and the ESLint rules in `tests/lint/` check both parts.
- `POST /api/v1/system/factory_reset` resets the device to its factory state after the admin
  password was entered again. The Doser had it on its own. `settings::set_factory_reset_hook()` lets
  a device stop its actuators and clear its own memory first, for the button as well.
- `tools/provision.py` writes the device secret and the board revision of a new device and prints
  its label, `ap_password.py` computes the label again, `ota_upload.py` installs a build over the
  network. They come from the Doser and now read the name of the firmware and the device type from
  the device repository. A device that keeps more numbers in the factory partition adds an option
  for each (`provision.Value`).
- The release tools of the Doser, for every device: `tools/release.sh` builds the files of all
  boards and module variants with `make_manifest.py` and `sbom.py`, `release_notes.py` and
  `channel_manifest.py` write the text of a release and the beta channel, `check_image_size.py`
  watches the OTA slot. `third_party_notices.py` lists the parts a device really has and stops at
  one whose license it does not know.
- `http::client_addr()` returns the whole address of a client, IPv4 or IPv6 (`client_addr.h`).

### Changed

- The core checks a time zone itself, so `timesync::init()` needs no `tz_valid` any more. Without
  that argument it used to take any printable text.
- `http::client_ipv4()` is 0 for a client that uses IPv6. It used to be the last four bytes of its
  address, which the client chooses: they could look like an address in the setup Wi-Fi. The wait
  after failed sign-ins goes by the whole address.

### Fixed

- Opening a device by its `.local` name took 5 seconds in programs that ask for an IPv4 and an IPv6
  address, e.g. Chrome, curl and Python on a Mac: mDNS left the second question open. LAN and Wi-Fi
  now also have a link-local IPv6 address (`fe80::…`), so it is answered at once. Such an address is
  valid in the own network only. There is no global one: the device cannot be reached from the
  internet that way.

## 3.0.0 – 2026-12-24

### Added

- `http::optional_str()`, `optional_word()`, `optional_int()` and `optional_decimal()` read
  optional query parameters and check them: a missing one keeps the preset value, a given one that
  is not a number, empty, too long, out of range or an unknown word is answered with 400
  `invalid_param` and what is allowed. With `query_str()`, `query_int()` and `query_decimal()` a
  handler cannot tell the two apart; they stay for required parameters. `query_has()` tells whether
  a parameter is there at all. The parsing (`query.h`) is host tested and fuzzed.
- `mqtt::ca_valid()` and `auth::secrets_valid()`: whether a certificate or the secrets of a backup
  would be accepted, without changing anything, so that a device can check a whole backup before it
  restores the first part.

### Changed

- `auth::login_location()` has no `engineering` parameter any more: the sign-in page does not
  unlock the engineering area. Device code that calls it drops the argument.

### Fixed

- An address of the engineering area opened by hand in a signed-in browser, e.g. a GET address of
  the API, reloaded endlessly between the sign-in page and that address. It now gets the 403
  `engineering_locked` that API clients get, and the text of that error no longer names a page
  that is gone.
- Setup wizard: Vancouver, Edmonton and Winnipeg have stayed on summer time for good since 2026,
  but the wizard still gave them the rules of Los Angeles, Denver and Chicago, so the clock ran one
  hour late from November to March. They have their own rules now. A device set up there before
  keeps the old rule until its time zone is chosen again.
- Maintenance page: left open until the session had ended, it kept showing old values and its
  buttons did nothing. It now leads to the sign-in and back to itself, like the web UI. A log
  that could not be loaded or a restart that was refused is shown as an error next to the buttons.
- MQTT: when the client could not be started (out of memory), the status stayed at "connecting"
  without an error. It now reports one, as when the client cannot be created.
- `PUT /api/v1/system/time` took any `utc` after 2024, also one no clock can show. It now ends at
  the last second of 2099, like `local`.

## 2.1.0 – 2026-12-20

### Added

- `lgal::entropy::AdcLease`: switches the SAR ADC noise source off while a device reads the ADC.
  The source runs whenever the radio is off (LAN operation) and reconfigures the SAR ADC, so a
  reading taken meanwhile was wrong, about 18 % too low. Leases may nest and come from any task;
  `radio()` and `init()` are now locked against them.

## 2.0.1 – 2026-12-15

### Changed

- MQTT library espressif/mqtt 1.2.0 (was 1.1.0): fixes an out-of-bounds read when parsing the
  broker's CONNACK, a double free of its response info, and a client that stayed locked in
  reconnecting when it was stopped.

## 2.0.0 – 2026-12-11

### Added

- Tests of its own: host tests, a parser fuzzer, cppcheck and the build check of a minimal
  device (`tests/`), run by the CI in Debian. The devices build their fuzzers on
  `tests/fuzz/fuzz.h` and install ESP-IDF in their CI with `.github/actions/esp-idf`.

### Changed

- The LED state of a device at work is `led::State::Active` (was `Dosing`), and the API names it
  after the new `CONFIG_LGAL_LED_ACTIVE_NAME` (`active` by default; the doser sets `dosing`).
  Device code that used `State::Dosing` uses `State::Active`.
- The recovery page says that everything else on the device is kept, instead of naming the
  schedules and calibration of the doser.

## 1.1.0 – 2026-12-10

### Added

- `auth::to_root()` and `auth::login_location()`: the way from a request back to the start page
  and the address of the sign-in page with its way back (`login?next=…`), both relative.

### Changed

- The sign-in, setup and recovery pages name every address relative to the start page, and the
  redirects of the device are relative to the request. So the pages also work behind a proxy
  path, e.g. in the Home Assistant sidebar. The sign-in's way back (`next`) is relative to the
  start page and still leads only to pages under it.
- Needs ESP-IDF 6.1 or newer, as the README says; `idf_component.yml` still allowed 6.0.

## 1.0.0 – 2026-12-08

- The shared firmware base of the LG Aquatic Life devices: network, web server with sign-in,
  updates over the network, MQTT, the maintenance, setup and login pages. Split from the
  LGAL Doser 0.1.2, with its history.
