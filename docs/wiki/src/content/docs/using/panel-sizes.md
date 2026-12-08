---
title: "Panel sizes and layouts"
description: "The three panel arrangements the firmware drives, what each layout shows, and how to change it on the device page."
sidebar:
  order: 11
---

One firmware drives three arrangements of HUB75 LED panels. The panel size is a setting on the device page, **Panel size**, not a different install.

| Arrangement | Layout | Panel size |
| --- | --- | --- |
| One 128x64 panel | Wide | **128x64** |
| Two 64x64 panels side by side | Wide | **128x64** |
| One 64x64 panel | Single | **64x64** |

The Game Day Scoreboard ships with one 128x64 panel, and its firmware starts on the wide layout. Built your own? See [Panels](/diy/panels/).

## What each layout shows

### Wide: 128x64

The logos sit at the far edges with the abbreviations and big scores between them. Under the scores is the game clock, and under that the situation row: down and distance in football, red in the red zone; the count, a diamond of the runners and the outs in baseball; the latest goal in soccer; a team and what is happening to it in basketball, with the detail on the row below ([Basketball](/using/basketball/#during-the-game)); the finished sets in volleyball. The records sit under the logos before and after a game and at its breaks; while the clock runs they step aside so the clock row reads on its own (the device page's **Team records during games** changes that). Football's timeout pips and soccer's red card marks stay under the logos. The ticker runs along the bottom.

<img src="/panel-gifs/size-128.gif" alt="A 128x64 football board: 0-0 before the game with the start time and timeout pips, then after kickoff the game clock, a field strip with 3rd and 4 in red for the red zone, and the last play in the ticker" width="512" height="256" loading="lazy" style="width:100%;height:auto;border-radius:6px">

During setup, the QR code for the Game Day app sits on the left half with the words beside it.

### Single: 64x64

The two logos sit side by side at the top, with the abbreviations and scores stacked under them. During play the game clock takes the abbreviations' place, and the gold possession line in football goes under the score. Baseball's diamond sits between the two scores with the outs as three dots under it.

<img src="/panel-gifs/size-64.gif" alt="A 64x64 football board: HBR and IRN at the top with the scores under them, the game clock in the abbreviations' place, the gold possession line under the score and the ticker along the bottom" width="256" height="256" loading="lazy" style="width:100%;max-width:256px;height:auto;border-radius:6px">

A single panel has no room for the records, the timeout pips, the red card marks or the situation row, so down and distance, the count and the soccer goals are in the ticker only, when their switches are on, and so are volleyball's finished sets. See [The ticker](/using/ticker/).

Before a game, a single panel's ticker shows both teams' records after the kickoff time (after the playoff series in baseball, basketball and hockey when there is one), since the board has no room for them. A 128x64 board keeps them under the logos and leaves them out of the ticker.

The off-season clock shows the date under the time, and the next game goes in the ticker. During setup, the QR code and the words take turns on the screen.

## Changing the panel size

The Device tab shows **Panel size** as one row, **128x64** or **64x64**. Only change it if you built your own with one 64x64 panel.

1. Open the device page and go to the Device tab.
2. Open **Panel size** and click the picture that matches your panel: **128x64**, or **64x64**. Two 64x64 panels side by side count as 128x64.
3. The page says **Restarting as** and the size. The panel restarts with the new layout a second later, and the page reconnects when it's back.

On a panel set to 64x64, the device page notes the things a single 64x64 panel has no room for, like **Live pictures** and the team records. On 128x64 it doesn't mention 64x64 at all until you open **Panel size**.

Your team and settings stay as they were. A [factory reset](/using/buttons-and-resets/) puts the layout back to the one the firmware starts on: 128x64 for the Game Day Scoreboard and the two-panel DIY build, 64x64 for the one-panel DIY build.

## Wrong size?

If the layout doesn't match the panel, the picture looks wrong:

- **The picture shows twice, side by side** (two QR codes during setup, for example): the panel is set to one 64x64 panel but is a 128x64 display. Pick **128x64**.
- **Half the board is blank, or only part of it shows**: the panel is set to 128x64 but is a single 64x64 panel. Pick **64x64**.

More fixes are in [Troubleshooting](/help/troubleshooting/).
