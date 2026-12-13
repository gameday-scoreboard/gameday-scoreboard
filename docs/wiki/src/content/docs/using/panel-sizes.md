---
title: "Panel sizes and layouts"
description: "The panel arrangements the firmware drives, from one 64x64 panel to 256x64 and 128x128, what each layout shows, and how to change it."
sidebar:
  order: 11
---

One firmware drives every arrangement of HUB75 LED panels below. The panel size is a setting, not a different install: setup asks it first on a panel you built, and **Panel size** on the device page changes it later. Go by the total size: it doesn't matter how many panels make it.

| Arrangement | Layout | Panel size |
| --- | --- | --- |
| One 128x64 panel | Wide | **128x64** |
| Two 64x64 panels side by side | Wide | **128x64** |
| One 64x64 panel | Single | **64x64** |
| Two 128x64 panels side by side | Bigger screen | **256x64** |
| Two 128x64 panels, one above the other | Bigger screen | **128x128** |

Four 64x64 panels count the same as two 128x64, in a row or in two rows of two. How to wire the bigger screens is on [Panels](/diy/panels/#bigger-screens-256x64-and-128x128).

The Game Day Scoreboard ships with one 128x64 panel, and its firmware starts on the wide layout. Built your own? See [Panels](/diy/panels/).

## What each layout shows

### Wide: 128x64

The logos sit at the far edges with the abbreviations and big scores between them. Under the scores is the game clock, and under that the situation row: down and distance in football, red in the red zone; the count, a diamond of the runners and the outs in baseball; the latest goal in soccer; a team and what is happening to it in basketball, with the detail on the row below ([Basketball](/using/basketball/#during-the-game)); the finished sets in volleyball. When the panel turns to another game, the one before stays up with its own situation row until the new logos are in, a few seconds at most. The records sit under the logos before and after a game and at its breaks; while the clock runs they step aside so the clock row reads on its own (the device page's **Team records during games** changes that). Football's timeout pips and soccer's red card marks stay under the logos. The ticker runs along the bottom.

During setup, the QR code for the Game Day app sits on the left half with the words beside it.

### Single: 64x64

The two logos sit side by side at the top, with the abbreviations and scores stacked under them. During play the game clock takes the abbreviations' place, and the gold possession line in football goes under the score. Baseball's diamond sits between the two scores with the outs as three dots under it.

A single panel has no room for the records, the timeout pips, the red card marks or the situation row, so down and distance, the count and the soccer goals are in the ticker only, when their switches are on, and so are volleyball's finished sets. See [The ticker](/using/ticker/).

Before a game, a single panel's ticker shows both teams' records after the kickoff time (after the playoff series in baseball, basketball and hockey when there is one), since the board has no room for them. A 128x64 board keeps them under the logos and leaves them out of the ticker.

The off-season clock shows the date under the time, and the next game goes in the ticker. During setup, the QR code and the words take turns on the screen.

### Bigger screen: 256x64 and 128x128

**Big screen shows** under **Panel size** picks what the scoreboard draws:

- **One big game**, the first choice: the team logos at full size, 64 pixels, with big score digits. On 128x128 the two logos sit side by side in the top half with the scores, clock and status under them. On 256x64 there is a logo at each end and the scores in the middle.
- **Game plus other scores**: the game as a 128x64 panel shows it, and the other favorites' scores in the room left, one game a row: under the game on 128x128, to its right on 256x64.

The other pages, like the clock, weather and effects, fill the whole bigger screen either way.

## Changing the panel size

On a panel you built, setup's first screen, **Which panels does it drive?**, offers all four sizes. See [Pick the panel size](/get-started/setup/#pick-the-panel-size).

After that, the Device tab shows **Panel size** as one row with the size the panel runs at. Only change it if you built your own panel.

1. Open the device page and go to the Device tab.
2. Open **Panel size** and click the picture that matches your panel: **128x64**, **64x64**, **256x64** or **128x128**. Go by the total size: two 64x64 panels side by side count as 128x64.
3. The page says **Restarting as** and the size. The panel restarts with the new layout a second later, and the page reconnects when it's back.

On 256x64 or 128x128, **Panel size** also has **Big screen shows**, **One big game** or **Game plus other scores** (see [above](#bigger-screen-256x64-and-128x128)). On 128x128 it has **Serpentine** too, off at first: turn it on if one panel is mounted upside down because the HUB75 cable between them is short, and the bottom panel's picture turns over to match. See [Panels](/diy/panels/#bigger-screens-256x64-and-128x128). Each of these restarts the panel, as a new size does.

If the panel couldn't save a change, the page says so instead of waiting for a restart, and you can make the change again.

On a panel set to 64x64, the device page notes the things a single 64x64 panel has no room for, like **Live pictures** and the team records. On 128x64 it doesn't mention 64x64 at all until you open **Panel size**.

Your team and settings stay as they were. A [factory reset](/using/buttons-and-resets/) brings a Game Day Scoreboard back at 128x64, the size it was made as. A panel you built comes back at the size its firmware starts on, 128x64 for the Waveshare build and 64x64 for the MoonHub75 build, and setup asks its size again. A MoonHub75 board installed with the installer's old 128x64 choice runs the MoonHub75 build after its first update, so a reset after that brings it back at 64x64; see [Panels and power](/diy/panels/#change-the-layout). Picking a size in setup or under **Panel size** doesn't change what a reset comes back to.

## Wrong size?

If the layout doesn't match the panel, the picture looks wrong:

- **The picture shows twice, side by side** (two QR codes during setup, for example): the panel is set to one 64x64 panel but is a 128x64 display. Pick **128x64**.
- **Half the board is blank, or only part of it shows**: the panel is set to 128x64 but is a single 64x64 panel. Pick **64x64**.

More fixes are in [Troubleshooting](/help/troubleshooting/).
