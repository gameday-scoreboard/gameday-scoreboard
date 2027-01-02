---
title: "Local API: control the panel with web requests"
description: "The panel's local HTTP API: read its state, change any setting, show a message or run an action from curl, PowerShell, a browser or Home Assistant, with every /gameday route and the errors you can get back."
sidebar:
  order: 16.2
---

Everything the device page and the Game Day app do, they do with plain web requests to the panel. You can send the same requests yourself from a computer, a script, Home Assistant or anything else on your home network. There's no account, key or password: the panel trusts your home network, the same as the device page does. Don't open it to the internet.

## Before you start

You need the panel's address. Any of these works:

- Its name on your network, `gameday-xxxxxx.local`, with your panel's six characters, like `gameday-2f6a70.local`. **Name and address** on the device page's Device tab shows it.
- The address you gave it on the device page, like `scoreboard.local`.
- Its IP address, like `192.168.1.63`, from the **IP address** row in the same place, or your router's list of devices.
- Hold the button on top of the panel for about 1.5 seconds and the screen shows both.
- A name of one word that you gave it in your router, like `scoreboard`. The panel refuses a name with a dot in it, other than its own `.local` ones (see [A name from your router](/using/wifi/#a-name-from-your-router)).

Some phones and Windows computers don't open `.local` names. If a command answers that it can't find the host, use the IP address. The examples below use `PANEL-IP`: put your panel's name or IP address in its place.

## Sending a command

Reading something from the panel is a GET, which is what a browser does when you type an address. Changing something is a POST. Each command below asks the panel to read ESPN now, which changes no setting, so it's safe to try.

On a Mac or Linux, in Terminal:

```sh
curl -X POST -d "" "http://PANEL-IP/gameday/action?do=refresh"
```

On Windows, in PowerShell:

```powershell
Invoke-WebRequest -UseBasicParsing -Method Post "http://PANEL-IP/gameday/action?do=refresh"
```

Windows 10 and 11 also have curl: in PowerShell, type it as `curl.exe` and copy the rest of the Mac command. Plain `curl` in Windows PowerShell is another name for `Invoke-WebRequest` and won't take the Mac command's options.

In a browser, open the device page, open the browser's developer console (F12 on Windows, Option-Command-J in Chrome on a Mac) and type:

```js
fetch("/gameday/action?do=refresh", {method: "POST"}).then(r => r.text()).then(console.log)
```

The console runs on the device page, so the address needs only the part from `/gameday`.

Each one answers `{"ok":true}`. PowerShell prints the whole response, with the panel's answer on the `Content` line. Put the whole address in quotes, as above: without them, the `&` between two settings ends the command in most shells.

## Example: switch to 128x128

A build of four 64x64 panels in two rows runs at 128x128. If **Panel size** on the device page doesn't offer it, set it from a computer, on a panel that's already set up:

```sh
curl -X POST -d "" "http://PANEL-IP/gameday/set?panels=2x2"
```

`panels=2x2` is two panels wide and two rows tall. The panel answers `{"ok":true}` and restarts a few seconds later with the new layout. `panels=2` goes back to 128x64, two panels side by side, `panels=3` sets 192x64, three panels side by side, `panels=4` sets 256x64, four 64x64 panels in a row or two 128x64 panels, and `panels=1` a single 64x64 panel. A shape the panel's firmware doesn't drive is refused, and the panel stays as it was. See [Panel sizes and layouts](/using/panel-sizes/) for what each size shows.

## Common errors

| What came back | Why | What to do |
| --- | --- | --- |
| `411`, `Client must specify Content-Length` | curl sent a POST with no body. The panel's web server needs a length, even of nothing. | Add `-d ""` to the curl command, as in the examples. |
| `404`, `{"error":"unknown route"}` | The request went as a GET, which is what a browser's address bar sends, or the address has a typo. `/gameday/set` and `/gameday/action` only take a POST. | Use one of the commands above. Check the spelling after `/gameday/`. |
| `400`, `{"error":"nothing to set"}` | The request named no key `/gameday/set` knows, like a misspelled key or one from the settings backup that isn't a set key. | Check the key against [the list below](#settings-gamedayset). |
| `200`, `{"ok":true}`, but nothing changed | The key was right and its value wasn't: a word the panel doesn't have, a team it doesn't know or a number that isn't a whole number. The panel skips that one key and applies the rest. | Read the setting back from `/gameday/state` to see whether it took. |
| `409`, with the reason in `why` | The panel can't do that right now, and nothing in the request was applied. Only `celebnow`, `rotgo` and `rothold` answer this way. `dark`: the screen is off. `celebnow` has three more: `off` (**Celebrations** is **Off**), `live` (a game is live on the board) and `page` (another page is up). | Fix what `why` names, then try again. Send your other settings in their own request. |
| `403`, `This panel doesn't answer to that name` | The address is a name with a dot in it that isn't the panel's own, like `scoreboard.lan`. | Use the panel's IP address or its `gameday-xxxxxx.local` name. |
| `403` with no message, or `not from this network` | The request came from a web page that isn't the panel's own. | Send it from a script, a command or the device page. |
| `Could not resolve host`, or another error saying the name wasn't found | The computer can't find `gameday-xxxxxx.local`. | Use the panel's IP address. |
| The command waits, then times out | The panel isn't on, isn't on your network, or the IP address changed. | Open the device page in a browser at the same address. If that fails too, see [Wi-Fi](/using/wifi/). |

## Reading the panel

### `GET /gameday/state`

Everything the device page shows, as one JSON document: the firmware `version`, the panel's `name` and `nick`, the `mode`, the `favs`, the `game` on the board, the `status` line under it, the panel size as `panels` and `rows`, and every setting. `health` holds the uptime, free memory, chip temperature and last ESPN read, and `wifi` the signal and recent drops.

```sh
curl "http://PANEL-IP/gameday/state"
```

```powershell
Invoke-RestMethod "http://PANEL-IP/gameday/state"
```

PowerShell's `Invoke-RestMethod` reads the JSON for you, so `(Invoke-RestMethod "http://PANEL-IP/gameday/state").version` prints just the version. A browser shows it if you open the address.

### `GET /gameday/settings`

The settings backup: every setting the panel keeps, as JSON, with the same names as the `/gameday/set` keys. A `POST` of a saved file restores it. See [Back up and restore settings](/using/backup/#for-scripts-and-home-assistant).

## Settings: `/gameday/set`

`POST /gameday/set` changes one or more settings, each as `key=value` in the address. Join several with `&`:

```sh
curl -X POST -d "" "http://PANEL-IP/gameday/set?wake=1&wakelead=30"
```

How it reads a request:

- The panel answers `{"ok":true}` as soon as it has the request, then applies it. A setting is saved the moment it changes.
- Switches are on for `1` and off for anything else, usually `0`.
- A key or value it can't read is skipped, the rest still apply, and the answer is still `{"ok":true}`. Read `/gameday/state` after a change you need to be sure of.
- A number past a setting's range is held to the nearest end, like `lockon=500` to 120.
- Keys apply in the panel's own order, whatever order the address has them in.
- Spaces and other special characters in a value go URL-encoded: `%20` for a space, `%26` for `&`, `%27` for `'`.
- The address can be up to 512 characters. For more, like a big set of playlists, restore a settings backup instead.

### What the panel follows

| Key | Values | Sets |
| --- | --- | --- |
| `mode` | `4` Favorite teams, `5` Live games | What the panel follows. See [Show: Favorite teams, Live games](/using/modes/). |
| `favs` | Teams in order, like `nfl:6,ncaa:251` | Your favorites, up to 16. An empty value clears them. |
| `live` | Leagues, like `nfl,nba`, or empty | The leagues of Live games. Empty goes back to automatic, the leagues of your favorites. |
| `livesp` | Any of `f1`, `golf`, `ufc`, or empty | The F1, Golf and UFC chips in Live games. |
| `games` | `1`, `2` or `4` | **How many games** under **Games at once**. Anything else is refused, and a single 64x64 panel shows one game whatever it says. |
| `gameslook` | `0` to `2` | **Look** under **Games at once**: `0` Hot seat, `1` Color wall, `2` Every field. Anything else is refused. |
| `lists` | Playlists, like `Football=nfl:6,ncaa:251;Hoops=nba:6` | Your playlists, all of them: one left out is deleted. See below. |
| `list` | `0` to `16` | The playlist Favorite teams plays, counting from 1. `0` plays every favorite. |
| `sport` | `football`, `baseball`, `basketball`, `hockey`, `soccer`, `volleyball`, `golf` or `none` | Plays one sport's row under **Playing**. `none` stops it. |
| `tourney` | A tournament row's key, like `bowls`, or `none` | Plays a tournament row while it's offered. `/gameday/state` lists the rows offered now under `tourneys`. |
| `keepfav` | A team, like `nfl:21` | Keeps a team a remote button added as a full favorite. |
| `leaderboards` | Like `golf:pga,lpga` | The golf tours on the **Golf leaderboard** card. `golf:` alone turns them off. |

A team is its league and ESPN's team number: `nfl:6` is the Dallas Cowboys. The league words are `nfl`, `ncaa` (college football), `mlb`, `mls`, `epl`, `nwsl`, `nba`, `wnba`, `mcbb` (men's college basketball), `wcbb` (women's college basketball), `nhl`, `wcvb` (women's college volleyball), `mchk` (men's college hockey), and `pga`, `lpga` and `eur` for golfers. The easiest way to find a team's number is to add it on the device page and read `favs` in `/gameday/state`.

A playlist in `lists` is a name of up to 16 bytes without `;` or `=` (16 plain letters, fewer with accents; the rest is cut off), then `=`, then its teams, each already a favorite. Playlists are split by `;`, up to 16 of them. Options go after the teams, with a comma before each, like `lists=Sunday=nfl:6,@lg:nfl,@c:blue,@i:star`:

- `@d:06`: the days it plays, 0 Sunday to 6 Saturday.
- `@t:11:00-23:00`: its hours.
- `@only`: other favorites don't take the panel.
- `@today:1` or `@today:0`: its own **Only today's games**.
- `@lg:nfl`: a whole league, named as in `live`, one `@lg:` for each. A playlist with one plays like Live games over its leagues, and its own teams take over while their game is on.
- `@c:blue`: its color, `red`, `orange`, `yellow`, `green`, `teal`, `blue`, `purple` or `pink`.
- `@i:star`: its icon, `star`, `heart`, `bolt`, `crown`, `flag` or `trophy`.
- `@was:Football`: this playlist was called Football until now, so a remote button set to it follows it to its new name. `@was:` with nothing after it marks a playlist you just added. It goes last. The new name has to be one the panel doesn't have yet: a remote button doesn't follow a playlist to a name another one is using. It also stays put while the list still has a playlist by its old name. Without `@was:`, the panel takes a new name in the place of one that's gone for a rename, but only when you send as many playlists as it had.

A playlist sent without an option loses it, so send each one whole. `lists` in `/gameday/state` has the same playlists as JSON, with each team as its place in `favs`, counting from 0. Turn that back into the form above before you send it.

Sending `lists` on its own never turns on a panel that's off. When you rename the playlist that's playing, send `list` with its number too, or the panel goes back to every favorite.

### When games are on

| Key | Values | Sets |
| --- | --- | --- |
| `lockon` | Minutes, `5` to `120` | **Game comes up before the start**: how long before the start a favorite's game takes the panel. |
| `release` | Seconds, `30` to `3600` | **Stays after the final**: how long a favorite's final stays up. |
| `tv_delay` | Seconds, `0` to `90` | [Sync with my TV](/using/modes/#sync-with-my-tv): how long the game on the board is held back. `0` is off. |
| `tv_sync` | `1` or `0` | `1` is **My TV just showed it**: finds `tv_delay` from the newest play the panel read. `0` cancels a wait or a question. See below. |
| `tv_pick` | `0` to `15`, or `-1` | Which play in the list your TV showed, or `-1` if it isn't there yet. |
| `tv_reject` | `1` | Wrong play: undoes the match and lists the plays to choose from. |
| `collide` | `1` take turns, `0` stay with the higher team | **Two teams at once**. |
| `rotate` | Minutes, `1` to `30` | **Switch every**, in minutes. |
| `rotsec` | Seconds, `5` to `1800` | **Switch every**, in seconds: 5, 10, 15, 30 and 45, then whole minutes. Other numbers go to the nearest step. |
| `today` | `1` or `0` | **Only today's games**. |
| `jump` | `1` or `0` | **Jump to the action**. |
| `banner` | `1` or `0` | **Score banner**. |
| `best` | `1` or `0` | **Pick the best game**. |
| `favtake` | `1` or `0` | **Favorites take over**. |
| `teamup` | `off`, `split` or `same` | [Link scoreboards](/using/team-up/): the panels here split the live games, or only celebrate together. The state's `team` lists the other panels heard, each with its `name` and `game`. |
| `teamask` | `0` or `1` | `0` says the owner answered the one-time offer of [Link scoreboards](/using/team-up/), and `1` offers it again. The state's `teamask` is `true` until somebody has answered. |
| `teamword` | Up to 32 letters, numbers and signs, or empty | Link scoreboards' **Link word**. The panel never shows it back; the state's `teamword_set` says whether one is set. |

Send `tv_sync=1` right after any play on your TV, then read the state's `tv_sync`. Its `result` is one of these:

| `result` | What it means |
| --- | --- |
| `idle` | Not used since the panel started, or canceled. |
| `set` | `tv_delay` is now the seconds since the panel read its newest play, and `matched` is that play. If your TV showed another one, send `tv_reject=1`. |
| `pick` | After `tv_reject=1`. `tv_delay` is back to what it was, and `scores` lists the plays from the 90 seconds before, newest first. Send `tv_pick=0` for the first, `tv_pick=1` for the second, or `tv_pick=-1` if your TV's play isn't there yet. The question closes after five minutes. |
| `waiting` | No play to go by yet. New plays are added to the end of `scores` as the panel reads them, up to 90 seconds from `tap`. Send its place in the list as `tv_pick` when your TV's play shows up, `0` for the first. |
| `ahead` | The play you picked reached the panel `ahead_s` seconds after you sent `tv_sync=1`, so your TV is ahead of the panel. `tv_delay` is `0`, since a delay can't help. |
| `none` | No play picked in 90 seconds, or no live game on the board. `tv_delay` is as it was. |

Each play has:

| Key | What it is |
| --- | --- |
| `kind` | `play`, `score`, or `period` for halftime, the end of a period and the final. |
| `text` | The play in up to 48 characters, like `D.Prescott pass short right to C.Lamb`. |
| `ago` | Seconds from the panel's read of it to `tv_sync=1`, below 0 for one that came after. |
| `away`, `home` | The score after it. |
| `clock` | The game clock, like `8:42 2nd`. Empty when `text` says it. |
| `down` | Football plays: the down and the ball after it, like `1st & 10 at NYG 34`. |
| `team` | A score: who scored. |

Beside `result`, `away` and `home` are the two teams, `tap` is when you sent `tv_sync=1`, and `at` is when the result came, both in seconds since 1970.

### On the board

| Key | Values | Sets |
| --- | --- | --- |
| `down` | `1` or `0` | **Down and distance** on the ticker. |
| `count` | `1` or `0` | **Count and at-bat** on the ticker. |
| `match` | `1` or `0` | **Match stats** on the ticker. |
| `play` | `1` or `0` | **Last play** on the ticker. |
| `odds` | `1` or `0` | **Odds, TV and win chance** on the ticker. |
| `leaders` | `1` or `0` | **Pre-game season leaders** on the ticker. |
| `scores` | `1` or `0` | **Other games' scores** on the ticker. |
| `catchup` | `1` or `0` | **Play the scores you missed**, off to start. |
| `field` | `1` or `0` | **Field strip**. |
| `winbar` | `1` or `0` | **Win chance**. |
| `records` | `breaks`, `always` or `never` | **During games** under **Team records**. |
| `opp` | `1` or `0` | **Opponent scores too**. |
| `celebrate` | `0` off, `1` subtle, `2` full | **Celebrations**. |
| `bigplays` | `1` or `0` | **Big plays**. |
| `celebnow` | A team, like `nfl:6`, or `panel` | Plays that team's score celebration now, like **Try it**. `panel` plays the panel's own. While the panel can't play one (Celebrations off, the screen dark, a live game up, or another page, a golf round, race or fight, or two or four games up in place of the board), it answers `409` with the reason. |

### Between games

| Key | Values | Sets |
| --- | --- | --- |
| `cards` | Cards and `1` or `0`, like `news:1,clock:0` | Turns cards on or off under **What takes turns**. The cards are `next`, `clock`, `countdown`, `custom`, `message`, `picture`, `gameleaders`, `top25`, `schedule`, `seasonrecap`, `news`, `weather`, `gamedaycard` and `golf`. Cards left out keep their setting. |
| `cdname` | Text, up to 20 bytes (20 plain letters, fewer with accents) | **Name** under **Countdown to a day**. |
| `cddate` | A date, like `2026-12-25`, or empty | **Day** under **Countdown to a day**. Empty clears it. |
| `msg` | Text | The text of **Message between games**. Each line is an entry; send a line break as `%0A`. Empty clears it. |
| `msgurl` | An `http` or `https` address of up to 160 characters, or empty | The address **Message between games** reads its list from. |
| `msgevery` | Minutes, `0` to `30` | **Show it**: how often your message takes its turn. `0` keeps it up between games. |
| `town` | A town or ZIP code | The weather's town. Empty clears it and turns the Weather card off. |
| `wxon` | `1` or `0` | The Weather card. |
| `wxunit` | `0` auto, `1` °F, `2` °C | **Degrees**. |
| `wxline` | `0` to `5` | **Bottom line** on the Weather page: `0` takes turns, `1` high and low, `2` rain and wind, `3` the next hours, `4` humidity, `5` sunset. |
| `wxlook` | `0` to `4` | **Look** on Weather: `0` takes turns, `1` sky, `2` big picture, `3` day ahead, `4` posters. |
| `wxsrc` | `0` the usual sources, `1` Pirate Weather, `2` Tomorrow.io | **Weather from**. `1` and `2` need a key. |
| `wxkey` | A key, or empty | Your key for the source `wxsrc` picks. Each source keeps its own. The panel never shows it back. |
| `clklook` | `0` to `6` | **Look** on the Clock: `0` digital, `1` nixie tubes, `2` wall clock, `3` night dial, `4` flip cards, `5` old scoreboard, `6` ballpark sky, the one a panel starts on. Anything else is refused. |
| `clkwx` | `1` or `0` | **Weather** on the Clock: `1` the temperature and a picture of the sky beside the date on every look, and the town's weather in the ballpark sky. `0`, the way it starts, is the clock without it. It needs the town (`town`), and shows nothing until there is a forecast. |
| `clkdate` | `1` or `0` | **Show date** on the Clock's Digital look: `1` the date and AM or PM under the time, `0` the time alone, as big as the screen allows. |

### Pages: Flights, F1, Golf, UFC

| Key | Values | Sets |
| --- | --- | --- |
| `flrad` | `0` to `4` | **Within**: 5, 10, 15, 25 or 50 miles (10, 15, 25, 40 or 80 km). |
| `fllooks` | Any of `radar`, `around`, `board`, `trip`, `tilted`, `ride`, `night`, `globe` | **Looks** on Flights, at least one. Two or more take turns. |
| `fllook` | `0` to `8` | One Flights look alone, in the order above, or `0` for all of them. |
| `flside` | `0` one plane, `1` closest planes | **Beside the radar**. |
| `flrare` | `0` on Flights, `1` off, `2` take the panel | **Rare planes**. |
| `flkind` | `0` notable, `1` military | **Which planes**. |
| `flempty` | `0` look farther out, `1` weather, `2` clock | **When the sky is empty**. |
| `fliss` | `1` or `0` | **Show the Space Station passing over**. |
| `flevery` | `3` to `30` | **Read adsb.lol every**, in minutes. With a key the panel reads twice as often. |
| `flrx` | An address, or empty | Your own ADS-B receiver. See [Flights](/using/flights/#faster-updates). |
| `flkey` | A key, or empty | Your adsb.lol key. The panel never shows it back. |
| `f1scenes` | Any of `track`, `ribbon`, `battle`, `driver`, `fly` | The F1 page's scenes, at least one. |
| `f1moments` | `1` or `0` | **Moments** on the F1 page. |
| `f1driver` | A driver's code, two or three letters, like `NOR`, or empty | **Follow** on the F1 page. |
| `f1look` | `0` takes turns, `1` big track, `2` timing tower | **Look** on the F1 page on a 256x64 or 128x128 screen. |
| `golfscenes` | Any of `board`, `golfer`, `course`, `holecam` | The Golf page's scenes, at least one. |
| `golflook` | `0` not picked, `1` Spotlight, `2` Broadcast | **Look** in Golf. Not picked, it follows the panel size: `golfpage.look` in the state is the one on screen. |
| `golfmoments` | `1` or `0` | **Moments** on the Golf page. |
| `ufccards` | `main`, `maincard`, `all` or `off` | **Fight cards**: main event, main card, whole card or off. |
| `ufcfighters` | Like `4285679:Israel Adesanya`, or empty | **Fighters** the UFC page follows, ESPN's number and a name, up to 8, split by commas. |

### Screen, night and wake

| Key | Values | Sets |
| --- | --- | --- |
| `night` | `1` or `0` | **Night schedule**. `0` is **Stay on**. |
| `nightstart` | A time, like `23:00` | **Starts at**. |
| `nightend` | A time, like `07:00` | **Ends at**. |
| `nightscreen` | `1` lit, `0` dark | **Overnight, the panel should**: `1` is **Dim**, `0` is **Go dark**. |
| `nightlevel` | `1` to `255` | **Night brightness**. |
| `wake` | `1` or `0` | **Turn on for the game**. |
| `wakelead` | Minutes, `5` to `120` | **Turns on**: how long before a game. |
| `after` | `off`, `clock`, `smartboard`, `effects`, `flights`, `weather` or `scoreboard` | **After the final**. |
| `holidayfx` | `1` or `0` | **Holiday effects**. |
| `takeover` | `1` or `0` | **Games take over**: lets a game take over a Flights or Weather page you picked. |

### The panel

| Key | Values | Sets |
| --- | --- | --- |
| `nick` | Text, up to 32 characters | **Nickname**. Empty goes back to the panel's own name. |
| `addr` | Letters, digits and hyphens, up to 31, without `.local`. No hyphen at either end, and not a `gameday-xxxxxx` name | **Your own address**: `scoreboard` makes the panel answer at `scoreboard.local` too. Empty takes it away. The panel first asks your network whether something else has the name, which takes about 2 seconds, and saves it only if nothing does. In `/gameday/state`, `addr` is the saved name, `addr_try` one it is checking or was refused, and `addr_note` says which: `checking`, `taken`, or `unsaved` when the panel couldn't save the change. With no `addr_try`, `addr_note` is about `addr`, and empty means the panel answers to it. |
| `tz` | A zone, like `US Central` or `America/Chicago` | **Time zone**. The zones are the ones the device page lists. |
| `tzauto` | `1` or `0` | Whether the time zone follows the browser that opens the device page. |
| `panels` | `1` to `4` panels in a row, or `2x2` | **Panel size**. The panel restarts with it. |
| `big` | `game` or `scores` | **Layout** on 256x64 and 128x128: one game full screen, or the game plus other scores. The panel restarts with it. |
| `serpentine` | `1` or `0` | **Serpentine** on 128x128. The panel restarts with it. |
| `bootaddr` | `1` or `0` | **Show how to connect when the panel starts**. |
| `autoupd` | `1` or `0` | **Install updates automatically**. |
| `beta` | `1` or `0` | **Follow beta**. Beta versions are test builds for test panels; leave it off. |
| `hook` | An `http` address (not `https`) of up to 160 characters, or empty | The web address the game events are posted to. `hooksaved` in `/gameday/state` is `false` when the panel couldn't save it, or `pregame`, and a restart brings the old one back. See [Game events](/using/game-events/). |
| `pregame` | Minutes, `0` to `120` | The heads-up event before the start. `0` sends none. |
| `remote1`, `remote2`, `remote3`, `remote4` | `fav`, `all`, `none`, `live`, `scoreboard`, `clock`, `smartboard`, `keep`, `team:nfl:6`, `list:<name>`, `sport:<sport>` and more | What each WiZmote button does. Easiest to set on the device page; `remote` in `/gameday/state` shows each button's value. |
| `fxlists` | Like `Party=Matrix\|Party\|128\|128\|15,@shuffle` | Your effect playlists, up to 4 of up to 8 effects each: a name, then each effect as effect, palette, speed, intensity and seconds split by `\|`, and `@shuffle` to shuffle. Playlists are split by `;`. `@was:` at the end works as in `lists`. |
| `fxlist` | `0` to `4` | Plays an effect playlist from the top, counting from 1. `0` stops it. |
| `rots` | Like `My rotation=weather\|60,lib:12\|20,scoreboard\|60` | [Your rotation](/using/rotation/): a name, then up to 16 rows, each `scoreboard`, `clock`, `weather`, `flights`, `effects`, `smartboard`, `pic:` and the id of one of the four pictures (`pics` in the state) or `lib:` and the id of a picture in the library, with its seconds up, 5 to 3600. Empty clears it. |
| `rot` | `1` or `0` | Turns the rotation on or off. With only `scoreboard` in it, it stays off and the Scoreboard goes up. |
| `rotgo` | `1` to `16`, or with what the row shows, like `2:lib:12` | Puts that row of the rotation up now, over a game too. With what it shows, a row that has moved is found where it is now. While the screen is dark it answers `409` with the reason. |
| `rothold` | Like `rotgo`, or `0` | Puts that row up and keeps it up, through a restart too, until `rothold=0` goes on from it. It needs the rotation on: `rot=1&rothold=2` does both. `rothold` in `/gameday/state` says whether the row up is one that's kept up. `rotwait` there is `loading` until the row's picture is on the screen (it's read once a game you're keeping score of is over), `failed` when the picture to keep up couldn't be loaded, `nothing` when no row in the rotation can show, and empty otherwise. |

### Used by the apps' setup

`walk`, `hometeams` and `offer` belong to the apps' setup walkthrough: they put the setup screen up and fill it in. `walk=1` puts the screen up and `walk=0` takes it down, if one is ever left up.

### Older keys

These still work so older apps keep working, but each has a newer way:

- `fav1`, `fav2`, `fav3` and `fav4` replace favorite 1 to 4. Use `favs`.
- `countdown`, `top25`, `news` and `gameleaders` turn one between-games card on or off. Use `cards`.
- `spark` and `flface` are accepted and do nothing.

## Actions: `/gameday/action`

`POST /gameday/action?do=<action>` makes the panel do something once:

| Action | What it does |
| --- | --- |
| `say` | Puts `text` over the board as a banner for `secs` seconds (10 if left out, up to 600), or until a text that rolls has shown its last line, if that takes longer. An empty `text` takes the banner down. See [Your own messages](/using/messages/#show-a-message-now). |
| `refresh` | Reads ESPN now, like **Refresh Now** in Home Assistant. |
| `night_skip` | Turns the night schedule off for tonight, like **Turn on for tonight**. |
| `night_resume` | Turns the night schedule back on tonight. |
| `event_test` | Sends a test game event to Home Assistant and the webhook. `eventtest` in `/gameday/state` then counts one more in `n`, and its `ha` is `false` when no Home Assistant was connected to get it. See [Game events](/using/game-events/). |
| `regulatory` | Shows the FCC information on the screen for about 80 seconds: five pages, 8 seconds each, twice over. |
| `qc` | Runs the factory test screen. See [No factory check](/diy/whats-different/#no-factory-check). |

```sh
curl -X POST -d "" "http://PANEL-IP/gameday/action?do=say&text=Pizza%27s%20here&secs=15"
```

```powershell
Invoke-WebRequest -UseBasicParsing -Method Post "http://PANEL-IP/gameday/action?do=say&text=Pizza%27s%20here&secs=15"
```

An action the panel doesn't have answers `404` with `unknown action`, and a request with no `do` answers `400`.

## Keep score: `/gameday/keep`

`GET /gameday/keep` is the game on the panel ([Keep score](/using/keep-score/)) as JSON: whether it's `on`, the `game`, its rules, the `clock` in seconds (-1 for none), and the two `sides`, left first, each with its `name`, `rgb`, `score`, points this `round`, bags in the `hole` of those, and games won in `wins`. `bags` is how many each side throws in a round, 0 for a game without rounds. `hist` has the rounds played, each as the left side's points, the right side's, and each one's bags in the hole; the first of them is round `first`. `undo` names what `undo` would take back, and is empty when there is nothing.

`POST /gameday/keep` changes it, and answers with the game after the change. A request it refuses answers `400` with an `error` that says why, and changes nothing.

| `do` | What it does |
| --- | --- |
| `start` | Starts `game`: `score`, `cornhole`, `pingpong`, `pickleball`, `horseshoes`, `volleyball`, `hoops` or `timed`. `to` (0 to 99), `by` (1 or 2) and `mins` (0 to 99) replace that game's own rules. It clears a game that is on, with its Undo; add `idle=1` and it answers `400` instead, and leaves that game alone. |
| `bag` | A bag for `side`, in the hole with `hole=1` or on the board with `hole=0`. `n=1` adds it, `n=-1` takes it off. Cornhole and horseshoes only. |
| `add` | `n` points, 1 to 9, to `side` 0 (left) or 1 (right). -1 to -9 takes them back. Once a game is won, adding points answers `400`, unless the clock ended it: a shot at the buzzer still counts. |
| `round` | Ends the round in cornhole and horseshoes. With `at`, only if that is the round being played, so a request sent twice ends one round. |
| `fix` | Changes round `at` after it ended. `l` and `r` are what the left and the right side made: `5,1` is 5 points with 1 bag in the hole. |
| `undo` | Takes back the last change to the score, up to 24 of them. |
| `clock` | Starts the clock with `on=1`, stops it with `on=0`, or turns it over with neither. |
| `reset` | Puts the clock back to its start. |
| `serve` | Gives the serve to `side`. |
| `new` | The next game, keeping the games won. Does nothing to a game that hasn't begun: no points, no round ended and the clock not run. |
| `swap` | Switches the two sides. |
| `names` | Sets `left`, `right`, `lc` and `rc`: names of up to 10 letters, and colors like `E8303A`. `title` is what a `score` game is called, up to 12 letters, or `-` for no name. They work with any other `do` as well. |
| `end` | Ends it. |

```sh
curl -X POST -d "do=start&game=cornhole&left=Dad&right=Uncle%20Ray" "http://PANEL-IP/gameday/keep"
```

```powershell
Invoke-RestMethod -Method Post -Body "do=start&game=cornhole&left=Dad&right=Uncle%20Ray" "http://PANEL-IP/gameday/keep"
```

## Wi-Fi networks: `/gameday/wifi`

`GET /gameday/wifi` lists the networks the panel remembers, in the order it tries them, by name only, never a password. It also lists `nearby`, what the last scan found.

`POST` takes one of these:

| Request | What it does |
| --- | --- |
| `scan=1` | Looks for the networks in range. Read `GET /gameday/wifi` a few seconds later for `nearby`. |
| `ssid=<name>&password=<password>` | Saves a network without leaving the one the panel is on. Send these two as the body, so the password stays out of the address. |
| `switch=<name>` | Joins a saved network now. |
| `forget=<name>` | Forgets a saved network. Forgetting the one the panel is on moves it to the next saved network; the answer says `"moving":true`. |

```sh
curl -X POST --data-urlencode "ssid=Garage" --data-urlencode "password=your password" "http://PANEL-IP/gameday/wifi"
```

See [Wi-Fi](/using/wifi/#add-a-network-from-the-device-page) for how the panel picks between networks.

## Pictures

A Waveshare panel with a storage area keeps a [picture library](/using/pictures/#the-picture-library); every other panel keeps four picture slots. See [Pictures](/using/pictures/).

`GET /gameday/library` lists the library as JSON, with each picture's `id`. A panel with no library answers `"present":false`.

| Request | What it does |
| --- | --- |
| `GET /gameday/library?file=<id>` | Downloads the picture as it was uploaded. |
| `POST /gameday/library?name=<name>` with a GIF or PNG as the body | Adds a picture. Answers its `id`. |
| `POST /gameday/library?play=<id>` | Shows the picture now, over whatever is up. While the screen is dark it answers `400` and says why. |
| `POST /gameday/library?set=<id>&name=<name>` | Renames a picture. `r` sets when it shows: `1` between games, `2` after your team wins, `4` game-day mornings, `8` at a time of day, `16` on a date, `32` pinned as the idle screen, added together, or `0` for none. `m` and `d` set that date's month and day, and go together, like `?set=12&r=16&m=12&d=25`. `16` needs a date, sent with it or already saved. `t` sets the time of day as the minute of the day, `0` to `1439`, like `?set=12&r=8&t=1020` for 5:00 PM; a larger one answers `400`. Send only what you want changed. |
| `POST /gameday/library?delete=<id>,<id>` | Deletes pictures. |

```sh
curl -X POST -H "Content-Type: image/png" --data-binary @logo.png "http://PANEL-IP/gameday/library?name=Logo"
```

Send a picture with its own type, `image/png` or `image/gif`, as above. Without `-H`, curl sends it as a form, and the panel answers `400` with `Bad request syntax` for anything over 1 KB.

The four slots are `/gameday/picture`: `GET ?slot=1` to `4` downloads one, a `POST` with a PNG or GIF of up to 64 KB as the body adds one in the first free slot, and `POST ?delete=1` to `4` deletes one. On a panel whose library has pictures, the slots refuse new ones. A slot with nothing in it answers `404`; one whose picture the panel can't read right now, when it's short of memory, answers `500` with a message saying to try again, so ask again a minute later.

## The screen: `/gameday/screen`

`GET /gameday/screen` is the picture on the screen right now, the one the device page draws at the top of Home, marked **Live from your panel** (see [The live picture](/using/device-page/#the-live-picture)). It's raw pixels, 2 bytes each (RGB565, little-endian), row by row, with the size in the `X-Frame-Size` header, like `128x64`. While the screen is dark (**Panel on** off, or the night schedule's screen off) it answers `{"drawn":"dark"}` instead, and while **Effects** is up `{"drawn":"effects"}`, and the first request after a while can answer `409` while the panel starts copying. Ask again a second later.

## Your panels: `/gameday/panels`

`GET /gameday/panels` is what the device page's list of [your panels](/using/device-page/#your-panels) reads. `me` is this panel: its `name`, `nick`, `ip`, firmware `version`, the `update` waiting (empty for none), the `page` under **Choose what to show**, the game in one `line`, its size as `w` and `h`, `on` for **Panel on**, `dark` when nothing is on the screen, and `teamup` and `teamask` as in the state. `panels` lists the other Game Day panels it has heard from, each with its `name`, `ip` and `age`, the seconds since it last answered.

```sh
curl "http://PANEL-IP/gameday/panels"
```

Asking is what makes the panel look for the others, so the first answer can be short: ask again a few seconds later while `looking` is `true`. Add `?me=1` to read `me` without starting a search.

`POST /gameday/panels?on=0` turns the panel off and `on=1` turns it on. `teamup=split`, `same` or `off` sets **Link scoreboards**, and `teamask=0` ends its offer.

A web page on another panel, or anywhere else on your home network, can use this address and `/gameday/screen`. The panel answers `403` to pages from the internet, and to other pages for every other address here.

## Previews from the apps: `/gameday/preview`

The apps use `POST /gameday/preview` to play a short animation over whatever the panel shows, then go back. The body is a file the app makes for the panel's exact size. `POST /gameday/preview/stop` ends it early.

## Crash report and problem report

`GET /gameday/crash` shows the report the panel keeps after a crash, a freeze or a power dip. `count` 0 means it hasn't restarted unexpectedly. `POST /gameday/crash?clear=1` clears it.

`GET /gameday/report` is the problem report the device page's **Report a problem** sends, as JSON. The panel only builds it when asked and never sends it anywhere itself. See [Get support](/help/support/#built-your-own-or-found-a-bug).

`GET /gameday/heap` shows the panel's free memory right now, for people testing the firmware.

## ESPHome's own controls

The panel is an ESPHome device, so ESPHome's own web controls work as well, like `POST /button/Reboot/press`. Home Assistant reaches the same controls through its ESPHome integration; see [Home Assistant](/using/home-assistant/).
