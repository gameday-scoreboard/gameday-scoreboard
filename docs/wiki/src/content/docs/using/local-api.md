---
title: "Local API: control the panel with web requests"
description: "The panel's local HTTP API: read its state, change any setting, show a message or run an action from curl, PowerShell, a browser or Home Assistant, with every /gameday route and the errors you can get back."
sidebar:
  order: 16.2
---

Everything the device page and the Game Day app do, they do with plain web requests to the panel. You can send the same requests yourself from a computer, a script, Home Assistant or anything else on your home network. There's no account, key or password: the panel trusts your home network, the same as the device page does. Don't open it to the internet.

## Before you start

You need the panel's address. Any of these works:

- Its name on your network, `gameday-xxxxxx.local`, with your panel's six characters, like `gameday-2f6a70.local`. The **Name** row under **Panel** on the device page's Device tab shows it.
- Its IP address, like `192.168.1.63`, from the **Address** row in the same place, or your router's list of devices.
- Hold the button on top of the panel for about 1.5 seconds and the screen shows both.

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

`panels=2x2` is two panels wide and two rows tall. The panel answers `{"ok":true}` and restarts a few seconds later with the new layout. `panels=2` goes back to 128x64, two panels side by side, and `panels=1` to a single 64x64 panel. A shape the panel's firmware doesn't drive is refused, and the panel stays as it was. See [Panel sizes and layouts](/using/panel-sizes/) for what each size shows.

## Common errors

| What came back | Why | What to do |
| --- | --- | --- |
| `411`, `Client must specify Content-Length` | curl sent a POST with no body. The panel's web server needs a length, even of nothing. | Add `-d ""` to the curl command, as in the examples. |
| `404`, `{"error":"unknown route"}` | The request went as a GET, which is what a browser's address bar sends, or the address has a typo. `/gameday/set` and `/gameday/action` only take a POST. | Use one of the commands above. Check the spelling after `/gameday/`. |
| `400`, `{"error":"nothing to set"}` | The request named no key `/gameday/set` knows, like a misspelled key or one from the settings backup that isn't a set key. | Check the key against [the list below](#settings-gamedayset). |
| `200`, `{"ok":true}`, but nothing changed | The key was right and its value wasn't: a word the panel doesn't have, a team it doesn't know or a number that isn't a whole number. The panel skips that one key and applies the rest. | Read the setting back from `/gameday/state` to see whether it took. |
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
| `live` | Leagues, like `nfl,nba`, or empty | The Live games league chips. Empty goes back to automatic, the leagues of your favorites. |
| `livesp` | Any of `f1`, `golf`, `ufc`, or empty | The F1, Golf and UFC chips in Live games. |
| `lists` | Playlists, like `Football=nfl:6,ncaa:251;Hoops=nba:6` | Your playlists, all of them: one left out is deleted. See below. |
| `list` | `0` to `16` | The playlist Favorite teams plays, counting from 1. `0` plays every favorite. |
| `sport` | `football`, `baseball`, `basketball`, `hockey`, `soccer`, `volleyball`, `golf` or `none` | Plays one sport's row under **Playing**. `none` stops it. |
| `tourney` | A tournament row's key, like `bowls`, or `none` | Plays a tournament row while it's offered. `/gameday/state` lists the rows offered now under `tourneys`. |
| `keepfav` | A team, like `nfl:21` | Keeps a team a remote button added as a full favorite. |
| `leaderboards` | Like `golf:pga,lpga` | The golf tours on the **Golf leaderboard** card. `golf:` alone turns them off. |

A team is its league and ESPN's team number: `nfl:6` is the Dallas Cowboys. The league words are `nfl`, `ncaa` (college football), `mlb`, `mls`, `epl`, `nwsl`, `nba`, `wnba`, `mcbb` (men's college basketball), `wcbb` (women's college basketball), `nhl`, `wcvb` (women's college volleyball), `mchk` (men's college hockey), and `pga`, `lpga` and `eur` for golfers. The easiest way to find a team's number is to add it on the device page and read `favs` in `/gameday/state`.

A playlist in `lists` is a name, `=`, then its teams, each already a favorite, and playlists are split by `;`. Options go after the teams: `@d:06` for the days it plays (0 Sunday to 6 Saturday), `@t:11:00-23:00` for its hours, `@only` so other favorites don't take the panel, `@today:1` or `@today:0` for its own **Only today's games**, `@c:blue` for its color and `@i:star` for its icon. A playlist sent without an option loses it, so send each one whole, the way `lists` in `/gameday/state` shows it.

### When games are on

| Key | Values | Sets |
| --- | --- | --- |
| `lockon` | Minutes, `5` to `120` | **Take over**: how long before the start a favorite's game takes the panel. |
| `release` | Seconds, `30` to `3600` | **After the final**: how long a favorite's final stays up. |
| `collide` | `1` alternate, `0` stick with the higher team | **Two games at once**. |
| `rotate` | Minutes, `1` to `30` | **Switch every**, in minutes. |
| `rotsec` | Seconds, `5` to `1800` | **Switch every**, in seconds: 5, 10, 15, 30 and 45, then whole minutes. Other numbers go to the nearest step. |
| `today` | `1` or `0` | **Only today's games**. |
| `jump` | `1` or `0` | **Jump to the action**. |
| `banner` | `1` or `0` | **Score banner**. |
| `best` | `1` or `0` | **Pick the best game**. |
| `favtake` | `1` or `0` | **Favorites take over**. |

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
| `field` | `1` or `0` | **Field strip**. |
| `winbar` | `1` or `0` | **Win chance**. |
| `records` | `breaks`, `always` or `never` | **Team records during games**. |
| `opp` | `1` or `0` | **Opponent scores too**. |
| `celebrate` | `0` off, `1` subtle, `2` full | **Celebrations**. |
| `bigplays` | `1` or `0` | **Big plays**. |
| `celebnow` | A team, like `nfl:6`, or `panel` | Plays that team's score celebration now, like **Try it**. `panel` plays the panel's own. While the panel can't play one (Celebrations off, the screen dark, a live game up, or another page up in place of the Scoreboard), it answers `409` with the reason. |

### Between games

| Key | Values | Sets |
| --- | --- | --- |
| `cards` | Cards and `1` or `0`, like `news:1,clock:0` | Turns cards on or off in **Between games**. The cards are `next`, `clock`, `countdown`, `custom`, `message`, `picture`, `gameleaders`, `top25`, `schedule`, `seasonrecap`, `news`, `weather`, `gamedaycard`, `golf`, `pet` and `groceries`. Cards left out keep their setting. |
| `cdname` | Text | The date countdown's name. |
| `cddate` | A date, like `2026-12-25`, or empty | The date countdown's day. Empty clears it. |
| `msg` | Text | The message card's text. Each line is an entry; send a line break as `%0A`. Empty clears it. |
| `msgurl` | An `http` or `https` address, or empty | The address the message card reads its list from. |
| `msgevery` | Minutes, `0` to `30` | How often the message card takes its turn. `0` keeps it up between games. |
| `town` | A town or ZIP code | The weather's town. Empty clears it and turns the Weather card off. |
| `wxon` | `1` or `0` | The Weather card. |
| `wxunit` | `0` auto, `1` °F, `2` °C | **Degrees**. |
| `wxline` | `0` to `5` | **Bottom line** on the Weather page: `0` takes turns, then high and low, rain and wind, the next hours, humidity and sunset. |
| `wxlook` | `0` to `3` | **Weather look**: `0` takes turns, `1` sky, `2` big picture, `3` day ahead. |

### Pages: Flights, F1, Golf, UFC

| Key | Values | Sets |
| --- | --- | --- |
| `flrad` | `0` to `4` | **Within**: 5, 10, 15, 25 or 50 miles (10, 15, 25, 40 or 80 km). |
| `fllook` | `0` to `4` | **Look** on Flights: `0` takes turns, `1` radar, `2` out the window, `3` flight board, `4` the trip. |
| `flrare` | `0` on Flights, `1` off | **Rare planes**. |
| `flkind` | `0` notable, `1` military | **Which planes**. |
| `flempty` | `0` look farther out, `1` weather, `2` clock | **When the sky is empty**. |
| `fliss` | `1` or `0` | **Show the Space Station passing over**. |
| `flrx` | An address, or empty | Your own ADS-B receiver. See [Flights](/using/flights/#faster-updates). |
| `flkey` | A key, or empty | Your adsb.lol key. The panel never shows it back. |
| `f1scenes` | Any of `track`, `ribbon`, `battle`, `driver` | The F1 page's scenes, at least one. |
| `f1moments` | `1` or `0` | **Moments** on the F1 page. |
| `f1driver` | A driver's three letters, like `NOR`, or empty | **Follow** on the F1 page. |
| `f1look` | `0` takes turns, `1` big track, `2` timing tower | **Look** on the F1 page on a 256x64 or 128x128 screen. |
| `golfscenes` | Any of `board`, `golfer`, `course`, `holecam` | The Golf page's scenes, at least one. |
| `golfmoments` | `1` or `0` | **Moments** on the Golf page. |
| `ufccards` | `main`, `maincard`, `all` or `off` | **Fight cards**: main event, main card, whole card or off. |
| `ufcfighters` | Like `4285679:Israel Adesanya`, or empty | **Fighters** the UFC page follows, ESPN's number and a name, split by commas. |

### Screen, night and wake

| Key | Values | Sets |
| --- | --- | --- |
| `night` | `1` or `0` | **Night schedule**. |
| `nightstart` | A time, like `23:00` | **Starts at**. |
| `nightend` | A time, like `07:00` | **Ends at**. |
| `nightscreen` | `1` lit, `0` dark | **Screen at night**. |
| `nightlevel` | `1` to `255` | **Night brightness**. |
| `wake` | `1` or `0` | **Game-day wake**. |
| `wakelead` | Minutes, `5` to `120` | **Turns on**: how long before a game. |
| `after` | `off`, `clock`, `smartboard`, `effects`, `flights`, `weather` or `scoreboard` | **After the game**. |
| `holidayfx` | `1` or `0` | **Holiday effects**. |
| `takeover` | `1` or `0` | Lets a game take over a Flights or Weather page you picked. |

### The panel

| Key | Values | Sets |
| --- | --- | --- |
| `nick` | Text, up to 32 characters | **Nickname**. Empty goes back to the panel's own name. |
| `tz` | A zone, like `US Central` or `America/Chicago` | **Time**. The zones are the ones the device page lists. |
| `tzauto` | `1` or `0` | Whether the time zone follows the browser that opens the device page. |
| `panels` | `1` to `4` panels in a row, or `2x2` | **Panel size**. The panel restarts with it. |
| `big` | `game` or `scores` | **Layout** on 256x64 and 128x128: one game full screen, or the game plus other scores. The panel restarts with it. |
| `serpentine` | `1` or `0` | **Serpentine** on 128x128. The panel restarts with it. |
| `bootaddr` | `1` or `0` | **Show how to connect when the panel starts**. |
| `autoupd` | `1` or `0` | **Install updates automatically**. |
| `beta` | `1` or `0` | **Follow beta**. Beta versions are test builds for test panels; leave it off. |
| `hook` | An `http` address, or empty | The web address the game events are posted to. See [Game events](/using/game-events/). |
| `pregame` | Minutes, `0` to `120` | The heads-up event before the start. `0` sends none. |
| `remote1`, `remote2`, `remote3`, `remote4` | `fav`, `all`, `none`, `live`, `scoreboard`, `clock`, `smartboard`, `keep`, `pet`, `timer`, `groceries`, `team:nfl:6`, `list:<name>`, `sport:<sport>` and more | What each WiZmote button does. Easiest to set on the device page; `remote` in `/gameday/state` shows each button's value. |
| `fxlists` | Like `Party=Matrix\|Party\|128\|128\|15,@shuffle` | Your effect playlists: a name, then each effect as effect, palette, speed, intensity and seconds split by `\|`, and `@shuffle` to shuffle. Playlists are split by `;`. |
| `fxlist` | `0` to `4` | Plays an effect playlist from the top, counting from 1. `0` stops it. |

### Used by the apps' setup

`walk`, `hometeams` and `offer` belong to the apps' setup walkthrough: they put the setup screen up and fill it in. `walk=1` puts the screen up and `walk=0` takes it down, if one is ever left up.

### Older keys

These still work so older apps keep working, but each has a newer way:

- `fav1`, `fav2`, `fav3` and `fav4` set a remote button to a team. Use `remote1` to `remote4`.
- `countdown`, `top25`, `news` and `gameleaders` turn one between-games card on or off. Use `cards`.
- `spark` and `flface` are accepted and do nothing.

## Actions: `/gameday/action`

`POST /gameday/action?do=<action>` makes the panel do something once:

| Action | What it does |
| --- | --- |
| `say` | Puts `text` over the board as a banner for `secs` seconds (10 if left out, up to 600). An empty `text` takes the banner down. See [Your own messages](/using/messages/#a-banner). |
| `refresh` | Reads ESPN now, like **Refresh Now** in Home Assistant. |
| `night_skip` | Turns the night schedule off for tonight, like **Turn on for tonight**. |
| `night_resume` | Turns the night schedule back on tonight. |
| `event_test` | Sends a test game event to Home Assistant and the webhook. See [Game events](/using/game-events/). |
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

`GET /gameday/keep` is the game on the panel ([Keep score](/using/keep-score/)) as JSON: whether it's `on`, the `game`, its rules, the `clock` in seconds (-1 for none), and the two `sides`, left first, each with its `name`, `rgb`, `score`, points this `round` and games won in `wins`. `undo` is true while the last round can be taken back.

`POST /gameday/keep` changes it, and answers with the game after the change. A request it refuses answers `400` with an `error` that says why, and changes nothing.

| `do` | What it does |
| --- | --- |
| `start` | Starts `game`: `score`, `cornhole`, `pingpong`, `pickleball`, `horseshoes`, `volleyball`, `hoops` or `timed`. `to` (0 to 99), `by` (1 or 2) and `mins` (0 to 99) replace that game's own rules. |
| `add` | `n` points, 1 to 9, to `side` 0 (left) or 1 (right). -1 to -9 takes them back. |
| `round` | Ends the round in cornhole and horseshoes. With `at`, only if that is the round being played, so a request sent twice ends one round. |
| `back` | Takes the last round back, with the points it had. |
| `clock` | Starts the clock with `on=1`, stops it with `on=0`, or turns it over with neither. |
| `reset` | Puts the clock back to its start. |
| `serve` | Gives the serve to `side`. |
| `new` | The next game, keeping the games won. Does nothing to a game nobody has scored in yet. |
| `swap` | Switches the two sides. |
| `names` | Sets `left`, `right`, `lc` and `rc`: names of up to 10 letters, and colors like `E8303A`. They work with any other `do` as well. |
| `end` | Ends it. |

```sh
curl -X POST -d "do=start&game=cornhole&left=Dad&right=Uncle%20Ray" "http://PANEL-IP/gameday/keep"
```

```powershell
Invoke-RestMethod -Method Post -Body "do=start&game=cornhole&left=Dad&right=Uncle%20Ray" "http://PANEL-IP/gameday/keep"
```

## Grocery list: `/gameday/groceries`

`GET /gameday/groceries` is the [list](/using/groceries/) as JSON: its `title`, how many are `left`, the most it holds in `max`, and the `items` in the order they show, each with an `id`, its `text` and whether it's `done`. `rev` changes whenever the list does. `/gameday/state` has `title`, `count`, `left` and `rev` under `groceries`.

`POST /gameday/groceries` changes it, and answers with the list after the change. A request it refuses answers `400` with an `error` that says why, and changes nothing. The body takes up to 1024 bytes, so send a long list in parts with `add`.

| `do` | What it does |
| --- | --- |
| `add` | Adds each line of `text`, and each part of a line between commas. Something already on the list isn't added twice, and comes back if it was crossed off. |
| `set` | Makes the list what `text` says, for one kept somewhere else. What stays on it stays crossed off. An empty `text` empties it. |
| `done`, `undo` | Crosses off the item with that `id`, or brings it back. |
| `remove` | Takes the item with that `id` off the list. |
| `clear` | Takes the crossed off ones off. |
| `title` | Sets `title`, up to 10 letters. |
| `show` | Puts the list on the panel for a few seconds, or turns its page. |

```sh
curl -X POST -d "do=add&text=Milk,Eggs" "http://PANEL-IP/gameday/groceries"
```

```powershell
Invoke-RestMethod -Method Post -Body "do=add&text=Milk,Eggs" "http://PANEL-IP/gameday/groceries"
```

## Timers: `/gameday/timer`

`GET /gameday/timer` is the [timer](/using/timers/) as JSON: whether one is `on` and `running`, its `kind` (`timer`, `workout` or `poker`), its `phase` (`count`, `ready`, `work`, `rest`, `level` or `done`), the seconds `left` of it, the seconds `ago` it was done, the `round` or level, and the small `blind`. The rest is what the next one starts with: `name`, `quiet`, `secs`, `work`, `rest`, `rounds`, `mins` and `chip`. `/gameday/state` has the same under `timer`.

`POST /gameday/timer` changes it, and answers with the timer after the change. A request it refuses answers `400` with an `error` that says why, and changes nothing.

| `do` | What it does |
| --- | --- |
| `start` | Starts a `kind`. A `timer` takes `secs`, 1 to 35940, a `name` of up to 10 letters, and `quiet=1` to leave the scores up until its last minute. A `workout` takes `work` and `rest` in seconds and `rounds`, 1 to 50. `poker` takes `mins` a level, 1 to 60, and `chip`, the first small blind: 1, 5, 10, 25, 50 or 100. Anything left out is as last time. |
| `pause`, `resume` | Stops the clock, and starts it again. |
| `add` | `n` more seconds, 1 to 3600, on a `timer`. |
| `next` | Goes to the next part of a workout, or the next poker level. |
| `end` | Puts it away. |

```sh
curl -X POST -d "do=start&kind=timer&secs=720&name=Pizza" "http://PANEL-IP/gameday/timer"
```

```powershell
Invoke-RestMethod -Method Post -Body "do=start&kind=timer&secs=720&name=Pizza" "http://PANEL-IP/gameday/timer"
```

## Fed the dog: `/gameday/pet`

`GET /gameday/pet` is the day's meals ([Fed the dog](/using/fed-the-dog/)) as JSON: whether it's `on`, the `name`, `now`, the meal it's time for (0 is the first, -1 while the panel doesn't know the time), and the `meals`, each with its `name` and `at`, the minute of the day it was given, or -1 for not yet. `/gameday/state` has the same under `pet`.

`POST /gameday/pet` changes it, and answers with the meals after the change. A request it refuses answers `400` with an `error` that says why, and changes nothing.

| `do` | What it does |
| --- | --- |
| `fed` | Marks the meal it's time for as given now, or the one in `meal`. A meal already given keeps its time, and the panel says **ALREADY FED**. |
| `undo` | Takes `meal` back. |
| `set` | Sets `name`, up to 10 letters, and `meals`, 1 to 3 a day. |
| `off` | Puts it away and forgets today's meals. |

```sh
curl -X POST -d "do=fed" "http://PANEL-IP/gameday/pet"
```

```powershell
Invoke-RestMethod -Method Post -Body "do=fed" "http://PANEL-IP/gameday/pet"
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

A Waveshare panel installed over USB with a storage area keeps a [picture library](/using/pictures/#the-picture-library); every other panel keeps four picture slots. See [Pictures](/using/pictures/).

`GET /gameday/library` lists the library as JSON, with each picture's `id`. A panel with no library answers `"present":false`.

| Request | What it does |
| --- | --- |
| `GET /gameday/library?file=<id>` | Downloads the picture as it was uploaded. |
| `POST /gameday/library?name=<name>` with a GIF or PNG as the body | Adds a picture. Answers its `id`. |
| `POST /gameday/library?play=<id>` | Shows the picture now, over whatever is up. |
| `POST /gameday/library?set=<id>&name=<name>` | Renames a picture. |
| `POST /gameday/library?delete=<id>,<id>` | Deletes pictures. |

```sh
curl -X POST -H "Content-Type: image/png" --data-binary @logo.png "http://PANEL-IP/gameday/library?name=Logo"
```

Send a picture with its own type, `image/png` or `image/gif`, as above. Without `-H`, curl sends it as a form, and the panel answers `400` with `Bad request syntax` for anything over 1 KB.

The four slots are `/gameday/picture`: `GET ?slot=1` to `4` downloads one, a `POST` with a PNG or GIF of up to 64 KB as the body adds one in the first free slot, and `POST ?delete=1` to `4` deletes one. On a panel whose library has pictures, the slots refuse new ones. A slot with nothing in it answers `404`; one whose picture the panel can't read right now, when it's short of memory, answers `500` with a message saying to try again, so ask again a minute later.

## The screen: `/gameday/screen`

`GET /gameday/screen` is the picture on the screen right now, the one the device page draws on its board, marked **Live from your panel** (see [The live board](/using/device-page/#the-live-board)). It's raw pixels, 2 bytes each (RGB565, little-endian), row by row, with the size in the `X-Frame-Size` header, like `128x64`. While the screen is dark (**Panel on** off, or the night schedule's screen off) it answers `{"drawn":"dark"}` instead, and while **Effects** is up `{"drawn":"effects"}`, and the first request after a while can answer `409` while the panel starts copying. Ask again a second later.

## Previews from the apps: `/gameday/preview`

The apps use `POST /gameday/preview` to play a short animation over whatever the panel shows, then go back. The body is a file the app makes for the panel's exact size. `POST /gameday/preview/stop` ends it early.

## Crash report and problem report

`GET /gameday/crash` shows the report the panel keeps after a crash, a freeze or a power dip. `count` 0 means it hasn't restarted unexpectedly. `POST /gameday/crash?clear=1` clears it.

`GET /gameday/report` is the problem report the device page's **Report a problem** sends, as JSON. The panel only builds it when asked and never sends it anywhere itself. See [Get support](/help/support/#built-your-own-or-found-a-bug).

## ESPHome's own controls

The panel is an ESPHome device, so ESPHome's own web controls work as well, like `POST /button/Reboot/press`. Home Assistant reaches the same controls through its ESPHome integration; see [Home Assistant](/using/home-assistant/).
