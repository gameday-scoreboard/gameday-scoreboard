---
title: "Panels and power"
description: "Which HUB75 panels the Game Day Scoreboard firmware drives, how to chain two, three or four for 128x64, 192x64, 256x64 and 128x128, and how to power them."
sidebar:
  order: 3
---

The firmware is made for the common indoor HUB75 panels with an E pin (1/32 scan). It drives one 64x64 panel, a 128x64 display (one 128x64 panel or two 64x64 panels side by side), a 192x64 screen of three 64x64 panels side by side, or a bigger screen of 256x64 or 128x128 made of two 128x64 panels or four 64x64. Other sizes, like 64x32, aren't supported.

## What the firmware expects

The display settings live in `firmware/gameday-common.yaml` and the board's pin map, `firmware/controllers/waveshare.yaml` or `firmware/controllers/moonhub75.yaml`:

| Setting | Value |
| --- | --- |
| Panel size | 64x64 pixels each |
| Chain | up to four 64x64 modules on one chain (`HORIZONTAL`): one row of one, two, three or four, or two rows of two |
| Scan wiring | `STANDARD_TWO_SCAN` |
| Clock | 20 MHz |
| Color depth | 8 bits |

Pixel pitch isn't part of these settings, so a 64x64 panel is driven the same way whatever its pitch. The firmware drives a 128x64 panel the same way as two 64x64 panels in a row.

## Screen sizes

| You have | Pick | What the screen shows |
| --- | --- | --- |
| One 64x64 panel | **64x64** | Logos side by side, stacked scores |
| One 128x64 panel | **128x64** | Logos at the edges, big scores, records and timeout pips in the middle |
| Two 64x64 panels side by side | **128x64** (the same choice) | Same as one 128x64 panel |
| Three 64x64 panels side by side | **192x64** | A wider board; see [Panel sizes](/using/panel-sizes/) |
| Two 128x64 or four 64x64 panels in one row | **256x64** | One game across the whole screen, or a game with your other favorites' scores beside it |
| Two 128x64 panels stacked, or four 64x64 in a square | **128x128** | One game on the whole screen, or a game with your other favorites' scores under it |

One firmware drives every layout. Setup on the device page asks which panels yours drives, and you can change it later. See [Panel sizes](/using/panel-sizes/).

## Chain two 64x64 panels

The firmware drives two panels as one chain. Wire the board to the input of the first panel, then run a ribbon cable from that panel's output to the input of the second. Set them side by side in one row, 128 pixels wide and 64 tall.

:::tip
If the two halves of the board show up in the wrong order, swap the two panels.
:::

## Change the layout

On a panel you built, setup's first screen asks **Which panels does it drive?** Pick by the screen's total size, however many panels make it. To change it later, open **Panel size** on the device page's Device tab and click the picture that matches your panels. The panel restarts with the new layout. Nothing needs reflashing.

Factory Reset returns the layout to the build's default and setup asks the size again. The MoonHub75 build starts as one 64x64 panel, the Waveshare build as 128x64.

## Bigger screens: 256x64 and 128x128

The firmware drives up to four 64x64 modules as one screen. A 128x64 panel is two of them, so two 128x64 panels, or four 64x64 panels, make either bigger screen, and three modules in a row make a 192x64 screen. Every panel is on the one chain from the board, like two 64x64 panels above.

The panel the board is mounted on gets the data first, and it is never upside down.

- **192x64** and **256x64**: all the panels side by side in one row, the one with the board on the left as you face the screen. Run a ribbon cable from each panel's output to the next panel's input. If parts of the picture show up in the wrong order, swap those panels.
- **128x128**: two rows, one above the other, the board on the top row. A ribbon cable runs from the top row's last output to the bottom row's first input. Hang every panel the same way up, with a cable between the rows long enough for that. If the cable is too short and you mount the bottom row upside down instead, turn on **Serpentine** under **Panel size** on the device page, and the bottom row's picture turns over to match.

The start-up and setup screens fill a bigger screen too. A 128x128 shows a QR code half again as big, with the words under it. A 192x64 or 256x64 keeps the code on the left and makes the words bigger. A new or factory reset board doesn't know its size yet, so the first setup shows in the top left corner, laid out for a smaller screen. Once you pick the **Panel size**, the panel restarts and fills the screen.

Power the bigger screens from a supply rated for all their panels together (see [Power](#power)).

## Power

The panels and the board all run on 5 V. Size the supply by how many 64x64 modules the screen has. A 128x64 panel counts as two.

### What a panel draws

Full white is the most a panel draws. These figures come from wall readings on two test screens, one 128x64 panel and two 64x64 panels side by side, worked back to amps at 5 V for a supply that turns 80 to 88% of what it takes from the wall into 5 V. They include the board, which is a small part of it.

| Screen | Full white, brightness 255 | Full white, brightness 128 |
| --- | --- | --- |
| Each 64x64 module | about 2 A (1.9 to 2.3 A) | about 1.4 A |
| One 128x64 panel or two 64x64 | 3.8 to 4.5 A | 2.6 to 2.9 A |

Brightness 255 is where a new install starts, so the first column is what a panel draws out of the box. The firmware doesn't limit the current. The Brightness setting on the device page is the only thing that lowers it. A scoreboard screen, mostly dark with logos and digits, is far lighter: the two 64x64 panels drew about 1 A showing a game. The 2-second white screen of the [test screen](/diy/whats-different/#no-factory-check) and a bright picture or effect can still reach full white, so size the supply for it.

### Supply size

| Modules | Screen | Supply |
| --- | --- | --- |
| 1 | One 64x64 panel | 5 V, 3 A or more |
| 2 | One 128x64 panel, or two 64x64 | 5 V, 6 A or more |
| 3 | 192x64 | 5 V, 9 A or more |
| 4 | 256x64 or 128x128 | 5 V, 12 A or more |

Each size leaves about a third more than full white draws at brightness 255. Three and four modules weren't measured: those rows scale the two-module figure up by the number of modules. If your panel's listing gives a higher maximum current than the table, size for the listing.

A USB-C phone charger gives 3 A at most at 5 V. That's enough for one 64x64 module, but not for a 128x64 screen at full white.

### Run the power leads

A HUB75 panel takes power on its own 4-pin socket, two 5 V pins and two ground pins, apart from the ribbon cable. Panels usually come with a power cable that has two of those plugs, for two panels, and ring or fork ends for the supply. The ribbon cable carries only the picture signals and a ground.

- Run each panel's power cable to the supply's 5 V and ground terminals, not through the board.
- On three or four modules, run two power cables, both to the supply. If the supply runs out of screw terminals, join the wires on a terminal block rated for the supply's full current.
- Give the board its own pair of wires from the same supply. One supply for both keeps the board and the panels on the same ground. [Boards](/diy/boards/) says where each board takes its power.
- Keep the wires from the supply short and at least as thick as the panel's own power cable. At 5 V, a long thin wire drops enough voltage at full white to dim the panel or restart the board.
- Check the polarity before you plug in: red to 5 V, black to ground. The Waveshare board has no reverse-polarity protection.

### Brightness and a weak supply

A new install starts at full brightness (255 of 255), and a panel that already has a brightness keeps it after an update. A phone charger or a weak supply can dip at full white and restart the panel. Change the brightness with the Brightness setting on the device page.

The panel doesn't turn itself down for a weak supply or for heat. After a restart because its power dipped, it lights up at half your brightness for 3 seconds, then goes to your brightness. A small plug pulses in its top right corner and every two minutes the bottom line says "Power dipped", until it has run 10 minutes without another dip. A panel whose chip reads 75 C or more shows a thermometer and "Running warm" until it reads under 70 C. Nothing to clear. A supply that keeps browning out the panel needs replacing, not a setting.

## Ribbon cables and wiring checks

If part of the panel is dark or shows the wrong colors, reseat the ribbon cable at both ends first. R1, G1 and B1 carry the top half of the panel and R2, G2 and B2 the bottom half, so a problem in one half points at those three wires. If the whole panel flickers or the colors are off, try 5 V level shifters (see [Boards](/diy/boards/)).

To check every pixel, run the test screen described in [What's different](/diy/whats-different/#no-factory-check). For other symptoms, see [Troubleshooting](/help/troubleshooting/).
