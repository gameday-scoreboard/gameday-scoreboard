---
title: "WiZmote remote"
description: "Where to get a WiZmote, how to pair it with the panel, and what its buttons do: power, brightness, night mode and four buttons you set to any team, a league's live games, a playlist, a sport, or a page like the Clock, Smart board, an effect or an effect playlist."
sidebar:
  order: 12
---

The panel works with the WiZmote, the small battery remote WiZ sells for its smart bulbs. It talks to the panel directly, with no hub and no app, and works whether or not your phone is nearby. With it you can:

- turn the panel on and off, and make it brighter or dimmer from across the room
- dim it right down for the night with one press, or light it up during the [night schedule](/using/brightness-and-clock/)
- jump to a team, a playlist, a league's live games, the Clock, the Smart board or an effect with buttons **1** to **4**, each set to what you like

You don't need one. Without a remote, **Remote** on the device page's Device tab is a single **Add a remote** row, and nothing else on the page mentions remote buttons.

## Get one

Look for the WiZ remote (Amazon lists it as the WiZ Remote Light Switch). It runs on two AAA alkaline batteries (WiZ says not to use zinc-carbon ones) and needs no WiZ bulbs or WiZ app to work with the panel.

[WiZmote on Amazon](https://link.amazon/B041Y2Gdy)

As an Amazon Associate I earn from qualifying purchases.

## Pairing

1. Open the device page's Device tab and tap **Add a remote**.
2. Press any button on the WiZmote within 30 seconds, close to the panel. The page says **Press any button on your WiZmote** while the panel listens.

The panel pairs with that remote, and the row becomes **Remote**, with the remote's status and buttons 1 to 4. The press that pairs the remote does nothing else, so pairing with **OFF** leaves the panel on.

If the panel hears no remote in 30 seconds, it stops listening and the page says **No remote heard**. Tap **Try again**. **Cancel** stops listening sooner.

The panel listens only after you tap **Add a remote**, and only for those 30 seconds. A WiZmote pressed at any other time, yours or a neighbor's, does nothing, and nothing ever pops up offering to pair one. After a restart the panel isn't listening.

The panel pairs with one remote at a time. **Pair a different remote** under **Remote** listens the same way, and the remote heard replaces the first; if none is heard, the first stays paired. **Unpair remote** forgets the paired remote, and **Remote** goes back to the **Add a remote** row. A pairing or an unpair is saved the moment it happens, so it stays through a power cut right after.

In the Game Day app on Android, **Remote** (under **Device**) pairs the same way as the device page. With no remote paired it's one **Add a remote** row, with a **Get one** link to this page. Tap it and press any button on your WiZmote within 30 seconds. **Cancel** stops listening sooner, and if no remote is heard the app says **No remote heard** with **Try again**. When a remote pairs, the app says **Remote paired** and shows the full **Remote** section: the status, **Pair a different remote**, **Unpair remote** and buttons 1 to 4.

:::note[Coming in the next app update]
The iPhone app pairs the same way. Until then, **Remote** under **Settings > Device** has a **Discovery** switch: turn it on and press any button on the remote within 30 seconds.
:::

### Pair from Home Assistant

If you know the remote's address, you can pair it from [Home Assistant](/using/home-assistant/) without pressing anything. Set the panel's **WizMote MAC Address** text entity to it, written like `aa:bb:cc:dd:ee:ff` (capitals and dashes work too), and the panel pairs that remote at once, with no 30-second window. It replaces a remote that was paired before. Anything that isn't an address is refused, and the remote you had stays paired. **WizMote Status** then says **Paired:** and the address.

Two places show a remote's address: **WizMote Status** on a panel it's already paired with, and the panel's log, where a press from a remote that isn't paired writes **Unpaired WizMote** and its address.

## The buttons

| Button | What it does |
| --- | --- |
| **ON** | Turns the panel on. |
| **OFF** | Turns the panel off. |
| Brighter | Raises the brightness by a tenth of full. On a panel that is off, it turns the panel on at the brightness it had. |
| Dimmer | Lowers the brightness by a tenth of full, down to the lowest setting. On a panel that is off, it does nothing, so pressing it in the dark can't leave the panel too dim to see next time. |
| **NIGHT** | Dims the panel right down to a night level, about 8% of full. On a panel that is off, it turns the panel on at that level. |
| **1** to **4** | Your first four favorite teams, until you set them to something else. See below. |

The brightness buttons move the same **Brightness** setting as the device page and the app.

During the [night schedule](/using/brightness-and-clock/)'s hours the remote can always light the panel. **ON**, the brighter button and the numbered buttons, except one set to **Nothing** or an empty slot, turn night mode off for the rest of that night, at the panel's normal brightness. **NIGHT** does the same at the night level, about 8% of full, and pressing it again goes back to the schedule. Dimmer does nothing while night mode has the panel dimmed or dark, since it's already as dim as you set it. The next night the schedule runs as usual.

## The numbered buttons

Buttons 1 to 4 are the first four teams in your favorites list, in order. While the remote is paired, the device page marks them **remote button 1** to **4** under **Favorites** on the Teams tab. Each button also turns on a panel that is off, unless its slot is empty.

- In **Favorite teams**, a button jumps to that favorite. If its game is on, the panel stays on it; otherwise its card shows for a moment and the panel carries on through your favorites.
- In **Live games**, a button switches the panel to Favorite teams and jumps to that favorite. Its card comes up right away when Favorite teams has already read that team; otherwise **Loading scores** shows first while the panel reads it. A button set to **Live games** (below) switches it back.
- A button for an empty slot does nothing: a panel that is off stays off, and [night mode](/using/brightness-and-clock/#night-schedule) stays on.

To change what a button does, reorder your favorites on the device page or in the app. See [Favorite teams](/using/favorites/).

### Choose what each button does

**Remote**, on the device page's Device tab and in the Game Day app, has a picker for each of buttons 1 to 4. A button starts on its own favorite (button 1 is favorite 1, and so on) and stays there until you change it; making a playlist doesn't move the buttons.

The picker starts with **Its own favorite**, then your playlists, then a group for each sport, with every league the panel follows: football (NFL and college), basketball (NBA, WNBA and men's and women's college), baseball, hockey (NHL and men's college), soccer (MLS, Premier League and NWSL) and volleyball (women's college). Under each sport, in this order:

- **All NFL live games** (one for each league in the sport): Live games in that league only. See [One league's live games](#one-leagues-live-games).
- **My football teams**: your favorites in that sport, the same as that sport's row under Playing. It's listed when you have two or more favorites in the sport and favorites in another sport too.
- Your favorites in that sport, each by name: that team, wherever it sits in your list.
- **Another NFL team...** (one for each league): opens a second list with every team in that league. A team that isn't one of your favorites goes on the button only. See [A team on a button only](#a-team-on-a-button-only).

The rest of the choices:

- **Its own favorite**: favorite 1 to 4, whichever team is in that slot. The default.
- A **playlist**, or **My football teams** and the other sport rows: the panel switches to Favorite teams, plays it and shows its name on the board for a moment, in the playlist's [color and icon](/using/playlists/) if you gave it one.
- **All favorites**: back to every favorite.
- **Live games**: back to Live games, with your own leagues, and **Live games** shows on the board for a moment. In Live games it leaves the panel as it is. With one button on Live games, a favorite's button pressed during Live games is no longer a one-way trip into Favorite teams.
- **Nothing**. The press changes nothing on the panel, and a dark panel stays dark.
- A page: **Scoreboard**, **Clock**, **Smart board** or **Effects**, under **Choose what to show** on the device page and **Showing** in the app. The button puts the panel on that page, the same as picking it in the app, so it stops [your list](/using/rotation/). Pressing it while that page is already up leaves it there, except that **Scoreboard** takes down a [race, a golf round or a bout](#during-a-race-a-golf-round-or-a-bout).
- **Keep score**: starts a game of your own on the panel, and turns the remote into its scorekeeper until the game ends. See [Keep score](/using/keep-score/#from-the-wizmote).
- One of your [effect playlists](/using/effects/#effect-playlists), listed after the pages by name, like **Effect playlist: Party**. See [A button that plays an effect playlist](#a-button-that-plays-an-effect-playlist).

The Game Day app has all of these choices except **Keep score**, the sports with **All NFL live games** and **Another NFL team...** included.

:::note[Coming in the next app update]
On iPhone and Android, the app has **Keep score** too, once the panel runs firmware with it.
:::

:::note[Coming in the next app update]
In the app, **Showing** becomes [your list](/using/rotation/), once the panel runs firmware with the list. Tapping a picture there keeps it up and your list stays on. A remote button for a page still stops the list.
:::

A button set to a team, a playlist, a sport, a league, **All favorites** or **Live games** also brings the panel back to the scoreboard when another page is up, so the press always shows. If the [Clock](/using/brightness-and-clock/#choose-what-to-show-the-scoreboard-or-the-clock), the [Smart board](/using/smart-board/) or an [effect](/using/effects/) is up, the button switches back to **Scoreboard** and shows what you pressed. If **After the final** has the clock, the Smart board or an effect up between games, the press ends that too: the panel stays on what you pressed, and the clock, Smart board or effect comes back only after your next game's final. A button set to **Nothing** still does nothing.

### During a race, a golf round or a bout

A numbered button works the same while the Scoreboard has [F1](/using/f1/), [Golf](/using/golf/#the-golf-page) or [UFC](/using/ufc/) up: the panel goes to what the button is set to right away, and stays there. The race, round or bout that was on doesn't take the screen back, and neither does another one that was on behind it. A session, round or bout that starts later comes up as usual, unless it starts within two minutes of the press: the panel takes that one for the one you pressed away. With the **UFC** chip on in Live games, the rest of that night's card stays off too.

To get the race, round or bout back, pick the **Scoreboard** under **Choose what to show** on the device page, or change what the panel follows there or in the app. A restart brings it back too. A button on a golfer you follow leaves the round up, and brings back one that you left.

With [two or four games](/using/games-on-screen/) on the screen, a team's button puts that team's game up on its own. The others come back when the panel moves on from that team, or when you press a button for a playlist, a sport, **All favorites** or **Live games**.

### One league's live games

A button set to **All NFL live games** switches the panel to Live games and follows only NFL games, the same way Live games follows any league. **All NFL live games** shows on the board for a moment, so the press says what it picked. With no NFL game on, it shows what Live games shows between games: your first favorite's card, or recent NFL finals if you have no favorites. The leagues you picked for Live games stay as they are. **Live games** on the device page's Teams tab says **Remote button 2: NFL games only** while it's on.

It stays on through a restart, and ends when you pick a mode, a playlist or another button that picks what the panel follows. A page button (Scoreboard, Clock, Smart board, Effects, an effect playlist) leaves it on. A button set to **Live games** goes back to your own leagues.

### A team on a button only

Pick a team that isn't one of your favorites with **Another NFL team...** and the panel keeps it for that button only. It's saved with your favorites, so the panel can read its games, and it counts toward the 16 favorites the panel holds, but it's no favorite anywhere else: it stays out of All favorites, your playlists, the sport rows, Favorites take over and Turn on for the game. Until you press its button the panel doesn't read its games, and the weather, the ticker's other scores and Flights update as they do without it.

Press the button and the panel switches to Favorite teams and shows only that team: its game while it's on, its next or last game otherwise. Your other favorites don't take the panel over meanwhile. It stays on that team through a restart, and ends the same way as a league's live games.

**Favorites** on the Teams tab lists the team with **Button only** under its name. To make it a full favorite, tap it in the team picker (**Add a favorite**). When no button is set to it any more, it leaves your favorites by itself.

With 16 favorites already saved there's no room for another team: the picker says your favorites are full and leaves the button as it was. Remove a favorite first.

### A button with its own effect

A button set to **Effects** keeps an effect of its own: the effect, its palette, speed and intensity. Two buttons can hold two different effects, like PS Fire on 3 and Rain on 4. Pressing it puts that effect on and switches to **Effects**, so the effect from before doesn't flash up first.

When you pick **Effects** for a button, it saves what **Effects** is set to right then, and the picker shows it as **Effects:** with the effect and palette, like **Effects: Rain, Ocean**. To change it, tap **Change** under that button: it opens the button's own **Effect**, **Palette**, **Speed** and **Intensity**. Changing them changes only the button, not what the panel is playing now. Tap **Done** to close them.

### A button that plays an effect playlist

A button set to an effect playlist switches to **Effects** and plays that playlist from its first effect, or from a random one when **Shuffle** is on. Pressing it again while the playlist plays starts it over. It's the same as tapping **Play** on the playlist: picking an effect, palette, speed or intensity yourself afterwards stops it and keeps what you picked, and so does anything that takes the panel off **Effects**, like a button set to a team.

Under **Effects** on the device page's Display tab, an effect playlist a button plays shows **Button 2** (or whichever) beside its name. The picker lists only effect playlists that have effects in them.

A button set to a team you later remove, a playlist you delete or a sport you no longer have favorites in goes back to its own favorite for now, and **Remote** on the device page says so. So does a button on an effect playlist you delete or take every effect out of, and a button whose effect the panel's firmware doesn't have, after going back to an older version. Set it to something else, or bring the team or playlist back, and it works again. A button set to a playlist or an effect playlist follows it when you rename it. A settings backup carries the four buttons. A team on a button only comes back with its button when you restore one. A team that was one of your favorites when you saved the backup comes back as a favorite, even if the panel has it on a button only now.
