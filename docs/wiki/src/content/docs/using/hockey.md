---
title: "Hockey: NHL and men's college"
description: "What the panel shows for an NHL or men's college hockey game: the period and clock, overtime, shootouts and ties, goal splashes and the playoff series."
sidebar:
  order: 8
---

NHL games get their own board, and men's college hockey games use it too. This page describes a 128x64 display and notes where a single 64x64 panel differs. See [Panel sizes and layouts](/using/panel-sizes/). What changes for a college game is under [Men's college hockey](#mens-college-hockey).

## Before the game

The next-game card shows both logos, your team on the left, with the records under them. A record too long for the space under a logo, like 30-12-10, shows as the team's points instead: two for a win and one for an overtime loss, so **70 pts**. The ticker carries the puck drop day and time in the panel's timezone, the playoff series when there is one, the betting line, over/under and TV channel when ESPN has them and **Odds, TV and win chance** is on, and the arena.

Before a playoff game the ticker starts with the round, like "East 1st Round - Game 2".

After the odds the ticker shows each team's points leader for the season, like "McDavid 9 pts". **Pre-game season leaders** on the device page turns them off.

In Favorite teams, your team has a row in the [Up next list](/using/device-page/#up-next) on the device page.

## During the game

- **The clock and period** under the scores, like "12:34 2nd".
- **Overtime** reads "OT". In the playoffs, where overtime goes on until someone scores, later periods read "2OT", "3OT" and so on.
- **A shootout**, in the regular season, reads "SO".
- **Intermissions** show ESPN's words, like "End of 1st", except after the second overtime and later ones, which read "End 2OT", "End 3OT" and so on to fit the clock row, and "End 2nd" on a 128-wide board when a long record like 12-10-2 is beside it. The ticker shows the series, or the records outside the playoffs. That lasts until the puck drops, even once ESPN shows the next period at its full clock, like "20:00 - 3rd".
- **The ticker** with the last play. Turn it off with **Last play** under **Line at the bottom** on the device page's Display tab. See [The ticker](/using/ticker/).

On a 128-wide board the records under the logos step aside while the clock runs, so "12:30 3rd" reads on its own, and come back for each intermission and at the final. **Team records** on the device page's Display tab keeps them up all game or off until the final; see [Team records](/using/device-page-display/#team-records).

On a 128-wide board the row under the clock spells out **shots on goal**, like "Shots on goal 12-16", your team's shots first, the way the scores sit. Shots come from ESPN's saves and goals, so shootout attempts don't count.

After the first goal the row adds **the latest goal**: when it went in and who scored it, like "Shots 12-16  12:04 Kane". A goal from an earlier period shows its period instead of the clock, like "Shots 21-19  1st Kane", since the clock row above already says which period it is now. A long name shows on its own, like "Shots 6-16  MacKinnon", and one too long to fit leaves the row to the shots. The goal stays on the row until the next one; a goal taken back on review comes off. Now and then ESPN never shows a goal on its own, often one that went to video review; the row then shows just the shots until the next goal.

Between periods and after the final the row is left to the line score and leaders cards. A panel that starts mid-game shows the shots right away and the goal from the next one on.

The board doesn't show power plays. ESPN doesn't send them.

On a single 64x64 panel the clock takes the abbreviations' place during play, and there is no room for the records.

## Goal splashes

A goal fills the screen with a splash in the scoring team's color. Yours says "GOAL". The other side's says their abbreviation and "GOAL", like "PIT GOAL", unless you turn off **Opponent scores too** under **Celebrations** on the device page's Display tab. When two of your favorites play each other in Favorite teams, both teams' show either way. The winning goal in a shootout splashes like any other.

When your team wins, a victory splash says your abbreviation and "WINS".

With **Celebrations** on **Full**, your goal lights the goal lamp: a red beam spins from the middle of the board, the red glow pulses and the frame flashes, with "GOAL!" in white, for 4.5 seconds. The win holds for 10 seconds with the final score under your abbreviation and confetti in your colors. The other side's goals are a dim 2-second flash. **Subtle** keeps every goal and the win to a quick flash in the team's color, 2.5 seconds for your team's; **Off** shows no splash at all.

### Big plays

With **Celebrations** on **Full** and **Big plays** on (the default), a **hat trick**, one player's third goal of the game, gets a pixel-art show in your team's colors in place of the plain goal lamp: the lamp spins, "HAT TRICK!" drops in letter by letter and hats rain down onto the ice. 4.5 seconds.

Your team's hat tricks show. Both teams' show when two of your favorites play each other in Favorite teams, and in Live games with **Opponent scores too** on, unless **Favorites take over** has put your team's game up. Turn **Big plays** off under **Celebrations** on the device page to keep the plain goal lamp. On **Subtle** the goal flashes like any other.

The panel counts goals from ESPN's goal count for each player during the game, so it can miss a hat trick when it started showing the game after the player's second goal, but it never shows one that isn't. When ESPN's count catches up a read after the goal, the goal lamp plays first and the hat trick on the next read, about 10 seconds later.

Power play and shorthanded goals get the plain goal lamp: ESPN's live game data doesn't say which goals they are.

## The playoff series

In the playoffs the series, like "CAR leads series 2-0", is in the ticker before the game, and takes the records' place during intermissions and at the final. It isn't on the board itself.

## The final

The ticker says "Final", or "Final/OT", "Final/SO" or "Final/2OT", with the series or the records. In Favorite teams the final stays up for the **Stays after the final** time (see [Favorite teams](/using/favorites/#when-a-game-is-on)). In Live games, when nothing is live and the panel shows your first favorite, the final stays up for half an hour, then the panel looks up the team's next game.

At the final the board takes turns, 10 seconds each, with the line score: each team's goals by period and the total, with one OT column after overtime (SO after a shootout). On a 64x64 panel the teams sit side by side under their abbreviations, with the periods down the left.

A **Game leaders** card joins the turns: each team's logo and abbreviation with its goal and assist leaders, like "Johnson 2 goals" and "Werenski 2 assists". It shows once at the second intermission and takes its turn at the final. On a 64x64 panel it's the goal leader only, under each abbreviation. Turn it off under **What takes turns** on the [device page](/using/device-page-display/#what-takes-turns)'s Display tab.

With **Last play** on, the final's ticker also runs the goals the panel saw, like "P2 12:04 Crosby goal, PIT 2-1", each with the score it made, and ESPN's headline for the game when it has one. When goals from both sides reach the panel in the same read and ESPN doesn't say which came first, the earlier ones run without a score, like "P2 PIT goal".

A postponed, canceled or suspended game shows ESPN's word for it and gets no victory splash.

## Men's college hockey

Every Division I team is in the team chooser: on the device page's Teams tab, tap **Add a team**, then **Hockey**, then **Men's college hockey**. The season runs from October to the Frozen Four in April. A college game uses the board above, with these differences:

- **Rank**: a ranked team has its rank in the ticker in front of its abbreviation, like **#9 MSU**, before the game, between periods and at the final. The rank comes from ESPN with the game.
- **Records** are wins, losses and ties, like **7-4-2**, the way ESPN writes them, and always show as they are, never as points.
- **Overtime** in the regular season is 5 minutes and reads "OT". A game still tied after it stays a tie: the final reads "Final/OT" with the score level, and there is no victory splash. Conferences settle some ties with a shootout for their standings, but ESPN doesn't show those, so the board doesn't either.
- **Tournament overtime**, in a conference tournament or the NCAA tournament, goes on until someone scores, so later periods read "2OT", "3OT" and so on, and so does the line score's OT column.
- **The row under the clock** and the ticker's last play stay empty: ESPN's college hockey data has no shots or plays. For the same reason there is no hat trick show and no **Game leaders** card.
- **Splashes** are white, since ESPN gives college teams no colors here.
- A long abbreviation from ESPN, like **STONEHILL**, shows as the short one from the team picker, **STO**, everywhere the panel names the team: on the board, on the **Later today** and final cards, in the ticker's other scores, on the **Schedule** page, and as your next game at the end of setup and on the device page. It fits under the logo that way.
