<a href="https://gameday-scoreboard.com"><img src="docs/readme/hero.webp" width="100%" alt="Game Day Scoreboard: your team's live score, on your wall. The scoreboard comes apart to show its button, case, ESP32-S3 controller and 128x64 LED panel. gameday-scoreboard.com"></a>

<h1 align="center">Buy it ready to hang, or build it yourself.</h1>

<p align="center">
  <a href="https://gameday-scoreboard.com/products/game-day-scoreboard"><img src="docs/readme/card-get.webp" width="408" alt="Get one: designed and assembled in Texas. Plug it in, scan the code and pick your team. Shop gameday-scoreboard.com"></a>
  <a href="#build-your-own"><img src="docs/readme/card-build.webp" width="408" alt="Build one: the same firmware, open source. Bring an ESP32-S3 board and HUB75 LED panels. Start building"></a>
</p>

## On the screen

<p align="center">
  <img src="docs/readme/live.webp" width="49%" alt="A live football game: score, clock, down and distance and the last play">
  <img src="docs/readme/score.webp" width="49%" alt="TOUCHDOWN! with fireworks over a goalpost">
  <img src="docs/readme/planes.webp" width="49%" alt="A radar of the planes nearby, with the route, altitude and a countdown to the next one overhead">
  <img src="docs/readme/sky.webp" width="49%" alt="The weather: 54 degrees and rain">
  <img src="docs/readme/effects.webp" width="49%" alt="A light effect in slow swirling color">
  <img src="docs/readme/win.webp" width="49%" alt="HBR WINS! 24-10 with confetti">
</p>

## Build your own

Every Game Day Scoreboard runs the firmware in this repo. Put it on your own board and you get every league and setting.

| You need | What works |
| --- | --- |
| **A board** | The Waveshare ESP32-S3-RGB-Matrix, or an ESP32-S3 on the MoonHub75 pinout with 16 MB flash and octal PSRAM |
| **LED panels** | One 64x64 HUB75 panel, a 128x64, or a bigger screen from up to four 64x64 |
| **Power** | 5 V: 3 A for one 64x64 panel, 6 A for a 128x64 screen |

1. **Wire it.** [Runs on your own panel](https://docs.gameday-scoreboard.com/diy/) has the boards, the panels and the pins.
2. **Install it from your browser.** Plug the board in over USB and open the [installer](https://install.gameday-scoreboard.com/). The steps are under [Install](#install).
3. **Make it yours.** [Build it from YAML](#build-it-yourself), and post your build in the [Discord](https://discord.gg/zvCpKDwKab).

## What it does

[What is Game Day Scoreboard?](https://docs.gameday-scoreboard.com/get-started/what-is-game-day-scoreboard/) has the short version, with the price and where to buy one.

A standalone scoreboard for HUB75 LED matrix panels. Install it from your browser, join it to WiFi, pick your team on the panel's own web page, and it follows the game from ESPN by itself. Nothing else to run. It covers the NFL, college football, MLB, the NBA, the WNBA, men's and women's college basketball, women's college volleyball, the NHL, men's college hockey, MLS, the Premier League, the NWSL, La Liga, the Bundesliga, Serie A, Ligue 1, Liga MX, England's Championship, the Women's Super League, the PGA Tour, LPGA and DP World Tour leaderboards in golf, Formula 1 weekends and UFC fight cards. Between games it can show the planes flying near you, the weather, a clock, light effects, your pictures or a message.

Install it from the [installer page](https://install.gameday-scoreboard.com/). The [docs](https://docs.gameday-scoreboard.com/) cover setup, every setting, each sport's board, troubleshooting and running the firmware on your own board.

If you already use Home Assistant and want room lighting to celebrate too, [gameday-matrix](https://github.com/bharvey88/gameday-matrix) does the same thing through a blueprint.

- Next-game card while you wait: both logos, season records, kickoff day and time in your timezone, and a ticker with the betting line, over/under, TV network and venue
- Live scoreboard at kickoff: scores, the game clock and quarter in large type under them, down and distance beneath that (red in the red zone), abbreviations in team colors with a gold underline under the team holding the ball, records under the logos at breaks, timeout pips, and a scrolling ticker with the last play (down and distance can go in the ticker too; the clock always has its own row)
- Full-screen splashes in your team's color for touchdowns, field goals, extra points and two-point conversions, the opponent's scores acknowledged in theirs, and a victory splash on a win
- Each sport has its own board: the inning, count, outs and a small diamond of the runners in baseball; the minute, stoppage time, latest goal and red cards in soccer; the period and clock in hockey and basketball, with the playoff series on the board in basketball and in the ticker in hockey. Home runs and goals get the fireworks too
- Lingers on your team's final (half an hour, ten minutes for baseball), then looks up the next game. In Favorite teams, Stays after the final sets how long a final stays up (30 seconds unless you change it), and Live games moves to another game about a minute after its game ends
- Live games: follows a random game in progress in the leagues you choose and moves on when it ends
- A device page with a live picture of the panel you can tap to change what it shows, each favorite's next game, and every setting
- Up to 16 favorite teams from any league, cycling through the ones playing today, with the first four on a WizMote remote's numbered buttons
- Updates itself over WiFi from the device page when a new release is out, or on its own between 3 and 5 AM if you turn on Install updates automatically
- Adapts to one 64x64 panel (logos side by side, stacked scores), one 128x64 panel or two 64x64 side by side (logos at the edges, big scores, records and pips in the middle), a 192x64 screen of three 64x64 side by side (the 128x64 game with more scores beside it), or a bigger screen of 256x64 or 128x128 from two 128x64 or four 64x64 (one game across the whole screen with bigger logos); one firmware, the size is a setting

## Hardware

Building your own? [Runs on your own panel](https://docs.gameday-scoreboard.com/diy/) lists the boards and panels it runs on, how to wire a bare ESP32-S3, and what differs from a Game Day Scoreboard.

- The [Waveshare ESP32-S3-RGB-Matrix](https://www.waveshare.com/esp32-s3-rgb-matrix.htm), the board in ready-made Game Day Scoreboards (build `gameday-waveshare.yaml`; no fuse or reverse-polarity protection, so check the power leads before you plug them in), or
- An ESP32-S3 HUB75 controller on the [MoonHub75](https://github.com/MoonModules/Hardware/tree/main/MOONHUB75) pinout, with 16MB flash, octal PSRAM, and a button on GPIO0 (build `gameday.yaml`)
- One 64x64 HUB75 panel, a 128x64 display (one 128x64 panel or two 64x64 side by side), 192x64 from three 64x64 side by side, or 256x64 or 128x128 from two 128x64 or four 64x64 (one firmware; setup asks the size)

The MoonHub75 pinout, under the names ESPHome uses (that board's README calls the upper half R0/G0/B0):

| R1 | G1 | B1 | R2 | G2 | B2 | A | B | C | D | E | LAT | OE | CLK |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 5 | 6 | 7 | 13 | 9 | 16 | 48 | 47 | 21 | 38 | 8 | 4 | 18 |

## Install

1. Open the [installer page](https://install.gameday-scoreboard.com/), plug the controller in over USB and pick your board: **Waveshare ESP32-S3-RGB-Matrix** (the board in ready-made scoreboards) or **MoonHub75 pinout**. Then click Install. Setup on the panel's page asks which panels it drives.
2. Click Next when the install finishes and enter your WiFi details when the dialog asks. If you skip it, the panel shows a QR code for the Game Day app and starts a hotspot named Game Day plus six letters and numbers, like Game Day 2f6a70; join it and a setup page opens.
3. Once it's on WiFi the panel shows "Scan to pick a team" with a QR code for its own page. Scan it and add your teams there as favorites, or pick them in the Game Day app. Until you pick a team or a mode, from that page, the app or Home Assistant, the ticker asks you to. Holding the controller's boot button for 1.5 seconds shows the QR code, the panel's `gameday-xxxxxx.local` name and its IP address any time.

Team changes take effect immediately and survive reboots. Wrong panel size? On the device page's Device tab, open Panel size and click the matching picture: 128x64, 64x64, 192x64, 256x64 or 128x128. Nothing needs reflashing to change teams or layouts.

## The device page

The device serves its own page: a live picture of the panel at the top of Home (tap a team, the clock or the bottom line to change it), a team chooser for your favorites with every league by sport, logos, search and an "On now" tab listing today's games straight from ESPN (tap the side you want to add), and the settings in short lists on the Teams, Display and Device tabs, with a search that finds any of them. It is plain HTML and JavaScript embedded in the firmware, so it works with no internet beyond the logos and the "On now" tab, which your browser reads from ESPN. The page reads one JSON document from the device (`GET /gameday/state`) and writes settings back to `POST /gameday/set`, so it is not limited to what an ESPHome entity can carry.

| Setting | What it does |
| --- | --- |
| The Scoreboard follows | Favorite teams, or Live games: a game in progress picked at random from the leagues you choose, switching every minute unless you change Switch every (5 seconds to 30 minutes) |
| Favorites | Up to 16 teams in your order, from all 32 NFL teams, every FBS college football team, every MLB, NBA, WNBA, NHL, MLS, Premier League, NWSL, La Liga, Bundesliga, Serie A, Ligue 1, Liga MX, Championship and Women's Super League team and every Division I men's and women's college basketball, women's college volleyball and men's college hockey team, listed by sport and league, plus an "On now" tab; golfers on the PGA Tour, LPGA and DP World Tour join the same list, found by name. "Only today's games" keeps the playlist to the favorites playing today. The first four are the numbered buttons on a WiZmote remote until you set the buttons yourself |
| Time zone | Follows the browser's zone unless you pick one by hand; used for kickoff times |
| Line at the bottom: Down and distance, Count and at-bat, Match stats, Last play, "Odds, TV and win chance", Pre-game season leaders | Choose what scrolls along the bottom. One switch per sport for the game situation: down and distance in football, the count, outs, pitcher and batter in baseball, and goals, cards, possession and shots in soccer. Before kickoff in football, each team's passing leader, and during the game who is favored to win. The page shows only the ones for sports your panel follows |
| Opponent scores too | Turn the opponent's scoring splashes off if you only want yours |
| Big plays | On Full celebrations, each sport's big plays, like a pick-six, a grand slam, a dunk or a hat trick, get their own pixel-art scenes; turn it off to keep only the score and win splashes |
| Remote | Pair a WizMote: tap Add a remote, then press any button on it within 30 seconds. ON/OFF, brightness and NIGHT buttons control the panel |
| Panel size | 128x64 (one 128x64 panel, or two 64x64 side by side), 64x64 (one 64x64 panel), 192x64 (three 64x64 side by side), or 256x64 or 128x128 (two 128x64 or four 64x64). Changing it restarts the device |
| Updates: Check for updates | The device checks this project's releases every 6 hours; an Install button appears on the page when a newer version exists and updates over WiFi |
| Install updates automatically | Off unless you turn it on. Installs a new release between 3 and 5 AM, never during a game the panel follows |
| Brightness, Panel on, Choose what to show | Panel brightness, panel on or off, and the screen that's up: the scoreboard, the clock, Effects, the Smart board, Flights or Weather |
| Speed | How fast the line at the bottom scrolls |
| Refresh, Reboot | Re-fetch right away, restart |

## Home Assistant is optional

The device runs on its own, but it is a normal ESPHome device. If Home Assistant is on the same network, it discovers it, with controls for the screen, brightness, mode, playlist, effects, messages and TV delay, entities for the game on the board, and events for your automations. The [Home Assistant page](https://docs.gameday-scoreboard.com/using/home-assistant/) lists them all. Favorites, timezone, ticker options, celebrations and the panel size are set on the device page, in the app or through the [local API](https://docs.gameday-scoreboard.com/using/local-api/). The API has no encryption key in the prebuilt binary; build from YAML if you want one.

Game Live, Team Score and Opponent Score follow the game in Game Status, and the panel fires an `esphome.gameday_score` event on every score in that game (`team`, `opponent`, `play`, `points`, `team_score`, `opponent_score`, `sport`, `my_team`) and `esphome.gameday_final` when it ends. Values arrive as text. To flash a light when your team scores a touchdown:

```yaml
- alias: "Flash the lights on our touchdown"
  triggers:
    - trigger: event
      event_type: esphome.gameday_score
      event_data:
        play: touchdown
        my_team: "true"
  actions:
    - action: light.turn_on
      target:
        entity_id: light.living_room
      data:
        flash: long
```

The [Home Assistant page](https://docs.gameday-scoreboard.com/using/home-assistant/) lists every field.

## Build it yourself

You need the ESPHome version CI builds with, `ESPHOME_VERSION` at the top of `.github/workflows/build.yml`, and Python 3.12 or newer. [Build it yourself](https://docs.gameday-scoreboard.com/diy/build-from-source/) shows how to install them. Then:

```
git clone https://github.com/gameday-scoreboard/gameday-scoreboard
cd gameday-scoreboard
```

Build and flash the file for your board. For the Waveshare ESP32-S3-RGB-Matrix:

```
esphome run firmware/gameday-waveshare.yaml
```

For the MoonHub75 pinout:

```
esphome run firmware/gameday.yaml
```

The wrong file gives the panel the other board's pins and updates.

Each file names the build, picks the controller pin map from `firmware/controllers/` and sets a few defaults for the board; everything else lives in `gameday-common.yaml`. The panel count is a saved preference applied at boot by `components/panel_layout`, so one binary serves every size. The scoreboard page is in `pages/gameday-live.yaml`, the ESPN logic in `components/gameday`, and the device web page in `firmware/web` (edit `app.js`, `panels.js` or `app.css`, then run `python3 scripts/build_web.py` (`python` on Windows) from the top of the repo to refresh the embedded bundle). The theme and clock packages come from [hub75-studio](https://github.com/pavlov-net/hub75-studio), pinned to a commit.

## How it works

The `gameday` component asks ESPN's public site API for the team's next event, then polls that game, from the day's scoreboard in football and from the game's own scoreboard entry in the other leagues: every 15 minutes while the game is far off, every minute inside the last hour, every 10 seconds during the game, showing ESPN's clock as it arrives, and every minute for half an hour after the final (ten minutes for baseball). After a failed read it waits longer before trying again. The JSON is streamed through a filter on the device so a scoreboard of several hundred kilobytes never has to fit in memory at once. Score deltas between polls decide the splashes, the same rules the blueprint uses. Logos are ESPN's dark-background PNGs (the plain one when a team has no dark version), decoded and shrunk on the ESP32, to 32x32, or 64x64 on a 256x64 or 128x128 screen.

The parser and game logic have host tests: `make -C tests` (needs g++). The device page has browser tests against a mock of the panel's web server: in `tests/web`, run `npm ci` and `npx playwright install chromium` once, then `npm test` (needs Node and Python 3). To refresh the team list at the start of a season, run `python scripts/build_teams.py` and commit the regenerated header.

## Notes

- ESPN's API is unofficial and can change without notice. The device sends a curl-style User-Agent because ESPN's edge rejects unfamiliar ones.
- Every HTTPS server's certificate is checked against the ESP-IDF bundle and the roots in `firmware/certs/trusted-roots.pem`. If a server moves to a certificate authority outside that list, as can happen to a panel that skips updates for years, scores, logos and the forecast are still read, and the device page says the panel couldn't verify them. Anyone on the network path could then fake them. A certificate made out to another name is still refused, and so is everything else from a server the panel can't verify: firmware updates, the clock, flights and message lists.
- Team logos are ESPN's and are fetched at runtime, not bundled.
- Fetching runs on its own task, so the panel animation keeps going while a document downloads.

### On your network

The panel is a score display, and it treats your home network as trusted.
Anyone already on your Wi-Fi can open its page and change the team, and
updates are not password protected. That is a deliberate trade: it keeps
setup to one tap in the app and keeps the panel working when your phone
is the only thing that knows it exists. It is not designed to be exposed
to the internet, so do not forward a port to it.

## Credits

Built on hub75-studio's LVGL pages and controller packages, and on the attribute model of the ha-teamtracker integration. Thanks to both projects.

Golf hole shapes and F1 circuit outlines: map data (c) [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors, under the Open Database License 1.0. F1 start/finish points at some circuits: [bacinger/f1-circuits](https://github.com/bacinger/f1-circuits) (MIT). The Spa-Francorchamps start/finish line position is read from Service public de Wallonie Orthophotos 2023 (CC BY 4.0).

## Contributing

Contributions are welcome: bug reports from game days, test fixtures from odd games, builds for new boards and fixes to the device page. [CONTRIBUTING.md](CONTRIBUTING.md#where-help-is-wanted) says where help is wanted and how to build and test. Docs changes go in `docs/wiki` alongside the code they describe.

## License

GPLv3, with an attribution term, from November 2026. Code released before that stays MIT. [NOTICE.md](NOTICE.md) says why it changed and what each license covers.
