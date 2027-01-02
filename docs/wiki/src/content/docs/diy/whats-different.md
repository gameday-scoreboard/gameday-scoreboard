---
title: "What's different from a Game Day Scoreboard"
description: "What you take on yourself when you run the Game Day Scoreboard firmware on your own board, and where to get help."
sidebar:
  order: 6
---

The firmware is the same, with every league and setting. The prebuilt firmware for the Waveshare ESP32-S3-RGB-Matrix and the MoonHub75 pinout gets every release. The differences are in the hardware, the install and the support.

## You supply the hardware

You supply the board, the panels, the case, the stand and the power supply. Size the supply for your panels (see [Panels and power](/diy/panels/#power)).

## The same installer

A Waveshare ESP32-S3-RGB-Matrix or a board on the MoonHub75 pinout installs from the same [installer](https://install.gameday-scoreboard.com/#install) as a Game Day Scoreboard. Setup on the device page asks which panels it drives. See [Install the firmware](/diy/install/).

## Layout default

The Game Day Scoreboard ships with one 128x64 panel and starts as 128x64, and so does the Waveshare build. The one-panel MoonHub75 build starts as one 64x64 panel, and that's also where Factory Reset returns it. If you installed the 128x64 choice and then reset, pick the 128x64 layout again on the device page.

## The boot button

On a Game Day Scoreboard it's the button on top of the scoreboard. On your board it's whatever you wired to GPIO0, usually the BOOT button. On the Waveshare board a button wired to IO45 works the same (see [Boards](/diy/boards/#waveshare-esp32-s3-rgb-matrix)). It does the same things: a click turns the panel on or off, a 1.5 second hold shows a QR code for the device page with the panel's address and IP address, and a longer hold resets Wi-Fi. See [Buttons and resets](/using/buttons-and-resets/).

Nothing resets until you let go of the button. Past 5 seconds the screen counts down to the Wi-Fi reset. Let go after 10 seconds to reset Wi-Fi, or after 20 seconds for a factory reset. At 30 seconds it says "Let go to cancel".

## No factory check

Every Game Day Scoreboard runs a test screen at the factory before it ships, and only a press of its top button passes it. A board you built skips that, so check it yourself. Once your panel is on Wi-Fi, start the same test screen from a computer on your network:

```sh
curl -X POST -d "" "http://gameday-xxxxxx.local/gameday/action?do=qc"
```

Put your panel's name in place of `gameday-xxxxxx`. The panel lights red, green, blue and white for 2 seconds each, walks a white line down every row, then shows the firmware version, the PSRAM size, the Wi-Fi signal and the panel size. It runs round and round. Press the button once, yours or the board's BOOT, to pass the button test and finish, or it stops by itself after 2 minutes.

## The FCC information isn't yours

**Show on panel** under **FCC information** at the bottom of the device page's Device tab puts the Game Day Scoreboard's model (GDS-1), FCC ID and FCC statement on the screen. Your board runs the same firmware, so it shows them too, but they describe the Game Day Scoreboard that was sold, not a board you built. Getting your own build through the FCC rules is up to you.

## Support is on GitHub

Email support is for Game Day Scoreboards that were sold. For a panel you built, [open an issue on GitHub](https://github.com/gameday-scoreboard/gameday-scoreboard/issues). Bug reports from DIY builds are welcome. The firmware version (the Firmware row on the device page), your board and your panel size save a round of questions, and a photo of the panel helps more than anything. Issues are public, so leave out Wi-Fi passwords. The [Discord](https://discord.gg/zvCpKDwKab) has a channel for DIY builds too.

## Rather buy one?

The Game Day Scoreboard comes with the Game Day Scoreboard controller, a 128x64 panel and everything set up. It's at [gameday-scoreboard.com](https://gameday-scoreboard.com).
