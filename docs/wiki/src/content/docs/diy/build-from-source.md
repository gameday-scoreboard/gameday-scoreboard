---
title: "Build it yourself"
description: "Compile the Game Day Scoreboard firmware from its YAML with ESPHome, flash it over USB, and run the host tests."
sidebar:
  order: 5
---

Build from the YAML when your board has its own pins, when you want to change something, or when you want your own keys on the panel. Everything you need is in the [firmware repo](https://github.com/gameday-scoreboard/gameday-scoreboard).

## What's in the repo

| Path | What it holds |
| --- | --- |
| `firmware/gameday-waveshare.yaml` | The release build for the Waveshare ESP32-S3-RGB-Matrix, the board in a Game Day Scoreboard. It names the build and picks the pin map. |
| `firmware/gameday.yaml` | The release build for the MoonHub75 pinout. |
| `firmware/controllers/` | One pin map per board: `waveshare.yaml` and `moonhub75.yaml`. |
| `firmware/gameday-common.yaml` | Everything else: version, update feed, Wi-Fi, the panel size, the pages and settings. Don't build it directly. |
| `firmware/pages/` | The pages drawn on the panel. The scoreboard is `gameday-live.yaml`. |
| `firmware/web/` | The device page. |
| `firmware/certs/` | Two newer certificates the panel trusts on top of ESP-IDF's list, so it can keep reading scores and updates. |
| `components/` | The firmware's own ESPHome components. |
| `tests/` | Host tests for the parser and game logic, and browser tests for the device page. |

The components in `components/` are:

- `gameday`: ESPN fetching, parsing and game logic, in C++.
- `panel_layout`: the panel size, from one 64x64 panel to four, applied at boot from a saved choice, so one binary serves every size.
- `improv_ble`: Bluetooth Wi-Fi setup for the Game Day app.
- `saved_networks`: the up to five Wi-Fi networks the panel remembers.
- `crash_report`: keeps the report of the last crash, watchdog or power dip restart in flash, read back from `/gameday/crash`.
- `storage_area`: the storage area on the Waveshare board, where features keep their files, in a folder each (see [the Waveshare board's flash layout](/diy/boards/#flash-layout-and-storage)).

`gameday-common.yaml` also pulls in [lvgl-page-manager](https://github.com/pavlov-net/lvgl-page-manager) and the theme and clock packages from [hub75-studio](https://github.com/pavlov-net/hub75-studio), each pinned to a commit so a build always gets the same thing, and, for the Effects page, [esphome-wled-fx](https://github.com/bharvey88/esphome-wled-fx) at a fixed version.

## Install ESPHome

Use the ESPHome version CI builds with. It's `ESPHOME_VERSION` at the top of `.github/workflows/build.yml`, 2026.12.2 on the `dev` branch. It needs Python 3.12 or newer. The Python that comes with macOS is older, so on a Mac install one from [python.org](https://www.python.org/downloads/) or with Homebrew first, then open a new Terminal window. Debian and Ubuntu also need the `python3-venv` package.

Install ESPHome in a Python virtual environment. On macOS or Linux, check the version, then make the environment and turn it on:

```sh
python3 --version
```

```sh
python3 -m venv esphome-venv
```

```sh
source esphome-venv/bin/activate
```

On Windows:

```powershell
py --version
```

```powershell
py -m venv esphome-venv
```

```powershell
esphome-venv\Scripts\activate
```

If PowerShell says that running scripts is disabled, run this in the same window and activate it again:

```powershell
Set-ExecutionPolicy -Scope Process RemoteSigned
```

With the environment on, `python` and `pip` are its own on every system.

Install the pinned version:

```sh
pip install esphome==2026.12.2
```

The `dev` and `beta` branches may build on an ESPHome beta. `main`, which every release and the update feed come from, builds only on a final ESPHome release.

CI checks the rule: a pull request into `main` or a release tag fails when the pin isn't a final release like 2026.10.0.

## Get the code

```sh
git clone https://github.com/gameday-scoreboard/gameday-scoreboard
```

```sh
cd gameday-scoreboard
```

## Compile

For the Waveshare ESP32-S3-RGB-Matrix:

```sh
esphome compile firmware/gameday-waveshare.yaml
```

For the MoonHub75 pinout:

```sh
esphome compile firmware/gameday.yaml
```

Use `compile` to check a change, not `config`. `config` doesn't catch C++ errors. Both builds drive every panel size; setup on the device page asks which one.

## Flash over USB

Plug the board in and run the file for your board. The wrong one gives the panel the other board's pins and updates. For the Waveshare board:

```sh
esphome run firmware/gameday-waveshare.yaml
```

For the MoonHub75 pinout:

```sh
esphome run firmware/gameday.yaml
```

ESPHome builds the firmware and asks which port to flash. Pick the USB port. Joining Wi-Fi and picking a team then work the same as after the [browser installer](/diy/install/).

:::caution
A build that keeps the variant `moonhub75` (or `waveshare`) reads that board's release feed. When the next release comes out, the device page offers it, and installing it replaces your build. For a board with its own pins, give your copy its own `variant` name. See [Other boards](/diy/boards/#other-boards).
:::

## Your own keys

The prebuilt firmware has no password on updates, no key on the ESPHome API, and an open device page, because the panel trusts your home network. If you want a key or a password on your own panel, add it to your copy of the YAML and build that. Pull requests that add them to the default build aren't merged.

## Host tests

The parser and game logic have host tests. They need g++.

```sh
make -C tests
```

The device page has browser tests against a mock panel, in `tests/web`. They need Node and Python 3, and every command below runs in that folder:

```sh
cd tests/web
```

Run these once:

```sh
npm ci
```

```sh
npx playwright install chromium
```

Then run the tests:

```sh
npm test
```

## Edit the device page

The device page is plain HTML and JavaScript in `firmware/web`. The firmware embeds a generated bundle, so after you edit `app.js`, `panels.js` or `app.css`, rebuild it from the top of the repository, not from `tests/web`:

```sh
python scripts/build_web.py
```

## Contributing

Bug reports, test fixtures from odd games, pin maps for new boards and device page fixes are all welcome. [CONTRIBUTING.md](https://github.com/gameday-scoreboard/gameday-scoreboard/blob/dev/CONTRIBUTING.md) says where help is wanted, how to branch and what CI checks.
