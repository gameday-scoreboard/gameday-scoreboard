---
title: "Panels and power"
description: "Which HUB75 panels the Game Day Scoreboard firmware drives, how to chain two or four for 128x64, 256x64 and 128x128, and how to power them."
sidebar:
  order: 3
---

The firmware is made for the common indoor HUB75 panels with an E pin (1/32 scan). It drives one 64x64 panel, a 128x64 display (one 128x64 panel or two 64x64 panels side by side), or a bigger screen of 256x64 or 128x128 made of two 128x64 panels or four 64x64. Other sizes, like 64x32, aren't supported.

## What the firmware expects

The display settings live in `firmware/gameday-common.yaml` and `firmware/controllers/moonhub75.yaml`:

| Setting | Value |
| --- | --- |
| Panel size | 64x64 pixels each |
| Chain | one row, one or two panels wide (`HORIZONTAL`) |
| Scan wiring | `STANDARD_TWO_SCAN` |
| Clock | 20 MHz |
| Color depth | 8 bits |

Pixel pitch isn't part of these settings, so a 64x64 panel is driven the same way whatever its pitch. The firmware drives a 128x64 panel the same way as two 64x64 panels in a row.

## One panel or two

| You have | Pick | What the board shows |
| --- | --- | --- |
| One 64x64 panel | One 64x64 panel | Logos side by side, stacked scores |
| One 128x64 panel | One 128x64 panel | Logos at the edges, big scores, records and timeout pips in the middle |
| Two 64x64 panels side by side | One 128x64 panel (the same choice) | Same as one 128x64 panel |

One firmware drives both layouts. You pick the layout in the [installer](/diy/install/) before you install, and you can change it later on the device page. See [Panel sizes](/using/panel-sizes/).

## Chain two 64x64 panels

The firmware drives two panels as one chain. Wire the board to the input of the first panel, then run a ribbon cable from that panel's output to the input of the second. Set them side by side in one row, 128 pixels wide and 64 tall.

:::tip
If the two halves of the board show up in the wrong order, swap the two panels.
:::

## Change the layout

Setup's first screen, **Which panels does it drive?**, asks the size on a panel you built: **128x64**, **64x64**, **256x64** or **128x128**. Go by the total size: it doesn't matter how many panels make it. Later, open **Panel size** on the device page's Device tab and click the picture that matches your panels: **128x64**, or **64x64** for a single 64x64 panel. The panel saves the choice and restarts with the new layout. Nothing needs reflashing.

Factory Reset returns the layout to the build's default and setup asks the size again. The one-panel build starts as one 64x64 panel, the Waveshare build as 128x64. A board installed with the 128x64 choice switches to the one-panel build at its first update, so after a factory reset on that board it starts at 64x64 until you pick again.

## Bigger screens: 256x64 and 128x128

The firmware drives up to four 64x64 modules as one screen. A 128x64 panel is two of them, so two 128x64 panels, or four 64x64 panels, make either bigger screen. Every panel is on the one chain from the board, like two 64x64 panels above.

- **256x64**: all the panels side by side in one row. Run a ribbon cable from each panel's output to the next panel's input. If parts of the picture show up in the wrong order, swap those panels.
- **128x128**: two rows, one above the other. The board feeds the top row; a ribbon cable runs from the top row's last output to the bottom row's first input. Hang every panel the same way up, with a cable between the rows long enough for that.

Power the bigger screens from a supply rated for all their panels together (see [Power](#power)).

## Power

Power the panels from a 5 V supply rated for them. The panel's listing gives the current it draws at full brightness; size the supply for the panel maker's rating, and add up both panels if you chain two.

A new install starts at full brightness (255 of 255), and a panel that already has a brightness keeps it after an update. A phone charger or a weak supply can dip at full white; the panel then says Power dipped. Change it with the Brightness setting on the device page.

A panel that restarts twice in a row because its power dipped, as on a phone charger or a supply too weak for it, holds its brightness low so it stays on. A small plug pulses in its top right corner, and every two minutes the bottom line says "Check power supply", until you press Clear on the device page. A panel that runs hot dims itself a step at a time and says "Too warm, dimming" until it cools.

The panel no longer dims itself. After a restart because its power dipped, it lights up at half brightness for 3 seconds, then goes to your brightness; a small plug pulses in its top right corner and the bottom line says "Power dipped" every two minutes, until it has run 10 minutes without another dip. A panel whose chip reads 75 C or more shows a thermometer and "Running warm" until it reads under 70 C. Nothing to clear. A supply that keeps browning out the panel needs replacing, not a setting.

## Ribbon cables and wiring checks

If part of the panel is dark or shows the wrong colors, reseat the ribbon cable at both ends first. R1, G1 and B1 carry the top half of the panel and R2, G2 and B2 the bottom half, so a problem in one half points at those three wires. If the whole panel flickers or the colors are off, try 5 V level shifters (see [Boards](/diy/boards/)).

To check every pixel, run the test screen described in [What's different](/diy/whats-different/#no-factory-check). For other symptoms, see [Troubleshooting](/help/troubleshooting/).
