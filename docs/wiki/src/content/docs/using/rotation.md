---
title: "Your own rotation"
description: "Have the panel go round and round your screens and pictures, in your order, each up for as long as you say."
sidebar:
  order: 4.7
---

A rotation shows more than one thing: the Scoreboard for a minute, the weather, a picture of the kids, the clock, then round again. You pick the screens and pictures, their order and how long each one stays up. When one of your teams plays, the game takes the panel, and the rotation goes on after the final.

## Setting it up

1. Open the [device page](/using/device-page/)'s Home tab.
2. Beside **Showing**, tap **Rotation**. The first time, it starts with the Scoreboard, the Weather, the Clock and up to four of your [pictures](/using/pictures/), so there is something to change.
3. Under **Add to it**, tap a screen or a picture to add it at the end. A Waveshare board with a **Pictures** tab has **Add pictures**, which opens all of yours.
4. On each row, pick how long it stays up, from 5 seconds to an hour, and move it with **▲** and **▼**. **✕** takes it out. The last row can't be taken out: add another first, or tap **One screen**.

A rotation has up to 16 rows, and the same screen can be in it more than once. The row with **On the panel now** is the one you'd see. Changes count right away: the row that's up stays up, wherever you move it.

**One screen** goes back to the Scoreboard and the page tiles. Your rows are kept for next time. The rotation also comes back by itself after a restart or a power cut.

## See a picture right now

**Show now** on a row puts it on the panel at once, for its own time, even over a game. The rotation goes on from there, or the game comes back. It's the quick way to check a new picture without waiting for its turn. While the screen is dark, the page tells you so instead.

## When your team plays

With **Games take over** on (it's on to start), a game of your own teams, the team the panel is set to or one of your favorites, takes the panel when its start is near: at the **Turns on** time before the start, 15 minutes unless you change it. The Scoreboard stays until the final has been up a while (30 minutes, 10 for baseball), then the rotation goes on with its next row.

Turn **Games take over** off, under the rows, to have the rotation carry on through your games too. The Scoreboard then shows the game on its own rows.

## Good to know

- Picking a page somewhere else stops the rotation and leaves the panel on that page: **Select Page** in [Home Assistant](/using/home-assistant/), **Showing** in the app, or a [remote](/using/remote/) button that picks a page or a team. Tap **Rotation** to start it again.
- The rotation takes the place of [**After the game**](/using/between-games/#a-page-that-takes-over-after-the-final), except **Turn off**, which still turns the panel off after the final.
- With a picture in your rotation, pictures don't also take turns on the Scoreboard between games. The other cards still do.
- A picture you deleted is passed over, and so is Effects while the panel has something to tell you, like a message or a lost Wi-Fi.
- A [message](/using/messages/) or the heat mark shows over a picture.
- Effects plays the effect picked under the rows. Weather and Flights use their settings from the Display tab.
- Time stands still while the panel is off or dark for the night. The rotation goes on where it was.
- The panel keeps reading scores behind every row, so your next game is never missed. Home Assistant hears about games only while the Scoreboard is up.
