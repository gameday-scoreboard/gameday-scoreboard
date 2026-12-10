---
title: "Score ticker"
description: "Every game of the day scrolling across the whole panel like a sports ticker: live scores, finals and today's start times in the leagues you follow, your favorites first."
sidebar:
  order: 10.5
---

**Score ticker** fills the panel with the day's games, scrolling from right to left like the scores at a sports bar. It's a page under **Showing**, after UFC.

## Turning it on

Set **Showing** to **Score ticker** on the [device page](/using/device-page/)'s Home tab, or **Select Page** in Home Assistant. It stays up, through restarts and power cuts, until somebody picks another page. While it's up the panel doesn't follow one game: no celebrations, and Home Assistant gets nothing about games.

For a few other scores under the game you're watching, use [Other games' scores](/using/ticker/#other-games-scores) on the Ticker card instead.

## What each game shows

Each game has the away team over the home team, in their team colors, with the game's status on top:

| The game is | Status | Scores |
| --- | --- | --- |
| On now | The period and clock in gold, like **4th 1:52**, **Half** or **Top 5th** | White |
| Over | **Final** in gray | The winner's in white, the loser's dimmed |
| Later today | Its start time in blue, in the panel's timezone, or **TBD** when it has none yet | None yet |

## Which games

- Every game today in your favorites' leagues. In [Live games](/using/modes/#live-games), the leagues it plays are in too. With no favorites and no leagues picked, it's every league the panel has.
- Your favorites' games come first, then the live ones, then the finals, then the games still to come in order of their start. In college football and basketball, ranked teams come first among the live games and the finals. A favorite you add moves to the front right away.
- Golf, F1 and UFC have no games to list. Each has a page of its own.

When the last game has gone by, the first one follows it, with no gap. Scores change in place as they come in. A game that starts or ends moves to its new spot the next time around.

A college Saturday can have more than 60 games, so a full trip around takes a few minutes.

## Speed

[Ticker speed](/using/ticker/#ticker-speed) under **Screen** on the Display tab sets the pace, the same setting as the ticker on the scoreboard.

## How current the scores are

The panel reads each league's games every 2 minutes while one is on or about to start, and every 15 minutes otherwise. **Refresh scores** on the device page reads them all again right away. For a score as it happens, go back to the **Scoreboard**.

If the reads stop working, a league with a game on comes off the screen after 6 minutes, and any other after 20, so an old score never stays up as if it were current.

## When there's nothing to show

- **No games today**: none of the leagues you follow has a game.
- **Loading scores**: the first scores are on their way, usually for a second or two.
- **No scores right now, trying again**: the panel can't read the scores. It keeps trying by itself.

## On each screen size

A 128x64 panel shows about two games at a time, a 64x64 panel about one, and a 256x64 screen four. A 128x128 screen shows the 64x64 cards at twice the size.
