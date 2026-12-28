---
title: "The device page"
description: "The web page your panel serves: its live picture, which you can tap to change what it shows, your teams, every setting, a search for settings, and firmware updates."
sidebar:
  order: 2
---

Every panel serves its own web page. The quickest way in is the QR code: hold the button on top of the scoreboard for about 1.5 seconds and point your phone's camera at the code the panel shows. Right after setup on the hotspot page, the panel shows that code by itself. You can also type the panel's address in a browser on any phone or computer on the same Wi-Fi: its `gameday-xxxxxx.local` name (your panel's six characters, like `gameday-2f6a70.local`), or its IP address if your phone won't open `.local` names. The same button hold shows both under the code. See [Wi-Fi](/using/wifi/) for more on the address.

The page is plain HTML built into the firmware, so there is nothing to install and no account. It needs iOS 14.5 or iPadOS 14.5 on an iPhone or iPad, Safari 14.1 on a Mac, or a version of Chrome, Edge or Firefox from the end of 2020 or later. On an older one, parts of the page are off the screen, and on one like an iPad that stops at iOS 12 it stays blank or on **connecting**: open it on a newer phone, tablet or computer. It works with no internet connection except for what your browser reaches itself: the team logos, the **On now** list and the golfer search from ESPN, a new release's full notes from GitHub, and [Report a problem](#report-a-problem) and [Suggest an idea](#suggest-an-idea), which go to Game Day. The Game Day app shows the same settings, so a change in one shows up in the other.

A change is saved on the panel the moment you make it, from the page, the app, Home Assistant or the remote, so you can unplug the panel right after and it comes back with the change.

A website open in the same browser can't use the page or change your panel: the panel refuses requests from websites.

Everything on the page is a web request to the panel, so a script or a command on your computer can make the same changes. See [Local API](/using/local-api/).

If a change doesn't get through, the page says **Device did not respond** and the switch, dropdown, number, slider, time or day goes back to what the panel has. A panel that takes a change and doesn't answer within 8 seconds, as one losing power does, counts the same, and the changes you made after it go on to the panel instead of waiting behind it. A picture has longer, from half a minute for a small one to just under three minutes for the biggest. When a picture or a new network gets no answer, the page says to check the list before you try again, since the panel may have it. **Show a message**, **Show on panel** for the FCC information and **Send a test event** say it happened only once the panel has answered. A team, golfer or fighter you tapped stays as it was too, and the page says **Added** or **Following** only once the panel has the change. A tap on a favorite, a playlist, an effect playlist or a league in Live games reads the panel's list before it saves. If that read fails, the page says **Couldn't read the panel's list, so nothing was saved. Try again.** instead, and goes back to the list it had. A message, list address or webhook address you typed stays in its box, so press **Save** again. So does a weather town or an ADS-B receiver address, and both also stay while you change other settings before pressing **Look up** or **Save**.

Text you've typed in one of those boxes and not saved also stays when somebody saves something else there from another phone. The **Nickname** and the countdown's **Name** work the same way, and have no button: press Enter to save again. Once you save it, the box shows what the panel has again. A box you empty stays empty until you save it, except the town box under **Choose what to show**, which fills in the panel's town again. To drop what you typed and see what the panel has, reload the page.

The page reads the panel's settings as it opens, usually in well under a second, and on slow Wi-Fi in a few seconds. Until then **Add a favorite** and **New playlist** are dimmed, and a change to most other settings isn't sent: the page says **Still reading the panel's settings. Try again in a moment.** **Brightness**, **Choose what to show** and the bottom line's **Speed** go straight to the panel, so they aren't held back.

## Getting around

The page has four tabs, the same as the Game Day app: **Home**, **Teams**, **Display** and **Device**. A Waveshare board with a storage area has a fifth, **Pictures**, between **Teams** and **Display**: your [picture library](/using/pictures/#the-picture-library). On a phone the tabs sit in a bar at the bottom of the screen; on a computer they're under the panel's name at the top.

**Home** is what you use every day. **Teams**, **Display** and **Device** are each a short list, and every line in the list says what it's set to now, like **Night schedule: 11 PM to 7 AM, dim**. Tap a line to open its page. On a phone, the link at the top of that page takes you back. On a computer the list stays on the left, with the open page beside it.

A line shows only when your panel can use it. A single 64x64 panel has no **Games at once**, for example, and **Remote** takes the place of **Add a remote** once you've paired one.

The open tab and page are kept in the address, so a reload stays where you were, and your browser's Back button works.

### Find a setting

The magnifying glass at the top opens **Find a setting**. Type what you want to change in your own words, like "dark", "confetti" or "ticker". The list under the box shows each setting that fits, where it is and what it's set to. Tap one to go right to it. The older names of settings work too. Type a team that isn't one of your favorites and the first line offers to add it.

### The header

The top of the page shows the panel's name, or its nickname if you gave it one. It shrinks into a slim bar as you scroll down. A red **Not answering** pill shows next to it only while the page can't reach the panel.

With another Game Day panel on your network, a button at the right end of the header says how many there are, like **4 panels**. It opens [Your panels](#your-panels). With just one panel there's no button.

### Your panels

The list has a card for every Game Day panel on your network, this one first with **You're here** beside its name:

- **A picture** of what its screen shows right now, a new one every few seconds. It says **Screen off** while the panel is off, and **Playing an effect** on Effects, which can't be copied.
- **Its name**, the nickname if you gave it one, or **Game Day** and its six characters if you didn't, with what it's showing under it: the game and score, the weather, the clock.
- **Its addresses**, the IP address and the `gameday-xxxxxx.local` name. Tap one to copy it.
- **Its size and firmware version**, or **Update ready** when a newer one is out.
- **A power button**, the same as **Panel on** on that panel's own page.

The **Link scoreboards** switch under the list has them all [split the live games and celebrate together](/using/team-up/), or each work alone again.

A neighbor's panel on the same Wi-Fi shows up here too. Switch it off when Home asks to link them, and the list says **Not yours** on its card: the **Link scoreboards** switch, **Turn all off** and the count leave it alone. **It's mine** on the card brings it back in. Each browser remembers this for each panel's page, and a card you tap takes it along to that panel's page.

Tap a card to open that panel's page, on the tab you were on. **Turn all off** at the top turns every panel off at once, and **Turn all on** turns them back on.

A panel that stops answering stays at the end of the list, with **Not answering** and when it was last seen, so you can tell an unplugged one from a missing one. **Remove** takes it off the list; it comes back by itself if it answers again.

The panels find each other, and the page puts together what each one has found with the ones your browser has seen before. A new panel shows up within a few seconds of joining your Wi-Fi. If one is missing:

- Its firmware may be older than this list. Open its own page once and update it.
- Your Wi-Fi may not let devices look for each other, as some routers and access points don't. **Search the whole network** at the bottom of the list asks every address on the panel's network, about 250 of them, and takes around 15 seconds. The browser remembers what it finds.
- It may be on another network, like a separate [IoT network](/using/wifi/#iot-network-iot-vlan-or-iot-subnet). The search looks only at the network this panel is on.

Only pages on your home network can read the list or use its buttons; a website can't.

## Home

### The live picture

Home opens with a live picture of the panel's screen, drawn as LED dots: the game, the clock, the planes on Flights, the sky on Weather. The line under it says **Live from your panel**. The picture is new about every 2 seconds on the Scoreboard and about twice a second on every other screen. The page asks for it only while Home is open in front of you, and the panel stops sending once nobody has looked for 30 seconds. The dots shrink to fit, so a 256x64 screen shows whole on a phone.

**Tap a part of the picture to change it.** Tap a team to pick your teams, the clock or the field to change what's drawn there, or the bottom line to choose what scrolls. The same parts are buttons under the picture. Back brings you home again.

| On the panel now | Tap | It opens |
| --- | --- | --- |
| One live game | A team | **Your teams**, or **Leagues** while you follow Live games |
| | The score | **Games at once** |
| | The clock or the field | **Clock and field**, which is [Field and win chance](#field-and-win-chance) |
| | The bottom line | **Line at the bottom** |
| Two or four games at once | The games | **Games at once** |
| | The bottom line | **Line at the bottom** |
| The next game, a final, or what's between games | The picture | **What takes turns** |
| | The bottom line | **Line at the bottom** |
| F1, Golf or UFC | Anywhere | That sport's page |
| Clock | Anywhere | **Clock**, with its [looks](#the-other-screens). **Time zone** is a button under the picture |
| Weather, Flights, Effects or Smart board | Anywhere | That screen's settings |
| A message you put up from this page | Anywhere | **Show a message** |
| A picture you put up from this page | Anywhere | **Pictures** |
| A game you're keeping score of | Anywhere | The scorekeeper |
| Nothing, the screen is off | Anywhere | **Night schedule** |

With several games, the next game or a final up, **Your teams** is a button under the picture only. If your panel can't use a part, as with **Games at once** on a single 64x64 panel, its button isn't there and that spot opens your teams.

The picture isn't always live:

- **Not live: waiting for your panel** means the panel has missed two reads in a row, so you're looking at the last picture. If it stays gone, the picture dims and says **Panel not answering since** and a time, until it answers again.
- **On your panel now, with an old score** means the picture is live but the panel hasn't been able to read ESPN three times in a row, or it's on a Wi-Fi that wants you to sign in on a web page.
- **The panel's screen is off** shows while **Panel on** is off or the night schedule has the screen dark.
- Effects can't be copied, so the page names the one that's playing, like **Playing the Matrix effect**, and the next one as soon as an effect playlist moves on.

Until the first picture arrives, the page draws the score itself: both logos, the score, the clock and the bottom line, with **UPCOMING**, **LIVE**, **FINAL** or **NO GAME** above it. The last play is in the bottom line, or under it with **Last play** off. A panel on older firmware that can't send its picture keeps that drawn score, and on other screens the page names what's up, like **Showing flights**. When the score may be old, its corner says why: **Waiting on ESPN** or **Can't get online**. With no game it says why, like **No live games right now** or **Waiting on ESPN**, in the panel's own words, and what to do under it. See [Panel messages](/help/panel-messages/).

### Under the picture

- **Panel on** turns the panel's lights on or off.
- **Brightness** is shown as a percent.
- **Refresh** reads your teams from ESPN again right away. Use it when the score looks wrong, for example after a game moved. Home Assistant calls it **Refresh scores**, and so does the Game Day app until its next update.

:::note[Coming in the next app update]
On Android, the app calls it **Refresh** too. Home Assistant keeps **Refresh scores**.
:::

A line by the picture says **Running warm** or **Power dipped** while the panel shows that mark in its corner, with one sentence on what to do and no button. The panel stays at your brightness for both, so there is nothing to clear. See [Heat and power protection](/using/brightness-and-clock/#heat-and-power-protection).

During the [night schedule](/using/brightness-and-clock/#night-schedule)'s hours, a line says **Night mode until** and the time it ends, with what the panel is doing now: dimmed, off, or at normal brightness for a live game, race, round or bout. With the screen off, the line under **Panel on** says **Screen off for the night, until** that time. **Turn on for tonight** turns night mode off until the next start time, and the line then says **Night mode off until** that time, with **Back to night mode** to go back to the schedule.

When something is wrong, a line above the picture says what, like **Can't get online** or **Waiting on ESPN**, the same words the panel shows, and what to do. **Your internet is fine** shows only once the panel has checked that it is. **Check the connection** opens [Is everything working?](#is-everything-working).

### Choose what to show

**Choose what to show** says what is on the panel now and lists everything you want it to show, in order: screens (**Scoreboard**, **Clock**, **Weather**, **Flights**, **Effects** and **Smart board**) and your own pictures. **+ Add** puts another one in the list, and the panel goes round them, each up for the time under its name. Tap one's picture to keep just that one up, and the play button to go on. With one thing in the list, it stays up. See [Your own rotation](/using/rotation/).

The screens' pictures are examples, so the clock, the scores and the rows on your panel are your own. **Choose what to show** in the Game Day app and **Select Page** in Home Assistant put one screen up. See [Brightness and the clock](/using/brightness-and-clock/).

While any screen but the Scoreboard stays up, a line under the list opens that screen's settings, like **Weather settings**. They're on the Display tab too, whatever the panel shows.

**Weather** and **Flights** need your town. With no town, a box asks **Where's the panel?**: type a ZIP code or a town and tap **Show weather** (or **Show planes**). A town the panel found by itself asks **Is this your town?** with **Yes** and **Change**. Once it's set, the town shows with a **Change** button. See [Weather](/using/weather/#set-your-town). A line under the picture says what the screen is doing, like **Weather · Coppell, Texas · 71°F and cloudy · updated 1 min ago** or **Flights · 8 planes nearby, from adsb.lol, read 20 s ago**.

**When your team plays** says whether a game takes over from Weather, Flights or your list, and opens the page where you change it. While a game has taken over from Weather or Flights, **Back to Weather now** (or Flights) goes back early. From your list, tap a picture in it instead.

**F1**, **Golf** and **UFC** aren't under **Choose what to show**: they're sports you follow, set up on the Teams tab, and the Scoreboard puts them up while they're on. See [F1](/using/f1/), [Golf](/using/golf/#the-golf-page) and [UFC](/using/ufc/).

### Do something now

Four buttons for right now. None of them changes a setting.

#### Keep score

Turns the panel into the scoreboard for a game of your own, like cornhole or ping-pong. It opens the scorekeeper, which fills the phone until you're done: pick the game, name the two sides and tap **Start the game**, then tap a side when it scores. While a game is on, **Keeping score** at the top of Home shows the score, with **Back to the game**. See [Keep score](/using/keep-score/).

#### Show a message

Puts your words over whatever the panel shows, like a banner, for **Seconds on screen** (10 to start). **Show** puts it up and **Take down** takes it down early. See [Your own messages](/using/messages/#show-a-message-now).

#### Show a picture

On a panel with a [picture library](/using/pictures/#the-picture-library), opens the Pictures tab, where **Show now** puts a photo or GIF on the panel. On any other panel the button is **Add a picture**, and opens **Pictures** on the Display tab, where a picture you add takes a turn between games.

#### Celebrate

Plays a score celebration on the panel right away, the same one as **Try it** under [Celebrations](#celebrations).

### The Scoreboard follows

Two choices pick what the panel follows: **Favorite teams** (only the teams you pick) and **Live games** (games on right now, in leagues you pick). See [Show: Favorite teams, Live games](/using/modes/).

The line under them says why the panel shows what it shows, like **None of your teams are playing. Showing their next games.** or **Dallas Cowboys are on**. With no favorites it offers **Add a team**. With [playlists](/using/favorites/#playlists), **Playing** picks the one the panel plays, and it has a row for each sport in your favorites (see [A row for each sport](/using/favorites/#a-row-for-each-sport)). With a playlist that holds [sports](/using/favorites/#sports-in-a-playlist) playing, the line names it and its sports, like **Playing your Sunday playlist: live NFL games, and its teams while they play**.

Under that, **Your teams** (or **Leagues** in Live games) and **Games at once** show what they're set to and open their pages.

While the panel shows another screen, all of this folds into one line, like **Your teams and Live games wait down here while Weather is up.** **Back to scores** puts the Scoreboard back on the panel.

### Up next

In Favorite teams, the **Up next** list has one row per favorite: the live score, the final, or the next kickoff and channel. The row the panel is showing now is highlighted. **No game scheduled** means ESPN lists no game for that team, and **Not checked yet** means the panel hasn't read that team from ESPN yet.

## Teams

### Your teams

- **Favorites**: up to 16 teams in priority order. Move a team up or down, or remove it. **Add a favorite** opens the [team chooser](#choosing-teams). While a WiZmote is paired, a team that a remote button shows says so, like **remote button 1**: the first four favorites are buttons 1 to 4 unless you set a button to something else under **Remote**. See [Favorite teams](/using/favorites/).
- **Add a team** opens the team chooser right from the list.
- **Playlists** groups your favorites into named playlists you can switch between, like Sunday football. **New playlist** makes one, and **Playing** on Home picks the one the panel plays. See [Playlists](/using/favorites/#playlists).

### Choosing teams

**Add a team**, and **Add a favorite** on the Favorites page, open the team chooser. With no team picked yet, it's a list of sports, each with its leagues in small text:

| Sport | Leagues |
| --- | --- |
| **Football** | NFL, College football |
| **Basketball** | NBA, WNBA, Men's college basketball, Women's college basketball |
| **Baseball** | MLB |
| **Hockey** | NHL, Men's college hockey |
| **Soccer** | MLS, Premier League, NWSL |
| **Volleyball** | Women's college volleyball |
| **Golf** | PGA Tour, LPGA, DP World Tour |

Tap a sport to open its leagues, and a league for its teams. Once you have teams, the chooser has tabs instead: **On now**, one for each league your favorites are in, and **More leagues**, which opens the same list of sports. A league you open from there gets a tab until you close the chooser, and keeps it once you pick a team in it.

The search box looks through every league at once, wherever you are in the chooser, and periods, accents, apostrophes and hyphens don't matter: `st louis` finds the St. Louis teams and `hawaii` finds Hawai'i. In a golf tour it looks golfers up by name instead (see [Golf](/using/golf/#follow-a-golfer)). A golfer you add is listed by the name the panel keeps for them, so every phone or computer shows the same name. The chooser stays open so you can add several: a tap adds a team to the end of your list, a tap on a checked team takes it out, and **Done** closes it.

The first tab, **On now**, lists today's games in the leagues you follow, your favorites' and the ones on in Live games, under **Live now**, **Later today**, **Final** and **Postponed or canceled**. **Show every league** at the top adds the rest, until you open the chooser again. Tap a side to add that team. Once you have teams, the chooser opens on **On now** when a game is live in one of those leagues, and on your first favorite's league otherwise.

Each league tab starts with that league's games today, under the same headings, and lists all of its teams under a **Teams** heading after them. Tap a side to add that team. **Final** and **Postponed or canceled** start folded, with a count; tap the heading to open one. A league with no games today shows just its teams.

On **On now**, a search lists the games there that match, then the other teams that match under a **Teams** heading, with their league, so a team that isn't playing today still turns up.

The chooser is for favorites only.

### When they play

**Before and after a game** is when a favorite's game takes the panel, and for how long:

| Setting | What it does |
| --- | --- |
| **Game comes up before the start** | How many minutes before kickoff a favorite's game takes the panel, 5 to 120. Starts at 15. The panel has to be on already; **Turn the panel on for games** under it opens the setting that turns it on. |
| **Stays after the final** | How long a favorite's final stays up before the panel moves on, 30 seconds to 60 minutes. Starts at 30 seconds. A time set from the app or a backup that the list doesn't offer, like 4 minutes, shows as its own choice. |
| **Only today's games** | Between games, skips favorites that aren't playing today. |
| **Games take over** | Brings the game up over Weather, Flights or [your list](/using/rotation/#when-your-team-plays), then goes back. See [Weather](/using/weather/). |

**Two teams at once** is for when two favorites play at the same time:

| Setting | What it does |
| --- | --- |
| **The panel should** | **Stay with the higher team** in your list, or **Take turns** between them every **Switch every**, from 5 seconds to 30 minutes. |
| **Jump to the action** | Off to start. Moves the panel to another favorite's game at its big moment, then back. See [When a game is on](/using/favorites/#when-a-game-is-on). |
| **Score banner** | On to start. Shows another favorite's score along the bottom for five seconds. |

**Sync with my TV** is for a stream that runs behind the scores. Tap **My TV just showed it** right after a play on your TV, or set **Scores wait** yourself, up to 90 seconds. See [Sync with my TV](/using/modes/#sync-with-my-tv).

### Other games

**Live games** is what the panel shows while Home is set to **Live games**:

| Setting | What it does |
| --- | --- |
| **Leagues** | The leagues Live games chooses from show as chips: tap one to turn it off. **More leagues** under them lists every league by sport, to turn on or off. Until you pick, Live games follows the leagues of your favorites; **Back to automatic** goes back to that. **F1**, **Golf** and **UFC**, in the same list, put their page up while they're on. See [Choosing the leagues](/using/modes/#choosing-the-leagues). |
| **Pick the best game** | Off to start. Off, the panel picks a random live game and moves to another every **Switch every**; on, it follows the closest game with the least time left and never leaves it mid-play, moving only at a break. See [Live games](/using/modes/#live-games). |
| **Switch every** | Moves to another game in progress after this long: 5, 10, 15, 30 or 45 seconds, or 1 to 30 minutes. A new panel starts at 1 minute. |
| **Favorites take over** | Off to start. On, a game one of your favorites is playing gets the panel until it ends, and **Two teams at once** picks between two of them. See [Favorites take over](/using/modes/#favorites-take-over). |

The sports with a page of their own:

- **F1**: a switch for each scene on the F1 page (**Track map**, **Gap ribbon**, **Battle cam**, **Your driver**), **Moments**, and **Follow** for the driver Your driver shows, with a line saying what it's reading. On a 256x64 or 128x128 screen, **Look** takes the place of the scene switches: **Take turns**, **Big track** or **Timing tower**, during races and sprints. See [F1](/using/f1/#on-a-256x64-or-128x128-screen).
- **Golf**: a switch for each scene on the Golf page, **Leaderboard**, **Your golfer**, **Course map** and **Hole cam**, then **Moments** for the short films. See [Golf](/using/golf/#the-golf-page).
- **UFC**: **Fight cards** for how much of each card the UFC page shows (**Main event**, **Main card**, **Whole card** or **Off**), and **Fighters** to follow by name, with a line saying what the page is doing. See [UFC](/using/ufc/#what-you-follow).

### Link scoreboards

For two or more panels on the same Wi-Fi, off to start. **Together, they** picks how: **Split the games** keeps any two from showing the same live game, **Same games** lets each pick alone, and either choice has them celebrate together. While it's on, the page lists the other panels and the game each is showing, and **Link word** keeps a neighbor's panels out. See [Link scoreboards](/using/team-up/).

## Display

### Before a game

**Turn on for the game** is off to start. It turns a panel you switched off back on before a game of your team or a favorite, and for a race, a golf round or a bout you follow. **Turns on** sets how early, 5 minutes to 2 hours before (15 to start). See [Turn on for the game](/using/brightness-and-clock/#turn-on-for-the-game).

### During a game

#### Games at once

**How many games** puts **Two games** or **Four games** on the panel together while more than one is on, your favorites first. **One game** to start. With more than one, **Look** picks how they are drawn: **Hot seat**, **Color wall** or **Every field**. Not on a single 64x64 panel. See [Two or four games at once](/using/games-on-screen/).

#### Line at the bottom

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

#### Field and win chance

A picture of the game in the row under the clock, on a 128-wide board. A single 64x64 panel has no room for that row, but **Win chance** still turns its halftime and final chart on or off there. Both start on. The line isn't in the list when the panel only follows sports with nothing to turn off here (hockey, baseball, soccer, volleyball).

| Setting | What it does |
| --- | --- |
| **Field strip** | Football: the field across the row, with the ball, the line to gain and the direction of play. See [Football](/using/football/#during-the-game). |
| **Win chance** | Football and basketball: the row under the clock takes turns with the team ESPN favors in words, like "ND 84% to win", when the game comes up, after a touchdown, field goal or turnover, and when the number moves 10 points or more (basketball: when it comes up and on a move). At halftime and the final it also turns on or off the [win chance card](/using/football/#halftime-and-the-final), the whole game drawn as one line, on every panel size. |

#### What did I miss?

**Play the scores you missed** is off to start. With it on, a panel turned on in the middle of a football game shows the live score, then plays the scores you missed and goes back to the game. See [What did I miss?](/using/football/#what-did-i-miss).

#### Team records

Each team's record sits under its logo on a 128-wide board before and after every game (a single 64x64 panel has no room for them). During a game it shares the row with the clock, so a long record like hockey's "16-11-3" sits right against "12:30 3rd". **During games** picks what happens then:

| Choice | During the game |
| --- | --- |
| **At breaks** (the default) | Off while the clock runs, back when it stops between periods: the end of a quarter or period, halftime, a hockey intermission, between half innings in baseball and between sets in volleyball. |
| **Always** | Up the whole game, beside the clock. A college hockey record of eight characters, like "10-10-10", still steps aside while the clock runs, since the two would overlap. |
| **Never** | Off from the start until the final. |

Football's timeout pips and soccer's red card marks stay under the logos either way.

#### Celebrations

The panel fills the screen with a splash when someone scores, in the scoring team's color. On a white or pale team color the words are dark so they stay readable. Your team's always show. **Opponent scores too** turns the other side's on or off in football, baseball, hockey, soccer and volleyball, where a set won is the score that splashes. Basketball celebrates the win and, on **Full**, your team's threes, dunks and alley-oops. The other side's show only in Live games, with the switch on.

A **Celebrations** choice sets how big the show is:

- **Full** (the default): fireworks over goalposts for a touchdown, a light sweep for a field goal, a run or a volleyball set, the ball arcing out of the park for a home run, a rippling net for a soccer goal, the spinning red goal lamp for a hockey goal, a three dropping through the hoop in basketball, and when your team wins, a victory screen with the final score under its name and confetti in its colors for 10 seconds.
- **Subtle**: a quick flash in the team's color with white words, for every score and the win.
- **Off**: no full-screen splash at all. The scores on the board still change, and Home Assistant still gets its events.

**Big plays**, on by default, gives some plays a pixel-art scene of their own on **Full**: a basketball dunk or alley-oop (see [Basketball](/using/basketball/)), a hockey hat trick (see [Hockey](/using/hockey/#big-plays)), a baseball grand slam or walk-off (see [Baseball](/using/baseball/#big-plays)), a soccer brace, hat trick, penalty or late go-ahead goal (see [Soccer](/using/soccer/)), and your football defense's interceptions, pick sixes, fumble recoveries and sacks (see [Football](/using/football/#big-plays)). Off, every score and the win keep their show; only the big plays go.

The other side's scores stay quiet in every setting: a dim flash with white words, over in 2 seconds, and only with **Opponent scores too** on. In the Live games mode nobody is "the other side": the first team's scores always get the full show in its colors, and with **Opponent scores too** on the second team's do too. When two of your favorites play each other in Favorite teams, neither is the other side: both get the full show.

Each score and each win celebrates once. When ESPN drops a score for a moment and brings it back, the board's number follows but the show doesn't play again. A score that stays off for a minute and a half, like a touchdown overturned on review, is gone for good, and the next one celebrates as usual.

**Try it** plays a score celebration on the panel right away, so you can see your pick before a game: your first favorite's, in its sport and colors (a touchdown for a football team, a goal for hockey or soccer, a home run, a three, a set), as **Full** or **Subtle** shows it. With no favorite, the panel plays **GAME DAY!** over confetti in gold. A favorite added a moment ago can show in gold too until the panel has read its colors. The board comes back when it ends. The panel says no, with the reason on the page, while **Celebrations** is **Off**, while its screen is off or dark for the night, while a game is live on the board, and while something other than the board is up: another page such as the Clock or Effects, a golf round, race or fight, or **Two games** or **Four games** at once.

### Between games

#### After the final

**The panel should** picks what the panel does once a final has been up a while: **Stay on the scoreboard** (to start), **Turn off**, **Show the clock**, **Show the Smart board**, **Show effects**, **Show flights** or **Show the weather**, until your next game is close. See [After the final](/using/brightness-and-clock/#after-the-final).

**Holiday effects** is on to start, and only shown with **Show effects**. On July 4, Halloween and December 24 to 26, the effect between games is the holiday's. See [Holiday effects](/using/effects/#holiday-effects).

#### What takes turns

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
| **Game leaders** | Each team's top players at halftime and the final: passing, rushing and receiving in football, points and rebounds in basketball, goals and assists in hockey, the starting pitcher and top hitter in baseball. The card takes a turn with the board and the line score, 10 seconds each: once at halftime, and at the final for as long as the final is up. The panel reads the box score once at halftime and once at the final, never during play. In [Live games](/using/modes/#live-games) with **Switch every** at 15 seconds or less, the card doesn't show while another game is on: there's no time for the read and its turn before the panel moves to it. |
| **College Top 25** | The AP poll between games while you follow a college football or men's college basketball team. See [College Top 25](/using/top-25/). |
| **Schedule** | A favorite's next three games, for teams in every league but MLB. See [Schedule and season recap](/using/schedule/). |
| **Season recap** | A favorite's record and playoff result between seasons, for teams in every league but MLB. |
| **News headlines** | ESPN headlines for your teams or leagues. See [News headlines](/using/news/). |
| **Weather** | The forecast for your town. See [Weather](/using/weather/). |
| **Game Day card** | A QR code for gameday-scoreboard.com every 20 minutes, for a panel other people see. See [Game Day card](/using/gameday-card/). |
| **Golf leaderboard** | PGA Tour, LPGA and DP World Tour leaderboards, for the tours you tap inside the card and the tours of golfers you follow. The panel lists the tours it has, so the chips match its firmware. See [Golf](/using/golf/). |

Every card is on to start except News headlines, the Game Day card and Weather (on once you set a town). A card with nothing to show yet says what it needs under its name: a college football or men's college basketball team for College Top 25, a team outside MLB in Favorite teams for Schedule and Season recap, a town for Weather. You can still turn it off before then. The list is part of the [settings backup](/using/backup/).

#### Your message, pictures and countdown

- **Message between games**: your own text, or a list from a web address, that takes turns with the scoreboard, with **Show it** for how often. See [Your own messages](/using/messages/#a-message-between-games).
- **Pictures**: up to 4 of your own pictures or GIFs. **Add a picture**, and **Delete** next to each one. On a panel with a picture library, this line opens the **Pictures** tab, and **When they play** there lists when each picture comes up. See [Pictures](/using/pictures/).
- **Countdown to a day**: a **Name** and a **Day** to count down to, like Christmas, with **Clear the countdown** to remove it. See [Countdowns](/using/countdowns/#your-own-countdown).

### At night

**Night schedule** is off to start. **Overnight, the panel should** has three choices: **Stay on**, **Dim** or **Go dark**. With Dim or Go dark, set **Starts at** and **Ends at**, and for Dim the **Night brightness**. On Dim, a live game of your team or a favorite, or a race, a golf round or a bout you follow, brings the panel to normal brightness. On Go dark, the panel stays dark during a live game too. The remote, a team pick or **Panel on** turns the schedule off for the rest of the night. See [Night schedule](/using/brightness-and-clock/#night-schedule).

### The other screens

The settings for the screens you add under **Choose what to show** on Home. Each change shows on the panel as you tap it, if that screen is up.

- **Clock**: **Look** picks how the time is drawn, and **Show date** is under it while the look is **Digital**. See [The Clock page](/using/brightness-and-clock/#the-clock-page).
- **Weather**: a **Town or ZIP code** box with **Look up**, the place the panel found, and when the forecast was last read and what it said. **Look** picks **Sky**, **Big picture**, **Day ahead** or **Take turns**, by picture. **Degrees** picks °F, °C or Auto, and **Bottom line** picks whether the [bottom line](/using/weather/#the-line-along-the-bottom) takes turns or stays on one thing. **Weather from** picks **The usual sources** or [**Pirate Weather**](/using/weather/#use-pirate-weather-with-your-own-key), which has a box for a key from a free account of your own. See [Weather](/using/weather/).
- **Flights**: **Look** (**Radar**, **Out the window**, **Flight board**, **The trip** or **Take turns**), **Within**, **Rare planes** (**Off**, **On Flights** or **Take the panel**), **Which planes**, **When the sky is empty** and **Show the Space Station passing over**. **Where the planes come from** has an optional **ADS-B receiver** and an optional **adsb.lol key**. A line says what it's reading. See [Flights](/using/flights/).
- **Effects**: one of 52 moving patterns in place of the scoreboard, with **Effect**, **Palette**, **Speed** and **Intensity**. **Effect playlists** are up to 4 named lists of effects the panel steps through, each effect with its own palette, speed, intensity and time on screen, and a **Shuffle** switch. **New effect playlist** makes one and **Play** starts it. Once you have one, an **Effect playlist** picker starts or stops it. See [Effects](/using/effects/).
- **Smart board**: the words and color of its four rows, **Row 1** to **Row 4**, with **Edit** or **Add** on each. Home Assistant usually fills them, and writes over a row you change here at its next update. See [Smart board](/using/smart-board/#the-rows).

:::note[Coming in the next app update]
The Game Day app gets the Clock's **Look** and **Show date** too. Until then, set them on the device page.
:::

## Device

### This panel

- **Name and address**
  - **Nickname**: give each panel a name, like "Living room" or "Garage", so you can tell them apart. Setup asks for it first, as [Where is this scoreboard?](/get-started/setup/#name-the-panel). The page's header and the browser tab show it, and so does the panel list in the iPhone app. Up to 32 characters (fewer with accents), and a full box takes no more; emoji are left out, and a name of emoji alone isn't saved. Clear the box to go back to the panel's own name. The nickname doesn't change the panel's network name, its addresses, its Wi-Fi hotspot or its name in Home Assistant.
  - **Your own address**: a second address that's easier to remember, like `scoreboard.local`. Type a name and tap **Save**; the panel checks that nothing else on your Wi-Fi uses it first. **Remove** takes it away. See [An address of your own](/using/wifi/#an-address-of-your-own).
  - **Your address**, **Original address** and **IP address**: the ways to open this page. **Your address** shows once you have one.
  - **Show how to connect when the panel starts**: off unless you turn it on. When it's on, the panel shows its address for about 8 seconds after it joins Wi-Fi, then the scoreboard. Holding the top button shows the address any time, with a QR code for this page.
- **Updates**
  - **Check for updates** asks the update server now. The line at the top says what it found, with **Install** when a new release is out. See [Firmware updates](/using/updates/).
  - **Install updates automatically**: off unless you turn it on. Installs a new release between 3 and 5 AM, never during a game the panel follows, or a race, a golf round or a bout on the Scoreboard.
  - **Follow beta** can show here too. Beta versions are test builds for test panels and can have bugs. Leave it off.
- **Wi-Fi**: the networks the panel remembers, in the order it tries them, with **Forget** for each. Forgetting the network the panel is on moves it to the next saved one right away. **Join another network** lists the networks the panel can see, and saves the one you tap or type, with its password, without taking the panel off its Wi-Fi, and offers to switch to it when it's in range. See [Wi-Fi](/using/wifi/#add-a-network-from-the-device-page).
- **Other panels**: how many Game Day panels are on your network. **See the panels** opens [the list](#your-panels), where you can also search for one that's missing.

### Control it

- **Add a remote**, with no remote paired: tap it and press any button on the remote within 30 seconds to pair it. **Get one** opens the [WiZmote remote](/using/remote/) page.
- **Remote**, once one is paired: its status, **Pair a different remote**, **Unpair remote** and what buttons 1 to 4 show.
- **Home Assistant and webhooks**: the panel tells Home Assistant when your team scores by itself. Here you set the **Heads-up before the start** and an optional web address to post the same events to. See [Game events](/using/game-events/).
- **Light or dark page**: **Phone** follows your phone or computer's light or dark setting, or pick **Light** or **Dark**. It's saved in that browser only, so each phone can have its own. The picture of the panel stays black like the real one either way.

### Set up

- **Time zone** is used for kickoff times and the clock. While it follows your browser, opening the page from a browser in another zone moves the panel to that zone, and the page says **Timezone set** once the panel has it. A move the panel doesn't get is sent again a few seconds later. Tap **choose manually** to pick one from the list instead; the page then leaves it alone until you tap **follow this browser**. The list covers the US zones (Eastern, Central, Mountain, Arizona, Pacific, Alaska and Hawaii), Canada Atlantic and Newfoundland, British Columbia and Yukon, Alberta and Saskatchewan, Manitoba, Mexico City, UK and Ireland, Central Europe, Australia Eastern and UTC. A browser anywhere in the 50 states, Indiana and Kentucky included, gets the one that keeps its time; only the western Aleutian Islands have none. British Columbia, Alberta and Manitoba stopped changing their clocks in 2026, and those three zones stay on that time all year. If you use the phone app there too, keep it up to date: a version that doesn't know the three yet sets the old zone again, unless you picked yours by hand. A new panel starts on US Central.
- **Copy of your settings** is the backup. **Export settings** saves this panel's settings to a file, and **Import settings** loads a saved file back, onto this panel or another one. Wi-Fi networks, the WiZmote pairing and your pictures aren't in the file. See [Back up and restore settings](/using/backup/).
- **Run setup again** opens the setup walkthrough: Quick start or Make it yours, a screen at a time. It opens by itself the first time the page loads on a panel nobody has set up yet. See [Set up on the device page](/get-started/setup/#set-up-on-the-device-page).
- **Panel size**: only change it if you built your own panel. Click the picture that matches your panel, **128x64**, **64x64**, **192x64**, **256x64** or **128x128**. Two 64x64 panels side by side count as 128x64, and three as 192x64. On 256x64 and 128x128 there's also **Layout**, **One game, full screen** or **Game + other scores**, and on 128x128 **Serpentine**, for a build with one panel mounted upside down. Each change restarts the panel. If the page says **Device did not respond**, or that the panel didn't save the change, make it again. See [Panel sizes and layouts](/using/panel-sizes/).

### Help

#### Is everything working?

What the panel can reach right now, one line each: **Wi-Fi**, **Internet**, **Scores from ESPN** and, once you've set a town, **Weather**. Each says **OK** or **Problem** and a few words on what to do, so you can tell a router problem from ESPN being down. When reads fail, the panel tells those two apart by checking whether anything else on the internet answers. Until it has, **Internet** says **Can't tell yet**. **Not read yet** means the panel has just started and nothing has come back so far. When the page can't reach the panel at all, there's one line, **The panel**, instead.

When the panel couldn't verify the server its scores, logos or forecast come from, a notice on the page says which. They still show. The page also says when the panel has no time because it couldn't verify the server it would take it from, and then no scores show until its clock is set. See [The device page says it couldn't verify a server](/help/troubleshooting/#the-device-page-says-it-couldnt-verify-a-server).

While a new release waits, **Diagnostics** also shows **Update ready on the ticker**: when the ticker last started saying so. See [Update ready on the ticker](/using/updates/#update-ready-on-the-ticker).

#### Report a problem

**Report a problem** sends a problem report to Game Day support, with the panel's details, so you don't have to look anything up. Nothing goes until you press **Send**, and closing the box sends nothing.

- **Email** is where we reply.
- **What happened** is what the panel did or showed, and when.
- **Include recent log** (on to start) adds the panel's recent warnings and errors, such as why it couldn't join your Wi-Fi (the network's name is left out). Turn it off and the report goes without them. We'll help you either way.
- **What gets sent**, folded shut, shows the whole report in words: the panel's name, board and size, the firmware, the last restart, memory, chip temperature, Wi-Fi signal and drops, the last ESPN read, the mode, your favorites, any saved crash, the log lines and the level the log is kept at (the **Log detail** setting under [Diagnostics](#diagnostics)). **Show the raw report** shows it exactly as it goes, with your email and what you wrote.

After **Send**, the box says it's sent and that we reply by email within one business day. If it can't get through, it says why, keeps what you wrote, and **Send** becomes **Try again**. If support doesn't answer in time, the report may still have arrived, so look for our email before you try again. Closing the box while it says **Sending...** doesn't stop a report already on its way: open it again to see how the send ended. Until support answers, it says **Your earlier report is still sending...**. Once a report is in, the words you sent are cleared, so pressing **Send** again can't send the same report twice.

Your browser reads the report from the panel and sends it to support.gameday-scoreboard.com itself; the panel never sends it anywhere. [Privacy: Problem reports](https://install.gameday-scoreboard.com/privacy/#problem-reports) says what a report holds, what it never holds, and how long it's kept. A panel on firmware too old for reports says so in the box; update it, or email support.

#### Suggest an idea

Opens **Help shape Game Day**, a box for an idea or a change you'd like: a new feature, or something about an existing one you'd do differently. A person reads every idea.

- **Your idea** is the only thing you have to fill in, up to 2,000 characters.
- **About** (optional) is the part of Game Day it's about, or **Something new** or **Not sure**.
- **Email** (optional) is so we can ask you about it, and tell you if it happens. It's never used for anything else.
- **Invite me to try ideas before they ship** (off to start) asks us to invite you to try rough versions of ideas in the Beta Lab.
- **Include my panel details** (on to start) sends the panel's firmware version and its board, like **firmware 2026.12.0 and board waveshare**. The line under it says exactly what goes. It never sends your Wi-Fi name or where you are. Turn it off and nothing about the panel is sent.

Tap **Send**. Your browser sends the idea straight to Game Day at ideas.gameday-scoreboard.com; it doesn't go through the panel. If it can't get through, the box says **Couldn't send. Try again in a minute.** and keeps your words, even if you close the box or reload the page.

The line shows only while your browser can reach Game Day's ideas service and it's taking ideas. With no internet, or when it's closed, it isn't in the list.

In the box, **Or try what's coming next in the Beta Lab** opens the Beta Lab, where you can try ideas and new features before they ship.

#### Diagnostics

The numbers support may ask you for. **Last restart** says why the panel last restarted and when (power on, restart, update, crash, froze or a power dip), and **Trouble since power on** names any crash, freeze or power dip since it was plugged in. Under them are **Free memory** and **Free PSRAM**, the **Chip temperature**, **Power dips**, the **Last ESPN read** and the **Firmware** version and build. Under **Signal**, the panel's Wi-Fi signal, it draws the last day of signal, says when the signal is weak, and counts **Wi-Fi drops** with the cause of the last one. **ESPN data** is how much the panel has downloaded from ESPN since it started, for anyone on a capped internet plan.

**Log detail** sets how much the panel writes to its log: **INFO** normally, which keeps the log to what matters. When you're chasing a problem, or support asks for a log, set it to **DEBUG** for every ESPN read and network step. **WARN**, **ERROR** and **NONE** keep less. It goes back to INFO the next time the panel restarts. Home Assistant has the same setting as **Log Level**. A [problem report](#report-a-problem) says which level the log was kept at, so a report with no warnings shows whether the panel was quiet or set to keep errors only.

While a new release waits, **Diagnostics** also shows **Update ready on the ticker**: when the ticker last started saying so. See [Update ready on the ticker](/using/updates/#update-ready-on-the-ticker).

#### Restart or reset

- **Reboot** restarts the panel and keeps everything. The page says it's restarting and reconnects when the panel is back.
- **Reset Wi-Fi** starts setup for 15 minutes and keeps the saved networks. **Factory reset** erases every setting, the saved networks and your pictures. Both restart the panel into setup, so the page can't follow it. See [The top button and resets](/using/buttons-and-resets/).

#### FCC information

**Show on panel** puts the panel's model, FCC ID and FCC statement on its own screen for about 80 seconds, then the panel goes back to what it was showing. A panel that was switched off turns on for it and stays on. One that is dimmed or dark for the night lights up for it, then goes back to the night setting. See [FCC information](/fcc/).

## Under every tab

The bottom of the page shows the firmware version, a link to the source code, where the scores come from, and the copyright line and license. **GPLv3** links to the license notice.
