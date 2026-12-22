---
title: "Timers"
description: "A countdown as tall as the panel: a kitchen timer, workout rounds, or poker blinds that go up by themselves. Start one from a phone or the WiZmote remote."
sidebar:
  order: 12.3
---

Timers put a countdown on the panel in digits you can read from across the house. There are three kinds: a plain timer, rounds of work and rest, and poker blinds that go up by themselves.

<div class="not-content" style="display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin:1rem 0 1.5rem">
<div><img src="/timers/timer.png" alt="The panel with a blue bar, Pizza, and 12:34 left" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>A timer named Pizza</small></div>
<div><img src="/timers/workout.png" alt="The panel with a red bar, Work, 0:27 left of round 4 of 8" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>A workout</small></div>
<div><img src="/timers/poker.png" alt="The panel with Level 4, 9:59 left, blinds of 100 and 200, and the next ones, 150 and 300" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>Poker blinds</small></div>
</div>

The panel has no speaker, so it can't beep. When a timer is done it flashes for a minute. For a sound, have Home Assistant watch it (see below).

## Start one

On the [device page's](/using/device-page/#timers) Home tab, under **Timers**, pick **What for**, set it and tap **Start**.

| What for | What you set | What it does |
| --- | --- | --- |
| **Timer** | **Minutes** and **Seconds**, up to 9 hours 59 minutes, and a **Name** if you like | Counts down once. From 1 hour 40 minutes up it shows hours and minutes. **+1 minute** gives it more time, also after it's done. |
| **Workout rounds** | **Work** and **Rest** in seconds, and **Rounds** | Ten seconds to get ready, then work in red and rest in green by turns, with no rest after the last round. The last three seconds of each turn gold. **Next** skips ahead. |
| **Poker blinds** | **Minutes a level** and the **First small blind** | Shows the time left in the level, the blinds and the next ones. They go up by themselves for 16 levels, from 25/50 to 5000/10000 with a first blind of 25. **Next level** skips ahead. |

The page remembers what you set for next time.

A timer covers the scores while it runs. For a long one, like a roast, turn on **Keep the scores up**: the timer shows when you start it and for its last minute, and the panel is a scoreboard in between.

## From the WiZmote

Under **Remote** on the Device tab, set one of buttons 1 to 4 to **Timer**. A press starts the last timer you ran, the next press pauses it and the one after goes on. While a timer that's done is flashing, any of buttons 1 to 4 stops it.

## What happens when

- **The panel is off**, or the night schedule has it dark: starting a timer lights it, and it goes dark again when the timer goes away. A timer started before you turned the panel off lights it when it's done.
- **The power goes out**: a running timer goes on by the time of day, so the roast is done when it's done. A paused one waits.
- **A game is on**: the timer keeps the screen until it ends.
- **You're keeping score** with [Keep score](/using/keep-score/): the game keeps the screen, and the timer shows over it once it's done.
- **Nobody stops it**: a timer that's done goes away after 5 minutes, and a paused one after an hour.

One timer runs at a time.

## A sound from Home Assistant

`timer.phase` in the panel's [state](/using/local-api/#timers-gamedaytimer) turns to `done` when a timer is. A Home Assistant REST sensor on `http://PANEL-IP/gameday/timer` can announce it on a speaker, and a script can start one: "start a 12 minute pizza timer".
