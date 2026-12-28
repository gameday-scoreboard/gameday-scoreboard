---
title: "The ticker"
description: "The scrolling line along the bottom of the panel: what it shows before, during and after a game, the switches that control it, and its speed."
sidebar:
  order: 10
---

The ticker is the line that scrolls along the bottom of the panel. The device page calls it **Line at the bottom**, and the Game Day app calls it **Ticker** until its next update. It carries what doesn't fit on the board: the kickoff time and odds before a game, the situation and the last play during it, and the result after.

:::note[Coming in the next app update]
On Android, the app calls it **Line at the bottom** too.
:::

## What it shows

| When | What scrolls |
| --- | --- |
| Before the game | The kickoff day and time in the panel's timezone, the odds and TV channel, the venue, and each sport's extras: a bowl or playoff name in football, the probable pitchers in baseball, the playoff series in basketball and hockey, form and the cup stage in soccer. |
| During the game | The game situation and the last play, each with its own switch. |
| At a break | Halftime in football, the hits and errors between half innings in baseball, the series or the team stats in basketball, the series or records in hockey, and the goals, cards and stats at half time in soccer. |
| After the final | "Final" with the records, or the sport's result line, like hits and errors in baseball or the goals in soccer. |

A college team ranked in the AP Top 25 has its rank in front of its name in the ticker, before the game, at halftime and after the final, like "#19 ILL", or "#19 ILL 7-0" where the ticker gives the records.

Before a playoff game in baseball, basketball and hockey, the ticker starts with the round, like "NLCS - Game 2", as football's does with a bowl or playoff name.

Before a regular-season football game the ticker starts with the week, like "Week 8". Before any game at an open-air venue it ends with ESPN's forecast for it, like "76F Cloudy at Hard Rock Stadium". Indoor venues and games with no forecast keep just the venue.

The forecast follows the **Degrees** setting ("24C Cloudy at Hard Rock Stadium"), and a football, baseball or soccer game ESPN has no forecast for gets one from the National Weather Service in the US or from Open-Meteo. See [The forecast for kickoff](/using/weather/#the-forecast-for-kickoff).

Before a football game the ticker also shows each team's passing leader for the season, like "Prescott 1,381 yds 9 TD", after the odds.

Baseball, basketball and hockey get season leaders too, after the odds: the home run leader in baseball, like "Bauers 26 HR", with the RBIs when the same player leads both, like "Machado 30 HR 91 RBI"; points per game in basketball, like "Allen 21.0 PPG"; and points in hockey, like "McDavid 9 pts".

On a single 64x64 panel, which has no room for the records on the board, the ticker shows both teams' records before the game, in football, baseball, basketball, hockey and volleyball. They come after the kickoff time, or after the playoff series in baseball, basketball and hockey when there is one.

At halftime and the final, with **Last play** on, the ticker also runs the scoring plays the panel saw in football, baseball and hockey, like "Q1 7:12 Lamb 12 yd pass, DAL 7-0", and at the final ESPN's headline for the game when it has one. A field goal that is blocked and run back for a touchdown reads "Q4 blocked FG return, PHI 33-26", with the player and the yards when ESPN's short summary of the play names him. A score taken back on review drops off the list after a minute and a half. The board takes turns with the line score at the same time, whatever the switches say.

Each sport's page has the details: [Football](/using/football/), [Baseball](/using/baseball/), [Basketball](/using/basketball/), [Hockey](/using/hockey/), [Soccer](/using/soccer/) and [Volleyball](/using/volleyball/).

Accented letters in names, like the é in Atlético or the ñ in Peña, show in the pre-game ticker and the panel's other small text. Two places still spell names without them, like "Martinez" for Martínez: soccer's ticker once the match starts, and the scoring plays and headline at halftime and the final.

## The switches

**Line at the bottom** on the device page's Display tab has a switch for each part. All of them start on.

| Switch | What it adds |
| --- | --- |
| **Down and distance** | Football: the down, yards to go and where the ball is, like "3rd & 4 at FIU 31". |
| **Count and at-bat** | Baseball: the count, outs, pitcher and batter. |
| **Match stats** | Soccer: goals, cards, possession and shots. |
| **Last play** | ESPN's latest play in every sport. In soccer, the latest goal or card. A very long play is cut short and ends in "...". |
| **Odds, TV and win chance** | The line, over/under and TV channel before the start, in every league, when ESPN has them. In football, the win chance during the game. |

In football, **Last play** also adds how the drive went after a touchdown or field goal, like "Drive: 4 plays, 58 yards, 1:36", once, with the scoring play. **Odds, TV and win chance** shows ESPN's win chance during the game, like "KC 72% to win", for the side it favors, when ESPN has one.

On a 128-wide board the row under the clock says some things itself, so the ticker leaves them out instead of saying them twice:

- In football, while **Win chance** under **Field and win chance** is on, the win chance is on the row and not in the ticker. With it off, or on a single 64x64 panel, the ticker keeps it. Either way it shows only when it's news: when the game comes up, after a touchdown, field goal or turnover, and when ESPN's number moves 10 points or more since it last showed, no more than once every 3 minutes for a move. In the ticker it then stays until the next play, so a full pass reaches it.
- In football, the down and distance, like "3rd & 4 at FIU 31", is on the field strip (or the row under the clock with **Field strip** off), so the ticker leaves it out and goes straight to the last play. A single 64x64 panel keeps it in the ticker.
- In basketball, the ticker's row belongs to the row above it during the game: the two tell one story at a time, with the team and what's happening over the detail (see [Basketball](/using/basketball/#during-the-game)). The ticker is back at halftime, before and after the game, and when it has a notice to show. A single 64x64 panel keeps the ticker.

A **Pre-game season leaders** switch, on to start, adds the season leaders before the game. Like the situation switches, it shows only on a panel that follows a sport it covers: football, baseball, basketball or hockey.

These three, Down and distance, Count and at-bat and Match stats, are the game situation for their sport. Hockey and basketball have no situation line, so they have no switch of their own. The card only shows the switches for sports your panel follows, from your team, your favorites and the leagues you picked for Live games, so turning off football's line leaves baseball's count alone.

With every switch off during play, the ticker shows ESPN's short status for the game, like the clock.

The game clock always has its own row on the board, so it never goes in the ticker.

## Other games' scores

**Other games' scores** on the Ticker card adds the rest of the day after the game's own line: the scores of other games today in the leagues your panel follows, three at a time. It starts off.

Each time the line comes around, the next three games take their place, so a busy Sunday goes by a few games at a time:

`Allen pass short right to Kincaid for 12 yards | PHI 7 ARI 14 1st 6:43 · KC 21 DEN 17 Final · CAR @ MIN 4:25 PM`

- A game later today reads like "CAR @ MIN", or "UVA vs NU" at a neutral site, like a bowl game or a tournament game.
- The team names are in each team's color. A live game's clock is yellow, a final is gray, and a game later today shows its start time in blue, or TBD when it has none yet.
- At the final, the winner's score is bright and the loser's is dim.
- Your favorites' games come first, then the live ones, then the finals, then the games still to come in order of their start. In college football and basketball, ranked teams come before the rest.
- The game on the board is left out, since its score is already there. Its own line reads the same as with the switch off, a college team's rank included: `#8 ORE, #19 ILL | PHI 7 ARI 14 1st 6:43`.
- The leagues are the board's own and your favorites' leagues, up to four. As Live games moves from one league to another, the scores change with it. Golf, F1 and UFC have no games to list.

The panel reads each league's day of games every 2 minutes while one of its games is on or about to start, and every 15 minutes otherwise. It reads them only between its own score reads, and drops a day read when the game's next score read comes due, so the score on the board updates as quickly as with the switch off. With two of your favorites on at once, the other scores keep coming, whether **Score banner** and **Jump to the action** are on or off.

When a league's day can't be read, its scores stay up for 6 minutes from its last good read while one of its games is on, and 30 minutes otherwise, then leave the ticker until a read gets through, so an old score never shows as live. The panel tries that league again after a minute, then less and less often, until it tries about every 5 to 10 minutes. When ESPN turns the panel away it waits longer: a few minutes at first, then longer each time up to about an hour, or as long as ESPN asks when that is longer, up to about an hour.

In [Live games](/using/modes/#live-games) with **Switch every** at 5 seconds, the ticker shows only the line of the game on the board, since the panel moves on before it could read the other scores. They show at 10 seconds and up, and at 5 seconds while **Pick the best game** decides when to move. Favorite teams shows them at any **Switch every**. With two favorites on **Take turns** at the shortest times, a league with a big day, like college football on a Saturday, can take longer to read than one game's turn: the panel moves on on time and tries that league again a minute later.

The scores show while the board has a game up, before, during and after it. They wait while a recap or the demo plays. During a basketball game on a 128-wide board, the row under the clock takes the ticker's place as usual (see [The switches](#the-switches)), so the scores show at breaks and before and after the game.

## Messages in the ticker

The ticker also says when something needs your attention:

- **Pick a team in the Game Day app, or hold the button for a code to scan**: the panel has never had a team, mode or favorite picked. It goes away once you pick one, from the app, the device page or Home Assistant. Holding the button shows a QR code that opens the device page. See [Pick your team](/get-started/pick-your-team/).
- **no update for** and a number of minutes, or **no update yet**: the panel has missed three reads from ESPN in a row. The score may be old. The line ends with why: **waiting on ESPN**, or **can't get online** when the internet is out. It clears by itself when a read comes through. In Favorite teams with no game near, that can take up to 15 minutes after the internet is back.
- **Favorites: add teams in the app or on the page**: the panel is in Favorite teams with no favorites.
- **No live games, showing** and a team, like "No live NFL games, showing DAL": Live games found nothing on, so it shows your first favorite until a game starts. See [Show: Favorite teams, Live games](/using/modes/#when-nothing-is-live).

- **Update ready: open the Game Day app**: a new firmware release is out. It shows for an hour a day, starting at 5 PM or the first time after that the ticker is on screen with no live game, and never during one. It goes away once you install the update. A release that fixes something broken says **Important update ready** instead. A panel with **Install updates automatically** on doesn't show it, since it installs the update overnight. See [Firmware updates](/using/updates/#update-ready-on-the-ticker).

For the messages that take over the whole board, see [Panel messages](/help/panel-messages/).

A panel that runs warm, or restarted because its power dipped, says so on its bottom line every two minutes, for 15 seconds: "Running warm" in orange or "Power dipped" in red. It stays at your brightness for both. See [Heat and power protection](/using/brightness-and-clock/#heat-and-power-protection).

## Speed

**Speed**, at the top of **Line at the bottom** on the Display tab, sets how fast the ticker scrolls, from 1 (slowest) to 20 (fastest). Each step is a little faster than the one before it, by about the same amount all the way up, so the middle of the range is comfortable reading speed:

| Speed | About how many letters a second |
| --- | --- |
| 1 | 1 |
| 5 | 2 |
| 10 | 4 |
| 15 | 9 |
| 20 | 22 |

A new panel starts at 10. The speed stays the same whatever the length of the line, so a long last play scrolls at the same pace as a short one.

The ticker speed used to run from 1 to 10. A panel updating from that scale goes to 10, which is the old scale's 1, and you can set it again from there.
