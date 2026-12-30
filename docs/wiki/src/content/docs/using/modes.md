---
title: "Show: Favorite teams, Live games"
description: "The two things the panel can follow, how it picks a game, when it moves on, and what it shows when nothing is on."
sidebar:
  order: 3
---

**The Scoreboard follows** on the device page's Home tab has two choices, **Favorite teams** and **Live games**. They choose what the panel follows. The Game Day app has the same choice. The panel changes over right away and keeps the choice through restarts.

To follow one team, make it your only favorite.

## Favorite teams

The panel cycles through up to 16 favorite teams, and a favorite's game takes the panel shortly before kickoff. With one favorite, the panel follows that one team. See [Favorite teams](/using/favorites/) for how it works and its settings, and [Playlists](/using/playlists/) to play a group of them. **Playing** on the Home tab also has a row for each sport you follow, and rows for bowl season, the NFL playoffs and the NCAA volleyball tournament while each is on; see [Tournament rows](/using/playlists/#tournament-rows-bowl-games-nfl-playoffs-and-ncaa-volleyball).

### How a team's game is shown

- **Before the game** the board shows both logos and the matchup, and the ticker gives the kickoff day and time in the panel's timezone, plus the line, over/under, TV channel and venue when ESPN has them. Each sport has its own details; see [Football](/using/football/), [Baseball](/using/baseball/), [Basketball](/using/basketball/), [Hockey](/using/hockey/), [Soccer](/using/soccer/) and [Volleyball](/using/volleyball/).
- **During the game** the panel reads ESPN every 10 seconds, about as often as ESPN updates.
- **After the final** the score stays up for a while, then the panel moves on to the team's next game.
- **A game that starts again**, like one ESPN called final a moment too early or one suspended for rain and finished later that night, gets the panel back. The panel looks at it a few times over the hour after it was last live, every 3 minutes at first and then every 10, and for up to 8 hours when ESPN says suspended or postponed. Live games does the same when nothing else is on.

Far from kickoff the panel checks the game every 15 minutes, and every minute in the last hour before it starts. If a read from ESPN fails, it waits longer before each new try.

Your team is always on the left of the board.

Before the game, the board takes turns with a big countdown to kickoff in your team's colors, like "2d 14h". See [Countdowns](/using/countdowns/).

### When your teams have no game coming

Between seasons the board shows a clock instead of an empty scoreboard. See [Favorite teams](/using/favorites/) and [Brightness and the clock](/using/brightness-and-clock/).

### A panel with no favorites

A new panel has no favorites. Until you add one, it shows live games as Live games would, and when nothing is on, the latest final scores and the games still to come (see [When nothing is live](#when-nothing-is-live)). Add your first favorite and the panel puts that team's game up right away, even while the final scores are turning. The ticker asks you to pick a team until you choose a mode or a favorite. The panel asks once, right after it joins Wi-Fi, and never covers the board to ask again. In Favorite teams with no favorites, the ticker starts with "Favorites: add teams in the app or on the page". See [Pick your team](/get-started/pick-your-team/).

A panel with no favorites follows live games in every league it supports, not only football: NFL, college football, MLB, MLS, Premier League, NWSL, NBA, WNBA, men's and women's college basketball, NHL, men's college hockey and women's college volleyball. On a weeknight in October that means the hockey, basketball and baseball games that are on. Men's and women's college basketball come from the Top 25 games until you add a favorite, and once you add a college basketball team, or choose men's or women's college basketball in Live games, the panel follows every Division I game in that league. When nothing is live, the Later today games and the final scores cover every league too.

## Live games

The panel follows a game in progress, picked at random from the leagues you choose, and moves to another one when that game ends or after **Switch every**: 5, 10, 15, 30 or 45 seconds, or 1 to 30 minutes. When it moves on, it picks a different game from the one it showed last, if another one is on. When it's the only game on, the panel stays on it, and a score right as **Switch every** comes around still gets its splash. Turned off, on another page or restarted, it stays with the game it was showing while that game is on, and **Switch every** starts again from when it's back. Splashes name the team that scored, like "DAL TOUCHDOWN", since there is no "your team" here. With **Opponent scores too** off, only the team on the left gets them.

To find a game, the panel reads each league's scoreboard in turn, starting with the leagues that had a game on the last time it looked. When the board has no game on it (at startup, after you change the mode, the leagues or your favorites, or when the first game of the day starts), the panel shows the first game in progress it finds and reads the other leagues behind it, so a game is up within seconds even with every league on. With **Pick the best game** off, that game stays until it ends or **Switch every** comes around. With it on, the panel moves once more if a clearly better game turns up in the other leagues.

With **Switch every** under a minute, the panel moves between the games it found the last time it read the leagues, and reads only the game it moves to, so the next one is up within a second or two. It reads every league again once a minute, so a game that just started joins within a minute. With only one game on at the last read, it stays on that game until the next read. At 5 seconds the ticker shows only the game on the board, not [other games' scores](/using/ticker/#other-games-scores), and at 15 seconds or less the **Game leaders** card doesn't show while another game is on.

**Pick the best game**, under **Live games** on the device page's Teams tab, starts off. Turn it on and Live games follows the best game on instead of a random one:

- **The best game** is the closest one with the least time left. A game in overtime or extra innings comes first, and in college a ranked team, more so a top-ranked one, moves a game up.
- **It never leaves mid-play.** The panel looks for a better game at the end of a quarter, period or half inning, at halftime, or when the game ends, and no sooner than **Switch every** after the last look. It stays on the game it shows unless another one is clearly better.
- **Upset alert.** When the better-ranked college team trails (a ranked team behind an unranked one, or behind a lower-ranked one) in the fourth quarter, the last ten minutes of a basketball game, or overtime, the panel flashes **UPSET ALERT** in red over that game, once a game. Those games also jump to the front of the line.

Leave **Pick the best game** off for a random game and a move every **Switch every**.

A late game, like a 10:30 PM Eastern college football kickoff on the West Coast, stays in Live games until it ends, past midnight too. A Hawai'i home game that starts after midnight Eastern comes up too.

A soccer match has no stops in play, so it counts as at a break from the 45th minute to halftime and from the 90th minute on. The panel looks once per break: a long break, like a hockey intermission, gets one look instead of one every **Switch every**.

### Favorites take over

Turn on **Favorites take over**, on the Teams tab under **Switch every**, and a game one of your [favorites](/using/favorites/) is playing gets the panel while it's on, whatever else is live. Live games carries on as usual the rest of the time. Your favorites can be from any sport, like the Cowboys, Mavericks, Stars and Rangers on one list.

- The panel moves to a favorite's game when it starts, even in the middle of another game, and stays there until it ends. A panel that loses power during the game comes back to it and stays there too.
- When the game on the board ends, its final and your team's win show before the panel moves on to another game.
- Your favorite is the panel's own team, on the left, and its scores always get a splash, the same as in Favorite teams. The other side's follow **Opponent scores too**.
- **Two teams at once** on the Teams tab picks what happens when two of them play, the same setting Favorite teams uses. **Stay with the higher team** stays on the favorite higher in your list, and moves to a higher one when its game starts, after a power cut too. **Take turns** switches between your favorites' games every **Switch every**.
- Only favorites in the leagues Live games follows count. On automatic leagues, that's all of them.

Turning **Favorites take over** on, or adding a favorite while it's on, brings a favorite's game that's on now to the board within a few seconds.

While a favorite has the panel, the line under **The Scoreboard follows** says so, like **Dallas Cowboys are on, so the panel stays on the game until it ends**. **Favorites take over** is off until you turn it on.

With **Stay with the higher team**, the panel also checks every **Switch every** (at least every 5 minutes) for a higher favorite whose game started without a set time, like the second game of a doubleheader, so it doesn't wait for the lower favorite's game to end. With **Take turns**, the switch between your favorites' games comes only every **Switch every**, not also when another favorite's game is about to start.

### Choosing the leagues

**Leagues**, under **Live games** on the device page's Teams tab, shows the leagues Live games follows as chips. Tap one to turn it off. **More leagues** under them opens the list of sports: tap a sport to see its leagues, and a league to turn it on or off. While the panel is on Live games, Home has a **Leagues** button that opens it.

Until you pick any, Live games follows the leagues of your favorites, and the page says so. The first tap chooses by hand; **Back to automatic** goes back to following your favorites. At least one league stays on.

With no favorites, or only golfers, it follows every league, as a new panel does, with men's and women's college basketball from the Top 25 games, so tapping Live games on a new panel keeps what it was showing. No league shows as a chip then. Tapping one under **More leagues** follows only that league; tap more to add them. College basketball you pick by hand is every Division I game, not only the Top 25. **Back to automatic** goes back to a new panel's leagues until you add a team, and the panel looks for games again right away.

#### F1, golf and UFC in Live games

**F1**, **Golf** and **UFC** are in the same list, under **Racing**, **Golf** and **Fighting**. With one on, the Scoreboard puts that sport's page up by itself, whoever is in it, and goes back to the live games after. It comes up during a race, a sprint or qualifying ([F1](/using/f1/)), a round on the Golf page's tours ([Golf](/using/golf/#the-golf-page)) or a bout ([UFC](/using/ufc/)). UFC shows the bout that's on, from the first prelim to the main event, whatever **Fight cards** is set to.

- With a live game on too, the two take turns, each for **Switch every** (at least 30 seconds). A switch waits up to 15 seconds for a celebration or a film to finish.
- If a favorite of yours wins its game during the sport's turn, the win screen takes the whole screen for its 10 seconds, then the sport comes back. With **Celebrations** on **Off**, the final score shows instead, with no celebration.
- If the game on the board ends in a loss or a tie, the final score has the screen for 10 seconds before the sport comes up.
- With two or more live games on and **Pick the best game** off, only the time a game is on the screen counts toward its **Switch every**, so each still gets its share.

They're apart from the leagues: turning one on or off leaves your leagues as they are, and the panel stays on **Scoreboard**.

### When nothing is live

What the panel shows depends on whether you have favorites:

- **With favorites**, it shows your first favorite's card, as in [How a team's game is shown](#how-a-teams-game-is-shown), with a line like "No live NFL games, showing DAL" at the front of the ticker. It keeps looking, and switches to a live game when one starts. When you switch to Live games, that card comes up at once if the panel read it in the last six hours, while the panel checks what's on; the line joins the ticker once it has checked, and a game that's on takes the board as soon as the panel finds it, usually within a second or two.
- **With no favorites**, it rotates through the games still to come today under **Later today**, each with both logos, the start time and the TV channel, then the latest final scores for every league it follows, under headers like "Yesterday's NHL scores". Games that start after midnight in your time zone come under **Tomorrow**. The days are your own time zone's. For final scores, a day lasts until 4 AM: at 1 AM tonight's games are still today's, and a game that started at 1 AM counts with the evening before. When no game is left today, a "Next" card names the next matchup and its time, like "Next: BOS at NYR Thu 6:00 PM", or "vs" for a game at a neutral site, like a bowl game or a tournament game. A game drops off the Later today list once it starts, or when ESPN lists it as postponed or canceled. After a night with the screen off, or days on another page, the panel looks up what it missed, so a game that ended while you slept is there in the morning.

A ranked college team has its AP rank on the tickers of the Later today and final score cards too, like "#19 ILL" at the end of the line, the same as in a game's own [ticker](/using/ticker/#what-it-shows).

On the final score card of a soccer match won on penalties, the ticker says who won, like "PSG win 4-3 on penalties".

The panel waits for the next kickoff before it checks again, instead of checking every few minutes, and never waits more than 3 hours. It also checks when the day's list of games changes, at 4 AM Eastern (5 AM in summer), so an early match in Europe comes up when it kicks off.

A check that fails, on a slow or dropped connection or because ESPN answered with an error, is tried again within a few minutes instead of waiting for that kickoff. The check for a live game comes first: a day of final scores that won't load is tried again after it, so it never holds up a game that kicked off.

When there has been no game in the last week and none is coming, the board shows a gray clock and the ticker says "No live games right now".

A change to the leagues, or to the favorites they follow, takes effect right away.

## Sync with my TV

Scores showing up before your TV? A streaming service or IPTV often runs 30 seconds or more behind the game, so the panel can give away a touchdown before you see it. **Sync with my TV** holds the game on the board back to match, by up to 90 seconds. It's off until you turn it on.

On the [device page](/using/device-page/), it's under **When they play** on the Teams tab:

1. Watch a live game that's on the panel.
2. Right after any play on your TV, tap **My TV just showed it**. A score, a timeout and halftime count too.
3. The page says which play it matched, and **Scores wait** shows how many seconds your TV is behind. From then on, the two match.

If it matched another play, tap **Wrong play?** and pick yours from the list. The wait counts from your tap, so there's no rush. If yours isn't there, tap **Not here yet**, then tap it when it comes in. That means your TV is ahead of the panel, so there's nothing to hold back and the wait goes to **Off**.

A second or two off? Move **Scores wait** by hand. **Turn off** shows scores as they come again.

[Home Assistant](/using/home-assistant/) has the same **My TV just showed it** button, and the seconds as **TV delay**. A script can do all of it on the [Local API](/using/local-api/#when-games-are-on).

If the panel hasn't read a play in the last 90 seconds, it waits up to 90 seconds for one, and the page lists each play as it comes in. College hockey, volleyball and soccer have no play-by-play, so there it goes by scores and breaks.

**What waits:** everything about the game on the board. The score, the clock, the celebration, the last play, the final, and what Home Assistant and your [game events](/using/game-events/) get all come late together, and the clock keeps moving. In Live games, the panel stays on a game that ended until its final has been up.

**What doesn't:** other games. Other games' scores on the ticker, another favorite's score banner and the cards between games stay live. When the board moves to another game, that game shows right away as it is now, and the delay starts again from its next update.

**Switch every gets longer.** A game's first update is up only after the delay, so each turn lasts **Switch every** plus **Scores wait** (**TV delay** in Home Assistant): with 1 minute and a wait of 60 seconds, a game stays up for 2 minutes and starts to move about halfway through. **Take turns** under **Two teams at once** works the same way. With **Switch every** under 15 seconds, the panel moves on before that first update.

## Remote buttons and modes

Buttons 1 to 4 on a WiZmote remote start on your first four favorites. A favorite's button jumps to that team, and switches the panel from Live games to Favorite teams. You can set each button to another team, a playlist, a league's live games or a page instead. See [WiZmote remote](/using/remote/).
