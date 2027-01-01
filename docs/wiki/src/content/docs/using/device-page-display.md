---
title: "Device page: Display tab"
description: "Every row on the device page's Display tab: before, during and between games, celebrations, the bottom line, the night schedule and the other screens."
sidebar:
  order: 2.2
---

What's on the **Display** tab of [the device page](/using/device-page/).

## Before a game

**Turn on for the game** is off to start. It turns a panel you switched off back on before a game of your team or a favorite, and for a race, a golf round or a bout you follow. **Turns on** sets how early, 5 minutes to 2 hours before (15 to start). See [Turn on for the game](/using/brightness-and-clock/#turn-on-for-the-game).

## During a game

### Games at once

**How many games** puts **Two games** or **Four games** on the panel together while more than one is on, your favorites first. **One game** to start. With more than one, **Look** picks how they are drawn: **Hot seat**, **Color wall** or **Every field**. Not on a single 64x64 panel. See [Two or four games at once](/using/games-on-screen/).

### Line at the bottom

What scrolls along the bottom of the panel, the ticker. The switches all start on except **Other games' scores**. See [The line at the bottom](/using/ticker/).

| Setting | What it does |
| --- | --- |
| **Speed** | How fast the line scrolls, 1 to 20. A new panel starts at 10. See [Speed](/using/ticker/#speed). |
| **Down and distance** | Football: the down, yards to go and where the ball is. |
| **Count and at-bat** | Baseball: the count, outs, pitcher and batter. |
| **Match stats** | Soccer: goals, cards, possession and shots. |
| **Last play** | ESPN's latest play in every sport. In soccer, the latest goal or card. |
| **Odds, TV and win chance** | The line, over/under and TV channel before the start, when ESPN has them, in football who is favored to win during the game, and in volleyball the TV channel during the match. |
| **Pre-game season leaders** | Before the game, each team's season leader: the passing leader with yards and touchdowns in football, home runs in baseball, points per game in basketball and points in hockey. |
| **Other games' scores** | Off to start. After the game's own line, the scores of other games today in the leagues the panel follows, three at a time, in each team's colors. See [Other games' scores](/using/ticker/#other-games-scores). |

Only the switches for sports your panel follows are shown. Hockey and basketball have no game situation line, so they have no switch of their own.

### Field and win chance

A picture of the game in the row under the clock, on a 128-wide board. A single 64x64 panel has no room for that row, but **Win chance** still turns its halftime and final chart on or off there. Both start on. The line isn't in the list when the panel only follows sports with nothing to turn off here (hockey, baseball, soccer, volleyball).

| Setting | What it does |
| --- | --- |
| **Field strip** | Football: the field across the row, with the ball, the line to gain and the direction of play. See [Football](/using/football/#during-the-game). |
| **Win chance** | Football and basketball: the row under the clock takes turns with the team ESPN favors in words, like "ND 84% to win", when the game comes up, after a touchdown, field goal or turnover, and when the number moves 10 points or more (basketball: when it comes up and on a move). At halftime and the final it also turns on or off the [win chance card](/using/football/#halftime-and-the-final), the whole game drawn as one line, on every panel size. |

### What did I miss?

**Play the scores you missed** is off to start. With it on, a panel turned on in the middle of a football game shows the live score, then plays the scores you missed and goes back to the game. See [What did I miss?](/using/football/#what-did-i-miss).

### Team records

Each team's record sits under its logo on a 128-wide board before and after every game (a single 64x64 panel has no room for them). During a game it shares the row with the clock, so a long record like hockey's "16-11-3" sits right against "12:30 3rd". **During games** picks what happens then:

| Choice | During the game |
| --- | --- |
| **At breaks** (the default) | Off while the clock runs, back when it stops between periods: the end of a quarter or period, halftime, a hockey intermission, between half innings in baseball and between sets in volleyball. |
| **Always** | Up the whole game, beside the clock. A college hockey record of eight characters, like "10-10-10", still steps aside while the clock runs, since the two would overlap. |
| **Never** | Off from the start until the final. |

Football's timeout pips and soccer's red card marks stay under the logos either way.

### Celebrations

The panel fills the screen with a splash when someone scores, in the scoring team's color. On a white or pale team color the words are dark so they stay readable. Your team's always show. **Opponent scores too** turns the other side's on or off in football, baseball, hockey, soccer and volleyball, where a set won is the score that splashes. Basketball celebrates the win and, on **Full**, your team's threes, dunks and alley-oops. The other side's show only in Live games, with the switch on.

A **Celebrations** choice sets how big the show is:

- **Full** (the default): fireworks over goalposts for a touchdown, a light sweep for a field goal, a run or a volleyball set, the ball arcing out of the park for a home run, a rippling net for a soccer goal, the spinning red goal lamp for a hockey goal, a three dropping through the hoop in basketball, and when your team wins, a victory screen with the final score under its name and confetti in its colors for 10 seconds.
- **Subtle**: a quick flash in the team's color with white words, for every score and the win.
- **Off**: no full-screen splash at all. The scores on the board still change, and Home Assistant still gets its events.

**Big plays**, on by default, gives some plays a pixel-art scene of their own on **Full**: a basketball dunk or alley-oop (see [Basketball](/using/basketball/)), a hockey hat trick (see [Hockey](/using/hockey/#big-plays)), a baseball grand slam or walk-off (see [Baseball](/using/baseball/#big-plays)), a soccer brace, hat trick, penalty or late go-ahead goal (see [Soccer](/using/soccer/)), and your football defense's interceptions, pick sixes, fumble recoveries and sacks (see [Football](/using/football/#big-plays)). Off, every score and the win keep their show; only the big plays go.

The other side's scores stay quiet in every setting: a dim flash with white words, over in 2 seconds, and only with **Opponent scores too** on. In the Live games mode nobody is "the other side": the first team's scores always get the full show in its colors, and with **Opponent scores too** on the second team's do too. When two of your favorites play each other in Favorite teams, neither is the other side: both get the full show.

Each score and each win celebrates once. When ESPN drops a score for a moment and brings it back, the board's number follows but the show doesn't play again. A score that stays off for a minute and a half, like a touchdown overturned on review, is gone for good, and the next one celebrates as usual.

**Try it** plays a score celebration on the panel right away, so you can see your pick before a game: your first favorite's, in its sport and colors (a touchdown for a football team, a goal for hockey or soccer, a home run, a three, a set), as **Full** or **Subtle** shows it. With no favorite, the panel plays **GAME DAY!** over confetti in gold. A favorite added a moment ago can show in gold too until the panel has read its colors. The board comes back when it ends. With **Celebrations** on **Off**, **Try it** isn't on the page, and neither is **Celebrate** on Home. The panel says no, with the reason on the page, while its screen is off or dark for the night, while a game is live on the board, and while something other than the board is up: another page such as the Clock or Effects, a golf round, race or fight, **Two games** or **Four games** at once, or the 3D stadium flyover before a kickoff.

**3D stadium flyover**, on by default, flies over the city to the stadium where your game is being played: five minutes before an NFL kickoff the camera flies in and stays over the stadium until the game starts. It plays on a panel two modules wide (128x64), at the stadiums that have a flyover; anywhere else the panel shows the scoreboard as always. **Before kickoff**, under it and on by default, is that flyover. Turning **3D stadium flyover** off hides **Before kickoff**, keeps its setting, and stops the panel downloading stadium files. See [Football](/using/football/#3d-stadium-flyover).

## Between games

### After the final

**The panel should** picks what the panel does once a final has been up a while: **Stay on the scoreboard** (to start), **Turn off**, **Show the clock**, **Show the Smart board**, **Show effects**, **Show flights** or **Show the weather**, until your next game is close. See [After the final](/using/brightness-and-clock/#after-the-final).

**Holiday effects** is on to start, and only shown with **Show effects**. On July 4, Halloween and December 24 to 26, the effect between games is the holiday's. See [Holiday effects](/using/effects/#holiday-effects).

### What takes turns

The cards the panel goes through when no game is on, like the next game, the weather and the news. **Showing now, in this order** lists the ones that are on. Tap one to see what it does, and for **Golf leaderboard** its tours; the **✕** beside it turns it off. **Add a card** lists the ones that are off, under **Game info**, **Sports news** and **More**, each with an **Add** button.

Your own countdown, message and pictures take turns too. Each has its own line under **Between games**, with a **Show between games** switch at the top. While they're on, the list names them under **Also taking turns**, with a link to each.

| Card | What it is |
| --- | --- |
| **Next game** | The next game's board. Off, the panel shows the [clock](/using/brightness-and-clock/#the-off-season-clock) between games instead, with the next game under the time. |
| **Clock** | The clock between seasons, when no game is coming up for weeks. Off, the next game's board stays up instead; in Live games with nothing in the last week and no favorite to show, the board says there are no live games. |
| **Countdown to the next game** | The countdown to your next game. |
| Your countdown to a day | The turn at the end of every minute. Set and switched under **Countdown to a day**. |
| Your message | Your [message between games](/using/messages/). Set and switched under **Message between games**. |
| Pictures | Your [pictures](/using/pictures/)' turns. Added and switched under **Pictures**, or on the Pictures tab of a panel with a picture library; they stay saved while it's off. |
| **Game leaders** | Each team's top players at halftime and the final: passing, rushing and receiving in football, points and rebounds in basketball, goals and assists in hockey, the starting pitcher and top hitter in baseball. The card takes a turn with the board and the line score, 10 seconds each: once at halftime, and at the final for as long as the final is up. When two or more games take turns on the board, each one carries on with its next card when it comes back. While another page or a message is over the board, or the screen is off, the cards wait, so the one at halftime is still to come when the Scoreboard is back before play starts again. The panel reads the box score once at halftime and once at the final, never during play. In [Live games](/using/modes/#live-games) with **Switch every** at 15 seconds or less, the card doesn't show while another game is on: there's no time for the read and its turn before the panel moves to it. |
| **College Top 25** | The AP poll between games while you follow a college football or men's college basketball team. See [College Top 25](/using/top-25/). |
| **Schedule** | A favorite's next three games, for teams in every league but MLB. See [Schedule and season recap](/using/schedule/). |
| **Season recap** | A favorite's record and playoff result between seasons, for teams in every league but MLB. |
| **News headlines** | ESPN headlines for your teams or leagues. See [News headlines](/using/news/). |
| **Weather** | The forecast for your town. See [Weather](/using/weather/). |
| **Game Day card** | A QR code for gameday-scoreboard.com every 20 minutes, for a panel other people see. See [Game Day card](/using/gameday-card/). |
| **Golf leaderboard** | PGA Tour, LPGA and DP World Tour leaderboards, for the tours you tap inside the card and the tours of golfers you follow. The panel lists the tours it has, so the chips match its firmware. See [Golf](/using/golf/). |

Every card is on to start except News headlines, the Game Day card and Weather (on once you set a town). A card with nothing to show yet says what it needs under its name: a college football or men's college basketball team for College Top 25, a team outside MLB in Favorite teams for Schedule and Season recap, a town for Weather. You can still turn it off before then. The list is part of the [settings backup](/using/backup/).

### Your message, pictures and countdown

- **Message between games**: your own text, or a list from a web address, that takes turns with the scoreboard, with **Show it** for how often. See [Your own messages](/using/messages/#a-message-between-games).
- **Pictures**: up to 4 of your own pictures or GIFs. **Add a picture**, and **Delete** next to each one. On a panel with a picture library, this line opens the **Pictures** tab, and **When they play** there lists when each picture comes up. See [Pictures](/using/pictures/).
- **Countdown to a day**: a **Name** and a **Day** to count down to, like Christmas, with **Clear the countdown** to remove it. See [Countdowns](/using/countdowns/#your-own-countdown).

## At night

**Night schedule** is off to start. **Overnight, the panel should** has three choices: **Stay on**, **Dim** or **Go dark**. With Dim or Go dark, set **Starts at** and **Ends at**, and for Dim the **Night brightness**. On Dim, a live game of your team or a favorite, or a race, a golf round or a bout you follow, brings the panel to normal brightness. On Go dark, the panel stays dark during a live game too. The remote, a team pick or **Panel on** turns the schedule off for the rest of the night. See [Night schedule](/using/brightness-and-clock/#night-schedule).

## The other screens

The settings for the screens you add under **Choose what to show** on Home. Each change shows on the panel as you tap it, if that screen is up.

- **Clock**: **Look** picks how the time is drawn, and **Show date** is under it while the look is **Digital**. See [The Clock page](/using/brightness-and-clock/#the-clock-page).
- **Weather**: a **Town or ZIP code** box with **Look up**, the place the panel found, and when the forecast was last read and what it said. **Look** picks **Sky**, **Big picture**, **Day ahead**, **Posters** or **Take turns**, by picture. **Degrees** picks °F, °C or Auto, and **Bottom line** picks whether the [bottom line](/using/weather/#the-line-along-the-bottom) takes turns or stays on one thing. **Weather from** picks **The usual sources** or [**Pirate Weather** or **Tomorrow.io**](/using/weather/#use-pirate-weather-or-tomorrowio-with-your-own-key), each with a box for a key from a free account of your own. See [Weather](/using/weather/).
- **Flights**: **Looks** (**Radar**, **All around you**, **Flight board**, **The trip**, **Tilted radar**, **Ride along**, **Night map** and **Globe**, any of them on), **Beside the radar** (**One plane** or **Closest planes**), **Within**, **Rare planes** (**Off**, **On Flights** or **Take the panel**), **Which planes**, **When the sky is empty** and **Show the Space Station passing over**. **Where the planes come from** has an optional **ADS-B receiver**, an optional **adsb.lol key** and **Read adsb.lol every**, 3 minutes to start. A line says what it's reading. See [Flights](/using/flights/).
- **Effects**: one of 52 moving patterns in place of the scoreboard, with **Effect**, **Palette**, **Speed** and **Intensity**. **Effect playlists** are up to 4 named lists of effects the panel steps through, each effect with its own palette, speed, intensity and time on screen, and a **Shuffle** switch. **New effect playlist** makes one and **Play** starts it. Once you have one, an **Effect playlist** picker starts or stops it. See [Effects](/using/effects/).
- **Smart board**: the words and color of its four rows, **Row 1** to **Row 4**, with **Edit** or **Add** on each. Home Assistant usually fills them, and writes over a row you change here at its next update. See [Smart board](/using/smart-board/#the-rows).

:::note[Coming in the next app update]
The Game Day app gets the Clock's **Look** and **Show date** too. Until then, set them on the device page.
:::
