---
title: "Install the firmware"
description: "Flash the Game Day Scoreboard firmware onto a Waveshare ESP32-S3-RGB-Matrix or MoonHub75-pinout board from your browser, and how updates reach it."
sidebar:
  order: 4
---

The [installer](https://install.gameday-scoreboard.com/#install) flashes the prebuilt firmware for the Waveshare ESP32-S3-RGB-Matrix or the MoonHub75 pinout from your browser. It's the same installer a Game Day Scoreboard uses. You don't need ESPHome or any other software.

:::caution
Installing erases whatever firmware was on the board. The installer is for the Waveshare ESP32-S3-RGB-Matrix and boards on the MoonHub75 pinout only. A board with other pins needs its own build; see [Boards](/diy/boards/).
:::

## Before you start

- A desktop computer with Chrome or Edge. The installer talks to the board over USB, and the page tells you if your browser can't.
- A USB cable from the computer to the board.
- Your panel wired to the board. [Panels and power](/diy/panels/) covers it.

## Install

1. Open the [installer](https://install.gameday-scoreboard.com/#install) in Chrome or Edge. It is under **Install on a board you built**.
2. Under **Which controller board is it?**, click **Waveshare ESP32-S3-RGB-Matrix** for that board, or **MoonHub75 pinout** for any other. The Install button appears once you pick.
3. Plug the board into the computer over USB.
4. Click **Install Game Day Scoreboard** and pick the board's port when the browser asks.
5. When the install finishes, click **Next**. The board restarts, and within about half a minute the same window asks for your Wi-Fi.

There's one build for each board, whatever panels it drives. The Waveshare build starts laid out for one 128x64 panel and the MoonHub75 build for one 64x64 panel, so until you pick the size the picture can show twice or fill only part of the screen. Once the panel is on Wi-Fi, setup on its device page asks **Which panels does it drive?** first. See [Pick the panel size](/get-started/setup-device-page/#pick-the-panel-size).

## If you skip the Wi-Fi dialog

If you close the dialog, the panel shows a QR code for the Game Day app and starts a hotspot named Game Day plus six letters and numbers, like Game Day 2f6a70. Set it up from the app, or join the hotspot and a setup page opens. The panel only joins 2.4 GHz networks.

## Set it up

From here a board you built works like any Game Day Scoreboard. Follow [Set up your scoreboard](/get-started/setup/) to finish joining Wi-Fi, then [Pick your team](/get-started/pick-your-team/).

## How updates work

A DIY board gets every release, built for its pinout, from the same release feed as a Game Day Scoreboard. It checks for a new release every 6 hours. When one is out, an Install button appears on the device page and the update goes over Wi-Fi. Turn on **Install updates automatically** and the panel installs a new release on its own between 3 and 5 AM, never during a game, a race, a golf round or a bout it is showing. It's off unless you turn it on. See [Updates](/using/updates/).

Each build has a variant name, and the variant names the folder the panel reads updates from:

| Variant | Build | Used for | Updates from |
| --- | --- | --- | --- |
| `waveshare` | `firmware/gameday-waveshare.yaml` | Installer, Waveshare choice | `waveshare` |
| `moonhub75` | `firmware/gameday.yaml` | Installer, MoonHub75 pinout choice | `moonhub75` |

A board installed with the installer's old 128x64 choice (variant `moonhub75-2panel`) already reads its updates from the `moonhub75` folder. It saved its layout the first time it started, so it stays two panels wide through every update.

Each release on [GitHub](https://github.com/gameday-scoreboard/gameday-scoreboard/releases) carries the Waveshare and MoonHub75 factory images, `gameday-scoreboard-v<version>-waveshare.factory.bin` and `gameday-scoreboard-v<version>-moonhub75.factory.bin`, for flashing over USB by hand, and a zip of each variant's folder, `firmware-<variant>.zip`, which the installer site is built from. Each zip also holds that board's factory image, `<variant>/gameday-esp32s3.factory.bin`.

A **Follow beta** switch on the device page gets test versions of the next release before everyone else. They can have bugs. Turned off, the panel stays on its beta until the next release.
