---
title: "Football: NFL and college"
description: "What the panel shows for an NFL or college football game: the next-game card, the 3D stadium flyover before kickoff, the live board, the scoring splashes, halftime and the final."
sidebar:
  order: 5
---

NFL and college football games share one board. What you see depends on your panel size; this page describes a 128x64 display and notes where a single 64x64 panel differs. See [Panel sizes and layouts](/using/panel-sizes/).

## Before the game

The next-game card shows both team logos, your team on the left, with each team's abbreviation in its own color and the season records under the logos.

A team ESPN has no logo for, like a small-division school on a college schedule, shows its abbreviation in the logo's place, in its team color. So does a team whose logo couldn't be loaded, until it can. A team color too dark to read on the panel, like navy or maroon, uses the team's second color, or white when that is dark too or ESPN has no color for the team.

A college team in the AP Top 25 has its rank in the ticker, in front of its abbreviation, like **#6 IU**. Nothing is drawn over a logo. Before the game the ticker names the ranked teams, like "#8 ORE, #19 ILL", with their records on a single 64x64 panel, where there is no room for records under the logos. At halftime and at the final the rank is in front of each record, like "Final | #8 ORE 21-10 | #19 ILL 7-0". While the clock runs the ticker is on the last play, so the rank isn't shown until halftime. It's also on the tickers of the Later today and final score cards [Live games](/using/modes/#when-nothing-is-live) shows when nothing is live. The rank comes from ESPN with the game, so it changes when the poll does. It is always shown; the **College Top 25** switch on the device page is for the [Top 25 card](/using/top-25/) between games, not for this.

The ticker along the bottom carries:

- the game's name for bowl and playoff games, like "Rose Bowl" or "NFC Wild Card"
- the kickoff day and time in the panel's timezone, like "Sat 3:30 PM" or "Tomorrow 7:15 PM"
- the betting line, the over/under ("O/U") and the TV network, when ESPN has them and **Odds, TV and win chance** is on
- the venue

In the regular season the ticker starts with the week, like "Week 8", where a bowl or playoff game has its name. At an open-air stadium the venue comes with ESPN's forecast for the game, like "76F Cloudy at Hard Rock Stadium". A dome, or a game with no forecast yet, shows just the venue.

A game whose kickoff time isn't set yet, like a college game a couple of weeks out, shows the day and "TBD", like "Sat TBD".

The day changes at midnight in the panel's timezone, so a game that read "Tomorrow 1:30 PM" in the evening reads "Today 1:30 PM" from 12:00 AM.

After the odds, the ticker also shows each team's passing leader for the season with yards and touchdowns, like "Prescott 1,381 yds 9 TD", when ESPN has one. Early in the season, before a team has a passing line, it shows the rushing or receiving leader instead. **Pre-game season leaders** on the device page turns them off.

On a single 64x64 panel, which has no room for the records under the logos, the ticker shows both teams' records after the kickoff time, like "DAL 2-3, GB 3-2".

## 3D stadium flyover

Five minutes before an NFL kickoff, the panel leaves the next-game card and flies a camera over the city at night to the stadium the game is played in. The camera stops over the stadium and stays there until the game starts. The stadium glows in the home team's color (its second color when the first is too dark to light anything, like Dallas navy), cars move along the roads around it, and the line under the picture has the matchup and the minutes and seconds to kickoff, like "NYG @ DAL" and "4:59". When the game starts the scoreboard takes over.

Each stadium's flyover is one small file, about a quarter of a megabyte, that the panel downloads from our server half an hour before kickoff and lets go when the game starts. Nothing is downloaded for a game the panel isn't about to show. The stadium follows the game, so a game moved to another stadium shows that one.

The flyover plays:

- for NFL games, on a panel two modules wide (128x64)
- at stadiums that have a flyover: AT&T Stadium (Arlington), Arrowhead Stadium (Kansas City), U.S. Bank Stadium (Minneapolis) and Lumen Field (Seattle)
- when the game on the board is the one about to kick off. With two favorites kicking off at the same time and taking turns on the board, the first one's stadium shows on its turns and the other game keeps its next-game card

At any other stadium, on any other panel size, or when the file can't be downloaded, the panel shows the next-game card as always, with no message. A game ESPN still lists as not started 15 minutes after its kickoff time gets the card back too.

The flyover waits for a setup walkthrough or a preview from the app to finish, and for the panel's address or Wi-Fi setup screen to go. While it is up, **Try it** and **Celebrate** say no, as they do on another page, and your message and pictures between games wait for the board.

It gets out of the way when the panel has something to tell you. Another favorite scores: the stadium steps aside for the five seconds of the [Score banner](/using/favorites/). Wi-Fi drops: the Wi-Fi screen shows as usual. The panel can't read the scores: the board comes back with its line saying why. A banner you send to the panel shows over the stadium.

**3D stadium flyover** under **Celebrations** on the device page's Display tab turns it off, and no stadium file is downloaded while it is off. **Before kickoff** under it is the flyover described here; it hides while the main switch is off and keeps its setting. Both are on to start.

The streets and building outlines are map data © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors, under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1.0/). The cars are decoration, not live traffic.

## During the game

At kickoff the board switches to the live scoreboard:

- **Scores** in large type in the middle.
- **The game clock and quarter** under them, like "12:34 2nd", or "OT" in overtime. College overtimes after the first read "2OT", "3OT" and so on, and the break after one reads "End 2OT".
- **Down and distance** under the clock, like "3rd & 4". It turns red in the red zone.
- **Possession**: a gold line under the abbreviation of the team with the ball. The abbreviations stay in team colors.
- **Timeout pips** under each logo: three bars per team, lit gold for each timeout left and dim for each one used.
- **The ticker** with the last play, and on a single 64x64 panel the down, distance and where the ball is before it, like "3rd & 4 at FIU 31". Turn either off under **Line at the bottom** on the device page's Display tab. See [The ticker](/using/ticker/).

On a 128-wide board the records under the logos step aside while the clock runs, so the clock row reads on its own, and come back at the end of each quarter, at halftime and at the final. The timeout pips stay. **Team records** on the device page's Display tab keeps them up all game or off until the final; see [Team records](/using/device-page-display/#team-records).

On a 128-wide board the down and distance row becomes a **field strip**: a picture of the field across the board with your end zone on the left under your logo and the other team's on the right, each in plain team color. A white marker shows where the ball is, with a tip pointing the way the offense is going, and a gold line marks the line to gain. In the red zone the whole last 20 yards glow red, from the 20 to the goal line, with the ball and the line to gain drawn on top, so it stands out even at the 1, and the marker turns red. The timeout pips stay under each team's logo, as with the strip off.

Most of the time the row shows the down and distance. When the win chance is news, it takes turns with the **win chance** in words: when the game first comes up, after a touchdown, field goal or turnover, and when ESPN's number moves 10 points or more since it last showed (no more than once every 3 minutes for a move). Then it's the down and distance for about 8 seconds and the team ESPN favors for about 4, for about 25 seconds in all, like "ND 84% to win", in white like the down and distance, shortened to "ND 84% win" or "ND 84%" when there isn't room. On the strip the text never runs into the ball or the gold line: it sits in the open part of the strip, between an end zone and the nearest marker, on whichever side has more room, and when even "ND 84%" doesn't fit there, the down and distance stays up instead (squeezed to "2nd&17" or "2&17" if it has to). A new down shows right away.

Both are on to start. **Field strip** and **Win chance** under **Field and win chance** on the device page's Display tab turn them off; with the strip off, the row shows the down and distance in words. A single 64x64 panel has no room for either during play, but **Win chance** still turns its [halftime and final chart](#halftime-and-the-final) on or off.

After a touchdown or field goal, the ticker adds how the drive went next to the scoring play, like "Drive: 4 plays, 58 yards, 1:36". It follows **Last play**. When ESPN has a win chance for the game, the ticker ends with the side it favors, like "KC 72% to win", until the final. It follows **Odds, TV and win chance**. On a 128-wide board the ticker leaves the win chance out while **Win chance** is on, so it isn't said twice; with it off, or on a single 64x64 panel, the ticker keeps it. The ticker on a 128-wide board also leaves out the down and distance, since the strip shows it (or the row under the clock with **Field strip** off), and goes straight to the last play.

On a single 64x64 panel, the logos sit side by side with the scores under them. During play the clock takes the abbreviations' place and the gold possession line goes under the score. There is no room for records, timeout pips or the down and distance row, so down and distance is only in the ticker. A ranked college team's rank is in the ticker, as on a wider board.

## What did I miss?

Turn the panel on in the fourth quarter and it can catch you up. On the Display tab, open **What did I miss?** and turn on **Play the scores you missed**. It's off to start.

The live score comes up first. A few seconds later a marker runs along the whole game, from kickoff to now, and stops at each score with the clock, the points and who scored, like "Nowakowski 1 yd run". Your team's scores stand above the line and the other team's hang below it, so at the end you also see how the game went. Then the board is back.

- It plays when the panel is turned on, or when the Scoreboard comes back after 5 minutes or more on another page. A game that takes the board more than 2 minutes after that doesn't get one, so switching to another team's game while you watch plays nothing.
- If you had already seen part of the game, it plays only the scores since then. After a restart the panel doesn't remember, so it plays the whole game.
- A game with seven scores takes about 15 seconds. With more than eight, the early ones go by quickly and the last eight stop. It has room for the last 24.
- A new score ends it at once, so it never covers a touchdown.
- It takes one read from ESPN. If ESPN is slow or doesn't have the scores, there is no replay and the board stays as it is.
- It needs one game on the screen, so it doesn't play while more than one is up under **How many games**, or when games take turns faster than every 30 seconds.
- With [Sync with my TV](/using/modes/#sync-with-my-tv) on, it stops at the score on the board, so it's never ahead of the board.
- NFL and college football only.

## Scoring splashes

When the score changes, the panel fills the screen with a splash in the scoring team's color. Your team's splashes say:

| Score | Splash |
| --- | --- |
| Touchdown (6 to 8 points at once) | TOUCHDOWN |
| Field goal | FIELD GOAL |
| Extra point | EXTRA POINT |
| Two points (a conversion or a safety) | 2-POINT |
| Any other score | SCORE |

The other side's scores show in their color with their abbreviation in front, like "PHI TOUCHDOWN", unless you turn off **Opponent scores too** under **Celebrations** on the device page's Display tab. When two of your favorites play each other in Favorite teams, both teams' show either way.

With **Celebrations** on **Full**, your touchdown gets 5 seconds of fireworks in your team's colors over a gold goalpost, with the ball sailing through the uprights. A field goal, an extra point or a two-point score sweeps a bar of light across the board twice, for 3 seconds. The win holds for 10 seconds: your abbreviation and "WINS", the final score under it, and confetti falling in your colors. The other side's scores are a dim 2-second flash. When your team wins the College Football Playoff title game or the Super Bowl, it says "CHAMPIONS!" instead of "WINS", and a [Champions card](/using/playlists/#the-champions-card) shows between games for two days. **Subtle** keeps every score and the win to a quick flash in the team's color, 2.5 seconds for your team's; **Off** shows no splash at all.

The panel compares each score with the one before, about every 10 seconds, so a touchdown and the extra point that land in the same update show as one TOUCHDOWN.

## Big plays

With **Celebrations** on **Full** and **Big plays** on, your defense's big plays get their own pixel-art scene in your team's colors, even though nothing scored:

- **Interception**: the pass sails in, your defender leaps and picks it off, then runs it back as "PICKED OFF!" drops in. 5 seconds.
- **Pick six**: the same catch and return, then the end zone: he spikes the ball under the goalposts, sparks go up and "PICK SIX!" drops in. It plays in place of the touchdown's fireworks. 6 seconds.
- **Fumble**: the ball bounces loose end over end, your defender dives on it and comes up holding it high. "FUMBLE!" 4 seconds.
- **Sack**: the quarterback sets to throw and your defender buries him. The board jolts and "SACK!" slams in. 2 seconds, the shortest, since a team gets two or three a game.

A fumble counts only when your defense comes up with the ball, and a sack only on the other team's quarterback. Each play celebrates once, even when ESPN rewrites it a few times afterward (adding "Touchback" or an injury update). A two-panel board gets the wide scene; a single panel gets a tighter one drawn for 64 pixels.

The other side's big plays show nothing, with two exceptions that show both teams' plays, each in its own colors: two of your favorites playing each other in Favorite teams, and Live games with **Opponent scores too** on, unless **Favorites take over** has put your team's game up. **Subtle** and **Off** show no big plays (a pick six still gets its touchdown flash on **Subtle**), and turning **Big plays** off keeps every score and win and drops only these.

## Halftime and the final

At halftime the clock row says "Halftime" and the ticker shows both teams' records.

At the final the ticker says "Final" with the records. In Favorite teams the final stays up for the **Stays after the final** time (see [Favorite teams](/using/favorites/#when-a-game-is-on)). In Live games, when nothing is live and the panel shows your first favorite, the final stays up for half an hour, then the panel looks up the team's next game.

A postponed, canceled or suspended game shows ESPN's word for it instead of "Final", and gets no victory splash.

At halftime and the final the board takes turns, 10 seconds each, with the line score: each team's points by quarter and the total, with one OT column after overtime. On a 64x64 panel it's by half, the teams side by side under their abbreviations.

A **Game leaders** card joins the turns: each team's logo and abbreviation with its passing, rushing and receiving leaders, like "Prescott 212 yds 3 TD". It shows once at halftime and takes its turn at the final. On a 64x64 panel it's the passing leader only, under each abbreviation, shortened to fit, like "Pres 212 yds". Turn it off under **What takes turns** on the [device page](/using/device-page-display/#what-takes-turns)'s Display tab.

A **Win chance** card takes a turn too: the whole game as one line, ESPN's chance of your team winning from the kickoff to now. The line runs above the middle while your team is favored and below it while the other side is, shaded in that team's color, with a dotted line at each quarter and both abbreviations and scores across the top in their colors, like "GB 27" and "CHI 31". A comeback is easy to spot: the line climbs from the bottom edge to the top. The card shows on a 64x64 panel too.

The line starts where the panel came to the game, so a panel that joined the game late has a shorter line, and one that saw only a few plays of it skips the card. If the panel missed part of the game (Wi-Fi down, or another game on the board), the chart is empty there: a stretch of more than two minutes on the game clock leaves a gap in the line. At the final the line runs to the right edge only if the panel saw the end of the game. If it missed the last part or a whole overtime, the line stops where it last saw the game. An NFL overtime can end on any score, so once the panel has seen one start, the line runs to the edge.

**Win chance** under **Field and win chance** on the device page's Display tab turns it off.

With **Last play** on, the ticker at halftime and the final also runs the scoring plays the panel saw, like "Q1 7:12 Lamb 12 yd pass, DAL 7-0", and at the final ESPN's headline for the game when it has one. A score the panel didn't see as it happened, because it started or switched to the game later, isn't in the list; the line score still counts it. From the third overtime on, where college teams take turns with one two-point play each, each good one reads like "3OT ND 2-pt play, ND 36-34".
