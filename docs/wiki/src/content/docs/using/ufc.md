---
title: "UFC"
description: "UFC fight night live on the panel: follow the main event, the main card, the whole card or fighters by name, with both fighters' records, the round and the round clock, the weight class and title fights."
sidebar:
  order: 13.8
---

**UFC** shows a UFC fight card in place of the scoreboard: the bout that's on, both fighters in their corner's color with their records, the round and the clock counting down, the weight class, and a gold line for a title fight. It's a page under **Showing**, after Golf. It needs no account. It shows each card's main event until you [pick more](#what-you-follow).

## Turning it on

Set **Showing** to **UFC** on the [device page](/using/device-page/)'s Home tab, or **Select Page** in Home Assistant. It stays up, through restarts and power cuts, until somebody picks another page. While it's up the panel stops reading scores.

Under **Showing**, a status line says what the page is doing, like **UFC FIGHT NIGHT: ADESANYA VS KOPYLOV: ADESANYA vs KOPYLOV, round 3, 2:17 left, read 6 s ago**. The age at the end, in seconds, counts up until the next read, which is every half hour for a card days away.

## What you follow

The **UFC** card on the device page's Customize tab has two settings. **UFC settings under Customize**, under **Showing**, opens it.

**Fight cards** is how much of every card you see:

- **Main event**: the last fight of the night. This is how a panel starts.
- **Main card**: the main event and the bouts on its part of the card.
- **Whole card**: every bout, from the early prelims on.
- **Off**: only the fighters you follow.

**Fighters** are the ones you follow by name. Type three letters or more in **Search fighters** and tap a fighter to follow them; tap again, or press **✕** by their name, to stop. Their bout shows wherever it is on the card, whatever **Fight cards** is set to. You can follow up to 8. Two fighters can have the same name, so the search shows their pictures where ESPN has them.

A change shows on the panel right away, and both settings stay through restarts and updates.

## Which bout it shows

Out of the bouts you follow, the panel picks one by itself:

- **A bout is on**: that bout, with its round and the round clock.
- **A bout just ended**: its result stays up for about 3 minutes, with the round and time it ended in and the loser's name dimmed, unless the next bout you follow starts sooner.
- **The fighters are walking out**: that bout, with **WALKOUTS** or **INTROS**.
- **Between bouts**: the next one you follow, with **UP NEXT**. If other bouts come first, it shows when its part of the card starts, then how many are left before it, like **IN 3 BOUTS**.
- **Before the card**: the first bout with a fighter you follow, or else the main event, with the day and time its part of the card starts in your time zone, like **SAT 8:00 PM**. A card more than six days out shows its date instead, like **SAT DEC 12**.
- **After the card**: the result of the last bout you follow, until ESPN lists the next card a day or so later.

A cancelled bout is skipped. A fighter who isn't named yet shows as **TBA**.

With **Fight cards** off, a card without any of your fighters shows **No fighter you follow on this card**. If you follow nobody either, it shows **Fight cards is off in UFC settings**.

## What's on the board

On a two-panel (128x64) board:

- Along the top, both fighters' last names: the red corner on the left in red, the blue corner on the right in blue.
- In the middle, the round (**R3**) or what's happening, and under it the round clock.
- At the sides, each fighter's record, like **24-6**. A draw count shows only when a fighter has draws, like **15-10-2**.
- Under the clock, a dot for each scheduled round: white for rounds done, gold for the one on.
- At the bottom, **MAIN EVENT**, **CO-MAIN EVENT** or the part of the card (**MAIN CARD**, **PRELIMS**), and the weight class. A title fight's line is gold, like **FLYWEIGHT TITLE**.

On one 64x64 panel the same bout is stacked: the weight class on top (**TITLE FIGHT** in gold for a title fight), a line per fighter with name and record, the round and its dots, and the clock at the bottom. A long name is cut to fit.

## What it can't show

The panel reads ESPN's fight data every 20 seconds while a bout is on and counts the clock down in between, so it runs a little behind the broadcast. A few things to know:

- ESPN doesn't give the round clock during the break between rounds, so the board shows **END R2** and **0:00** until the next round starts.
- After a bout ends, the board shows **FIGHT OVER** until ESPN posts the winner. The result doesn't say how it ended (decision, knockout or submission).
- There are no fighter pictures yet.
- On a card of more than 16 bouts, the panel keeps the last 16, so the earliest prelims are left off and the main event is always there.

If the panel can't get the card it says **Loading the fight card**, or **No fight data right now, trying again**, and keeps trying. It also says that in place of a bout when its reads have stopped working for about a minute past the next one due, so an old round and clock never stay up looking live. With no card listed it says **No fight card listed right now**. On one 64x64 panel a message that needs four lines moves up to fit the whole of it.

The title fight and the place on the card come from a second read for each bout. If ESPN turns that read away, the panel waits a few minutes before asking again, longer each time it's turned away, while the fighters, the round and the clock keep updating. Until then the bottom line leaves out **CO-MAIN EVENT** or the part of the card, and a title fight shows its weight class without the gold.

The panel reads only while UFC is on screen and the panel is lit.
