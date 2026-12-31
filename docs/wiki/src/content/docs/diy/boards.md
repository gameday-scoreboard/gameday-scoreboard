---
title: "Boards"
description: "Which ESP32-S3 boards run the Game Day Scoreboard firmware: the Waveshare ESP32-S3-RGB-Matrix, the MoonHub75 pinout, how each takes power, and the flash and PSRAM a board needs."
sidebar:
  order: 2
---

The prebuilt firmware targets two boards: the Waveshare ESP32-S3-RGB-Matrix, the board in a Game Day Scoreboard, and the [MoonHub75](https://github.com/MoonModules/Hardware/tree/main/MOONHUB75) pinout, which any board wired to those pins runs. A board with different pins needs its own build.

## Waveshare ESP32-S3-RGB-Matrix

The [Waveshare ESP32-S3-RGB-Matrix](https://www.waveshare.com/esp32-s3-rgb-matrix.htm) is the board in a Game Day Scoreboard. It has a prebuilt firmware: pick **Waveshare ESP32-S3-RGB-Matrix** in the [installer](/diy/install/) and it takes updates over Wi-Fi like any other panel. It starts laid out for one 128x64 panel, and once it's on Wi-Fi, setup on the device page asks which panels it drives. See [Pick the panel size](/get-started/setup-device-page/#pick-the-panel-size).

It has its own pin map, `firmware/controllers/waveshare.yaml`, and its own build, `firmware/gameday-waveshare.yaml`. The board has a HUB75 connector for the panel, so there are no pins to wire by hand. These are the GPIO numbers under the names ESPHome uses:

| R1 | G1 | B1 | R2 | G2 | B2 | A | B | C | D | E | LAT | OE | CLK |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 4 | 5 | 6 | 7 | 15 | 16 | 18 | 8 | 3 | 42 | 9 | 40 | 2 | 41 |

The board carries an ESP32-S3 with 32 MB of flash and 16 MB of octal PSRAM, and a BOOT button on GPIO0. A click turns the panel on or off, a short hold shows a QR code for the device page with the panel's address, and a longer hold resets Wi-Fi or does a factory reset, as on any other board. See [Buttons and resets](/using/buttons-and-resets/).

### Flash layout and storage

The Waveshare build splits the 32 MB of flash into two 10 MB firmware slots, one running and one for the next update, and an 11.5 MB storage area that features use to keep files on the board, like your pictures. The layout is in `firmware/partitions-waveshare.csv`:

| Part | Starts at | Size | What it holds |
| --- | --- | --- | --- |
| app0, app1 | 0x10000, 0xA10000 | 10 MB each | The firmware, and the update being installed |
| storage | 0x1410000 | 11.5 MB | Files features keep, in a folder each |
| nvs | 0x1F90000 | 448 KB | Your settings and Wi-Fi networks |

Installing over USB sets up this layout, from the [installer](/diy/install/) or a release's `gameday-scoreboard-v<version>-waveshare.factory.bin`.

A Waveshare board from before the storage area existed moves to this layout by itself the first time it gets firmware that can do it, over Wi-Fi:

1. About a minute after the update, the screen says **Adding picture storage. Keep me plugged in**. The board waits while the screen is off or shows the [FCC information](/fcc/), while you keep score on it and during Wi-Fi setup. That includes fixing its Wi-Fi: with a phone on the board's hotspot, the app connected over Bluetooth, or setup opened with its top button. Once it has started, it carries on, so join the hotspot after the restart if the message is already up.
2. The board restarts once or twice over the next few minutes.
3. The device page has a **Pictures** tab. Your settings and Wi-Fi networks stay as they were.

If you built your firmware with a partition of your own in the layout, the board stays on that layout, so nothing you keep there is erased. To change it, install over USB. A layout that only changes the size of the firmware slots still moves.

Leave it plugged in until the message is gone and the board is back. If the screen says **Picture storage not added. Restart me to try again**, nothing changed on the board, and a restart starts the move over. After several tries it says **Picture storage not added. The next update tries again**, and a restart no longer does. The device page's Home tab says **Picture storage wasn't added** and what tries again. If it says to restart, it's gone after the restart while the board tries again, and it comes back if that doesn't work: the **Pictures** tab is the sign it did. If it loses power along the way, it nearly always carries on at the next start. For a fraction of a second near the end it can't: if the board stays dark after that, [install the firmware over USB](/diy/install/). You may have to set up its Wi-Fi and settings again.

Once it's in use, only a [factory reset](/using/buttons-and-resets/) erases the storage area. If the features that keep files disappear, restart the panel. If they stay gone, send **Report a problem** from the device page's Device tab first (see [Get help](/help/support/)). A factory reset gives you a fresh, empty storage area if the files in it were the problem.

Settings sit at the same place in either layout, so a board moved from one to the other keeps them, over Wi-Fi or by USB without erasing. The MoonHub75 build keeps ESPHome's standard 16 MB layout and has no storage area.

To put a button somewhere easier to reach, wire a momentary push button between pins 1 (IO45) and 3 (3V3) of the board's 4-pin GPIO socket, the small SH1.0 one. It works exactly like BOOT, and BOOT keeps working. The board already pulls IO45 down, so the button needs no resistor, and holding it while you plug the board in doesn't stop it from starting. Pin 2 (IO46) is left free.

### Power the Waveshare board

The board runs on 5 V and takes it two ways: two M3 screw posts, 5 V and GND, or the USB-C port Waveshare lists as the power supply port. Both are on the board's 5 V line. The other USB-C port is for installing firmware and reading logs, and it powers the board from a computer too.

Bolt the supply's 5 V and ground wires to the posts, and use the posts or the power USB-C port, not both at once. A USB-C charger gives 3 A at most, less than a 128x64 screen draws at full white (see [Power](/diy/panels/#power)).

Run the panels' power cables to the supply as well. If a panel's cable has to go on a post, stack its ring on the same screw as the supply's, so the panel's current goes from ring to ring instead of across the board.

:::caution
The board has no fuse and no reverse-polarity protection. Check the power leads before you plug them in.
:::

The board also has two microphones. Home Assistant gets a **Microphone Enabled** switch for them. Nothing on the panel uses the sound yet.

## MoonHub75

The MoonHub75 has a prebuilt firmware. Install it from your browser with the [installer](/diy/install/) and it takes updates over Wi-Fi like any other panel.

Its pin map in the firmware also sets up an I2S microphone on GPIO10, GPIO11 and GPIO12, as the MoonHub75 carries one. Home Assistant gets a **Microphone Enabled** switch for it. Nothing on the panel uses the sound yet.

### Power the MoonHub75

The MoonHub75 is an adapter that a [LilyGO T7-S3](https://lilygo.cc/products/t7-s3) plugs into. It takes 5 V on two screw terminals, one for 5 V and one for ground, each with two contacts, and passes it to the T7-S3. Wire them to the same supply as the panels, and run the panels' power cables to the supply, not through these terminals. While you install the firmware, the T7-S3's own USB-C port can power it instead.

## An ESP32-S3 board wired to the MoonHub75 pinout

The same prebuilt firmware runs on a bare ESP32-S3 board if you wire it to the same pins. It needs:

- An ESP32-S3 with 16 MB of flash and 8 MB of octal PSRAM, like a dev board with an N16R8 module.
- A button from GPIO0 to ground. The BOOT button on most dev boards is already wired that way. A click turns the panel on or off, a short hold shows a QR code for the device page with the panel's address, and a longer hold resets Wi-Fi or does a factory reset. See [Buttons and resets](/using/buttons-and-resets/).
- The panel wired to the pins below.

These are the GPIO numbers under the names ESPHome uses. The MoonHub75 README calls the upper half R0, G0 and B0, so its R0, G0 and B0 are R1, G1 and B1 here.

| R1 | G1 | B1 | R2 | G2 | B2 | A | B | C | D | E | LAT | OE | CLK |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 5 | 6 | 7 | 13 | 9 | 16 | 48 | 47 | 21 | 38 | 8 | 4 | 18 |

R1, G1 and B1 carry the colors for the top half of the panel, and R2, G2 and B2 the bottom half.

:::tip
Many panels read the ESP32's 3.3 V signals fine. If yours flickers or shows the wrong colors, put 5 V level shifters (74AHCT245 or similar) between the board and the panel.
:::

### Power a bare ESP32-S3 board

A dev board takes 5 V on its 5V pin (some boards call it VIN) or from its USB port. Feed the 5V and GND pins from the same supply as the panels, or run the board from USB with the panels on their own supply: the ground wires in the ribbon cable join the two grounds. Before you plug in USB with the 5V pin wired, check your board's schematic, since on some boards the USB port and the 5V pin are joined with nothing between them.

## Flash and PSRAM

A board on the MoonHub75 pinout gets its settings from `firmware/controllers/moonhub75.yaml`:

| Setting | Value |
| --- | --- |
| Board | `esp32-s3-devkitc-1` |
| Flash | 16 MB |
| PSRAM | octal, 80 MHz |
| CPU | 240 MHz |
| Framework | ESP-IDF |

The firmware leans on PSRAM. It runs code from PSRAM (`execute_from_psram`), and `firmware/gameday-common.yaml` moves the Bluetooth stack and the HTTPS buffers there to keep internal RAM free for the ESPN and update downloads. The build is set for octal PSRAM and 16 MB of flash, so pick a board that has both. An N16R8 module does.

## Other boards

Any other ESP32-S3 HUB75 board with at least 16 MB of flash and octal PSRAM needs its own build. There's no prebuilt firmware for these boards and they haven't been tested. To make one:

1. Copy `firmware/controllers/moonhub75.yaml` and put your board's pins in it.
2. Copy `firmware/gameday.yaml` and point it at your controller file.
3. Build that with ESPHome. [Build it yourself](/diy/build-from-source/) has the steps.

Give your copy its own `variant` name in the top-level file. The variant picks the folder the panel checks for updates. A build that keeps `moonhub75` installs the MoonHub75 release over itself when an update comes out, with the wrong pins. With its own name, the panel updates when you rebuild it.

A pin map in `firmware/controllers/` and a line on the DIY page make a good first pull request. Say which panel you used and how long it ran. See [CONTRIBUTING.md](https://github.com/gameday-scoreboard/gameday-scoreboard/blob/dev/CONTRIBUTING.md#where-help-is-wanted).
