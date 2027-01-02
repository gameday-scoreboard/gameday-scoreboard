"""Mock of the scoreboard's web server for the device page tests.

Serves firmware/web/bundle.js and app.css at /0.js and /0.css (where ESPHome's
web_server puts js_include and css_include), the ESPHome /events stream for
the entities the page builds controls from, and the gameday component's
routes with the response shapes from components/gameday/gameday.cpp:

  GET  /gameday/state    the document rebuild_state_() writes
  POST /gameday/set      only the keys in SET_KEYS, from a form body or the URL's query
                         (the body first, as ESPHome reads them); 400 when none match.
                         A URL past 512 bytes answers 414 and a body past 1024 bytes
                         400, as the panel's server does. With celebnow, 409 with
                         "error" and "why" when the panel wouldn't play it now
                         (celeb_now_block: Celebrations off, the light off or the
                         night's screen-off, game "s" IN, Select Page not Scoreboard)
  POST /gameday/action   from a form body or the URL's query, with the same 414 and 400
                         as /gameday/set; 400 without do=, 404 for a name the firmware does not know;
                         say keeps its cleaned text in "say" for tests to read (the
                         panel has no such key); night_skip turns a "dim" or "off"
                         night_now to "skipped" and night_resume a "skipped" one back
                         to "dim" or "off"; while "off" the light is off, and turning the
                         light on skips the night too
  GET  /gameday/wifi     the saved networks (components/saved_networks), names only
  POST /gameday/wifi     forget=<ssid>; 404 when it is not saved; "moving" when it was
                         the connected one and another is left (it moves to that one).
                         ssid= and password= as a form body saves one second in the
                         list (400 for the one it is on); switch=<ssid> joins one at
                         once, or fails for a name in WIFI_BAD; scan=1. GET marks the
                         names in WIFI_NEARBY seen, and after a scan lists WIFI_SCAN
                         under "nearby". With the reset body's "wifimove" (a count),
                         a forget that moves lists no network connected in that many
                         GETs after it, as while the panel joins the next one
  GET  /gameday/settings the settings backup (components/gameday/settings_doc.h)
  POST /gameday/settings a backup as a JSON body: checked whole, then applied through
                         apply_set; 400 with "error" when refused
  GET  /gameday/picture  ?slot=N, a kept picture's file as uploaded; 404 for an empty slot
  GET  /gameday/screen   the screen as drawn (screen_mirror.h): RGB565 little-endian,
                         X-Frame-Size "128x64", X-Frame-Seq (two a second here);
                         204 when ?seq= is the current one. The picture is a frame
                         in a color for the page in Select Page with a bar that
                         moves, or MOCK_SCREEN_DIR/<page>.rgb565 when that file
                         exists (for screenshots). {"drawn":"dark"} while the light
                         is off or night_now is "off", {"drawn":"effects"} on
                         Effects. fail "screen" is firmware
                         without it (404), "screen_starting" a panel that hasn't
                         started copying yet (409). The reset body's "screen", "256x64"
                         or "128x128", draws a bigger panel's screen. See
                         MOCK_TEXT_BOARD for the Scoreboard's own picture
  GET  /gameday/panels   this panel's line and the other panels it has heard from
                         (components/gameday/panels_near.h panels_json): the reset
                         body's "panels", [{"name", "ip", "age"}], none by default.
  POST /gameday/panels   on=1|0, Panel on; teamup= and teamask=0, Team up. These two and /gameday/screen answer a page
                         on the home network at any address; every other route answers
                         403 to a page from another address, as ESPHome 2026.12 does
  GET  /gameday/report   the problem report (components/gameday/report_page.cpp): a
                         report recorded from a Waveshare panel,
                         tests/fixtures/report/report-waveshare.json
  POST /gameday/picture  a PNG or GIF body kept in the first free slot, or delete=N;
                         400 with "error" when refused (picture.h)
  GET  /gameday/keep     Keep score (components/gameday/keep_score.h): the game as it is
  POST /gameday/keep     do=start, bag, round, undo ... from a form body; the answer is
                         the game after it, or 400 with "error". The rules here are
                         checked against the panel's by tests/fixtures/keep_cases.json.
                         404 with the reset body's "state": {"keep": null}, firmware
                         from before it
  GET  /gameday/library  the picture library: {"present", "used", "total", "max", "w", "h",
                         "frames", "rules", "items"}; ?file=<id> is one file as uploaded.
                         404 (firmware without it) unless the reset body has "library"
  POST /gameday/library  a PNG or GIF body with name= adds one; delete=<id>[,<id>...],
                         set=<id> with name=, r= (rules), m= and d= (On a date), or play=<id> (Show now, kept in "showing"
                         for the tests); 400 with "error" when refused (media_store.cpp)

/?demo loads bundle-demo.js instead, the demo build's page, and
GET/POST /gameday/demo answer as demo.cpp does.

Test hooks: POST /_reset with an optional JSON body
{"state": {...overrides...}, "fail": ["state", "set"], "wifi": [...]} puts the
state back, merges the overrides and makes the named routes answer 500. Two
more fail names drop the connection with no answer, the way a panel that has
gone does: "events" for the event stream (an open one ends within half a
second), "down" for every route but the test hooks. "wifi" replaces the saved
network list; null stands for firmware without the list, whose /gameday/wifi
answers 404. "wizmote" sets the WizMote Status line ("No remote paired");
the panel starts paired. POST /_sportup?s=f1|golf|ufc has the Scoreboard put
that sport's page up, as a followed driver, golfer or fighter would (s= for
none; /_reset clears it). POST /_keep?wait=60 has Keep score's running clock
60 seconds further on. POST /_wizmote {"press": "<mac>"} is a WiZmote
button: it pairs that remote while WizMote Auto-Discovery is on and does
nothing otherwise; {"timeout": true} is the panel's pairing window running
out (pages/wizmote.yaml). Both send the switch and the status as the panel
does, the switch first. "library" in the reset body is the picture library:
{"present": false} for a board without the storage area, or {"present": true,
"items": [...], "total": <bytes>, "frames": <most frames>} (items' files are tests/fixtures/pictures
box_d2.gif or blue.png until uploaded). "report" in the reset body replaces top-level keys of
the recorded problem report; fail "report" is firmware without it (404),
"report_full" a panel with no PSRAM left for it (500, as report_page.cpp), and
"report_stall" sends the headers and half the report, then nothing. "hang"
in the reset body is the start of an address, query included ("/switch/",
"/gameday/set?walk=", "/" for all but the test hooks): each request to one is logged with
"hung": true and gets no answer at all, the connection held open, the way a
panel that lost power mid-request keeps it, until the page drops it. A later
reset stops holding new ones and leaves the held ones held. "settings" is firmware without the backup: /gameday/settings
answers 404. "nosave" is a panel whose flash write fails for Panel size, Big
screen shows and Serpentine: the request is answered and nothing changes;
"nosave_restart" is the same save failing with the panel restarting anyway
(4 seconds of no answers, then back as it was).
"addrnosave" is one that can't save its own address, and "addrwait" one that
saves it and never gets as far as answering to it. "addrcheck" is one still
checking a new address: the old one stays until another request comes.
"nosave_hook" is the same for the game events' webhook and heads-up, which
work until a restart ("hooksaved" false in the state), "late_hook" a webhook
saved 600 ms after the panel answers, "lost_hook" one it answers for and
never takes, and "noha" a panel no
Home Assistant is connected to, for the test event.
"serial" in the reset body is the panel's web server, which answers one
request at a time on 7 sockets: true, or the milliseconds each answer takes
(100 for true). Every route but /events and the test hooks waits its turn
behind one lock, a "hang" holding it, and an eighth connection closes the
least recently used one that isn't being answered, unanswered, as ESP-IDF's
lru_purge does. GET /_serial is {"ms", "open": connections counted,
"served": ["GET /gameday/state?_=...", ...]}, the requests answered since the
reset, in order.
GET /_leagues is every league this build has, as the page names it.
GET /_log lists the /gameday/set, /gameday/action,
/gameday/wifi and /gameday/settings requests seen since the last reset, and
the entity posts (/select/Effect/set and the like), which change the entity
and go out on every open /events stream as the panel's do. POST
/_push?name=<entity> sends that entity's state on every open stream (with
&state=<state>, that state instead); with no name it is Game Status, which the
panel sends on every board update and the page takes as its cue to re-read
the state.

Started by playwright.config.js. Run by hand with `python mock_device.py 8765`
and open http://127.0.0.1:8765/. An address after the port (`python
mock_device.py 8765 127.0.0.2`) serves there instead, so several can run as
several panels, each told of the others with a /_reset.

The set keys, their limits and the Live auto pick come from
components/gameday/set_request.h. `python mock_device.py --selftest` runs
tests/fixtures/set_cases.json, the table the firmware's host tests also
check, through apply_set, so the mock can't drift from the panel. It also
fails when tests/fixtures/api/entities.json lists an entity ENTITIES lacks.
"""
import copy
import datetime
import itertools
import json
import os
import re
import select
import socket
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlparse

REPO = Path(__file__).resolve().parents[2]
WEB = Path(os.environ.get("GAMEDAY_WEB", REPO / "firmware" / "web"))

# Same tables the firmware and scripts/build_web.py read.
TEAM_RE = re.compile(r'\{League::(\w+),\s*(\d+),\s*"([^"]*)",\s*"([^"]*)",\s*(\d+)\}')
TZ_RE = re.compile(r'\{"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"\}')
# kLeagues order, which is the order the firmware lists live leagues in.
sys.path.insert(0, str(REPO / "components" / "gameday"))
from leagues_table import leagues, switches, without_off  # noqa: E402

LEAGUES = [row["key"] for row in leagues()]
# teams.h holds the leagues that are off too.
TEAMS = {(lg.lower(), int(tid)): (abbr, name) for lg, tid, abbr, name, _ in TEAM_RE.findall(
    (REPO / "components/gameday/teams.h").read_text(encoding="utf-8")) if lg.lower() in LEAGUES}
LEAGUE_SPORT = {row["key"]: row["sport"].lower() for row in leagues()}
# leagues.h leaderboard_sport(): golf ranks a field, so its tours have no Live games.
LEADERBOARD_SPORTS = ("golf",)
GAME_LEAGUES = [lg for lg in LEAGUES if LEAGUE_SPORT[lg] not in LEADERBOARD_SPORTS]
# set_request.h kNoTeamLeagues: what a panel with nothing picked scans.
NO_TEAM_LEAGUES = [lg.lower() for lg in re.findall(r"League::(\w+)", re.search(
    r"kNoTeamLeagues\[\] = \{(.*?)\};",
    (REPO / "components/gameday/set_request.h").read_text(encoding="utf-8"), re.S).group(1)) if lg.lower() in LEAGUES]
# The state's lbleagues: each leaderboard league with its name (leaderboards.h leaderboard_name).
LB_NAMES = {"pga": "PGA Tour", "lpga": "LPGA", "eur": "DP World Tour"}
LB_LEAGUES = [{"key": lg, "name": LB_NAMES.get(lg, lg.upper()), "sport": LEAGUE_SPORT[lg]}
              for lg in LEAGUES if LEAGUE_SPORT[lg] in LEADERBOARD_SPORTS]
# leagues.h kSportKeys: the sport rows' words, in Sport order. Lacrosse is a sport only with one of its leagues on.
SPORT_KEYS = tuple(k for k in re.findall(r'"(\w+)"', re.search(r"kSportKeys\[kSportCount\] = \{(.*?)\};",
                                                              (REPO / "components/gameday/leagues.h").read_text(encoding="utf-8"),
                                                              re.S).group(1))
                   if k != "lacrosse" or k in LEAGUE_SPORT.values())
# tourney.h kTourneys: every tournament row's key, offered now or not.
TOURNEY_KEYS = tuple(re.findall(r'^\s*\{"(\w+)",', re.search(
    r"kTourneys\[kTourneyCount\] = \{(.*?)\n\};",
    (REPO / "components/gameday/tourney.h").read_text(encoding="utf-8"), re.S).group(1), re.M))
TZ_TEXT = "\n".join(ln for ln in (REPO / "components/gameday/timezones.h").read_text(encoding="utf-8").splitlines()
                    if not ln.lstrip().startswith("//"))
TZ_ROWS = TZ_RE.findall(TZ_TEXT)
TZS = [name for name, _posix, _iana in TZ_ROWS]

# /gameday/set's keys in the order the firmware applies them, and its limits.
SET_H = without_off((REPO / "components/gameday/set_request.h").read_text(encoding="utf-8"))
# The F1 page's scenes in the panel's order (racing_settings.h), and the
# drivers of the recorded Qatar race (tests/fixtures/f1) its state lists.
F1_SCENES = ("track", "ribbon", "battle", "driver")
# golf_settings.h kGolfSceneKeys, in the panel's order
FL_LOOKS = ("radar", "around", "board", "trip", "tilted", "ride", "night", "globe")
GOLF_SCENES = ("board", "golfer", "course", "holecam")
BOARDS = tuple(s for s in ("nascar", "indycar") if switches()[s.upper()])  # racing_board.h kBoardSeries
LIVE_SPORTS = ("f1", "golf", "ufc") + BOARDS
F1_DRIVERS = ("ANT", "RUS", "PIA", "NOR", "VER", "LEC", "HAM", "ALO")
# What the panel lists for Follow before it has read a weekend (racing.h kF1Grid).
F1_GRID = tuple(re.findall(r'"(\w+)"', re.search(
    r"kF1Grid\[\]\[4\] = \{(.*?)\};", (REPO / "components/gameday/racing.h").read_text(encoding="utf-8"), re.S).group(1)))
SET_KEYS = tuple(re.findall(r'"(\w+)"', re.search(r"kSetKeys\[\] = \{(.*?)\};", SET_H, re.S).group(1)))
# celebnow's refusals (celeb_now.h celeb_now_words), by their "why".
CELEB_NOW_WORDS = {why.lower(): words for why, words in re.findall(
    r'case CelebNowBlock::(\w+):\s*return "([^"]*)";',
    re.search(r"celeb_now_words\(.*?\n\}", (REPO / "components/gameday/celeb_now.h").read_text(encoding="utf-8"),
              re.S).group(0))}
MESSAGE_H = (REPO / "components/gameday/message.h").read_text(encoding="utf-8")
LIMITS = {k: int(v) for k, v in re.findall(r"(?:constexpr|static const) (?:int|size_t) (k\w+) = (\d+);",
                                             SET_H + MESSAGE_H +
                                             (REPO / "components/gameday/startup.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/playlists.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/rotation.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/fx_playlists.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/hook.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/own_address.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/weather.h").read_text(encoding="utf-8") +
                                             (REPO / "components/gameday/wake.h").read_text(encoding="utf-8"))}
# A playlist's colors and icons by key (playlists.h kListColors, kListIcons).
PLAYLISTS_H = (REPO / "components/gameday/playlists.h").read_text(encoding="utf-8")
LIST_COLORS = tuple(re.findall(r'\{"(\w+)",\s*0x[0-9A-Fa-f]{6}\}', PLAYLISTS_H))
LIST_ICONS = tuple(re.findall(r'\{"(\w+)",\s*\{\s*GD_ROW', PLAYLISTS_H))
# Effect playlists (fx_playlists.h): the wait steps in seconds and a new effect's.
FX_H = (REPO / "components/gameday/fx_playlists.h").read_text(encoding="utf-8")
FX_WAITS = [int(x) for x in re.search(r"kFxWaitSeconds\[kFxWaitCount\] = \{(.*?)\};", FX_H, re.S)[1].split(",")]
FX_WAIT_DEFAULT = int(re.search(r"kFxWaitDefault = (\d+);", FX_H)[1])
# After the game's choices (wake.h after_word), in no particular order.
AFTER = tuple(re.findall(r'return "(\w+)";', re.search(r"after_word\(.*?\n}\n",
                         (REPO / "components/gameday/wake.h").read_text(encoding="utf-8"), re.S).group(0)))
# What a bigger screen shows (panel_shape.h big_word).
BIG = ("game", "scores")
# Team records during games (records.h records_live_word).
RECORDS = tuple(re.findall(r'return "(\w+)";', re.search(r"records_live_word\(.*?\n}\n",
                           (REPO / "components/gameday/records.h").read_text(encoding="utf-8"), re.S).group(0)))
# Team up (team_up.h team_up_word) and its longest team word.
TEAM_UP_H = (REPO / "components/gameday/team_up.h").read_text(encoding="utf-8")
TEAM_UP = tuple(re.findall(r'return "(\w+)";', re.search(r"team_up_word\(.*?\n}\n", TEAM_UP_H, re.S).group(0)))
TEAM_WORD_MAX = int(re.search(r"kTeamWordMax = (\d+);", TEAM_UP_H)[1])
FAV_MAX = int(re.search(r"FAV_MAX = (\d+);", (REPO / "components/gameday/gameday.h").read_text(encoding="utf-8"))[1])
# The Flights page's distance steps (flights.h): miles, km and the default step.
FLIGHTS_H = (REPO / "components/gameday/flights.h").read_text(encoding="utf-8")
FL_RADIUS_MI = [int(x) for x in re.search(r"kFlRadiusMi\[kFlRadiusSteps\] = \{(.*?)\};", FLIGHTS_H)[1].split(",")]
FL_RADIUS_KM = [int(x) for x in re.search(r"kFlRadiusKm\[kFlRadiusSteps\] = \{(.*?)\};", FLIGHTS_H)[1].split(",")]
FL_RADIUS_DEFAULT = int(re.search(r"kFlRadiusDefault = (\d+);", FLIGHTS_H)[1])
# PanelLayout refuses a shape past these (gameday-common.yaml) or off its list
# (panel_shape.h): modules wide by rows.
MAX_COLS = int(re.search(r"^\s*max_cols: (\d+)", (REPO / "firmware/gameday-common.yaml").read_text(encoding="utf-8"),
                         re.M)[1])
MAX_ROWS = int(re.search(r"^\s*max_rows: (\d+)", (REPO / "firmware/gameday-common.yaml").read_text(encoding="utf-8"),
                         re.M)[1])
SHAPES = [tuple(int(n) for n in m) for m in re.findall(
    r"\{(\d+), (\d+)\}", re.search(r"kShapes\[\] = \{(.*?)\};",
                                   (REPO / "components/panel_layout/panel_shape.h").read_text(encoding="utf-8"))[1])]


def shape_ok(cols, rows):
    return (cols, rows) in SHAPES and cols <= MAX_COLS and rows <= MAX_ROWS


def parse_shape(v):
    """panels=2 or panels=2x2 as set_request.h reads it: (cols, rows), or None when refused."""
    cols, x, rows = v.partition("x")
    if not re.fullmatch(r"\d{1,6}", cols) or (x and not re.fullmatch(r"\d{1,6}", rows)):
        return None
    cols, rows = int(cols), int(rows) if x else 1
    return (cols, rows) if 1 <= cols <= 255 and 1 <= rows <= 255 else None
FIXTURE = REPO / "tests/fixtures/set_cases.json"
COUNTDOWN_NAME_MAX = int(re.search(r"kCountdownNameMax = (\d+);",
                                   (REPO / "components/gameday/countdown.h").read_text(encoding="utf-8"))[1])
# The Between games list (components/gameday/cards.h kCards): id, name, a new
# panel's choice and the hint while the card has nothing to show.
CARDS = [(m[1], m[2], m[3] == "true", m[4]) for m in re.finditer(
    r'\{Card::\w+,\s*"(\w+)",\s*"([^"]*)",\s*(true|false),\s*"([^"]*)"\}',
    (REPO / "components/gameday/cards.h").read_text(encoding="utf-8"))]
# Cards that kept the switch they had before the list, by id: that state key
# is their truth (GamedayComponent::card_on).
OWN_SWITCH_CARDS = {"countdown": "countdown", "top25": "top25", "news": "news", "gameleaders": "gameleaders",
                    "weather": "wxon"}
# The settings backup's key types and export order (settings_doc.h).
SETTINGS_H = without_off((REPO / "components/gameday/settings_doc.h").read_text(encoding="utf-8"))


def _settings_list(name):
    return tuple(re.findall(r'"(\w+)"', re.search(name + r"\[\] = \{(.*?)\};", SETTINGS_H, re.S).group(1)))


SETTINGS_TYPES = {k: t for t in ("Bool", "Int", "Text", "List") for k in _settings_list("k" + t)}
SETTINGS_ORDER = _settings_list("kKeys")
SETTINGS_SCHEMA = int(re.search(r"kSettingsSchema = (\d+);", SETTINGS_H)[1])
SETTINGS_MAX = int(re.search(r"kSettingsMaxBytes = (\d+);", SETTINGS_H)[1])
# The panel's web server: ESP-IDF's URL cap (CONFIG_HTTPD_MAX_URI_LEN) and
# the form body cap (CONFIG_HTTPD_MAX_REQ_HDR_LEN, as ESPHome sets it).
URI_MAX = 512
FORM_MAX = 1024


# Followed athletes' names, kept by league and id (fav_names.h).
FAV_NAMES = {}


def athlete_league(lg):
    """fav_names.h athlete_league(): a favorite in a leaderboard league is an athlete."""
    return LEAGUE_SPORT.get(lg) in LEADERBOARD_SPORTS


def athlete_abbr(name):
    """fav_names.h athlete_abbr(): the surname past a suffix, when it is 10 bytes or fewer."""
    words = name.split()
    while len(words) > 1 and words[-1] in ("Jr.", "Jr", "Sr.", "Sr", "II", "III", "IV"):
        words.pop()
    return words[-1] if len(words) >= 2 and len(words[-1].encode("utf-8")) <= 10 else ""


UFC_CARDS = ("main", "maincard", "all", "off")  # ufc_settings.h kUfcCardsKeys


def board_driver(v):
    """racing_board.h board_driver_from(): an id and a name, "" for none. None for anything else."""
    m = re.fullmatch(r"([0-9]{1,10}):(.*)", v)
    name = message_clean(re.sub("[,;]", "", m[2]), 23, False) if m else ""
    if v and (not name or not 0 < int(m[1]) < 2 ** 32):
        return None
    return f"{int(m[1])}:{name}" if v else ""


def ufc_fighters(v):
    """ufc_settings.h ufc_fighters_from(): each an id and a name, a repeat
    dropped, at most 8. None for anything else."""
    out = {}
    for part in v.split(",") if v else []:
        m = re.fullmatch(r"([0-9]{1,10}):(.*)", part)
        name = message_clean(m[2].replace(";", ""), 23, False) if m else ""
        if not name or not 0 < int(m[1]) < 2 ** 32:
            return None
        out.setdefault(int(m[1]), name)
    return ",".join(f"{i}:{n}" for i, n in out.items()) if len(out) <= 8 else None


def team(lg, tid):
    """put_team(): league, id, abbr and name, or an empty object. An athlete
    has the name the panel keeps, and its surname as abbr when short enough."""
    if athlete_league(lg) and tid:
        out = {"l": lg, "id": tid}
        name = FAV_NAMES.get((lg, tid), "")
        if name:
            out["name"] = name
            if athlete_abbr(name):
                out["abbr"] = athlete_abbr(name)
        return out
    if (lg, tid) not in TEAMS:
        return {}
    abbr, name = TEAMS[(lg, tid)]
    return {"l": lg, "id": tid, "abbr": abbr, "name": name}


INITIAL = {
    "name": "gameday-2f6a70", "version": "v1.5.4", "board": "waveshare", "setup": True, "panels": 2, "rows": 1, "big": "game", "serpentine": False, "built": "128x64",
    "mode": 4, "rotate": 1, "rotsec": 60, "lockon": 15, "release": 30, "tv_delay": 0, "tv_sync": {"result": "idle", "tap": 0, "at": 0, "away": "", "home": "", "scores": []}, "collide": 0,
    "favs": [team("nfl", 6), team("nfl", 34), team("ncaa", 145), {}],
    "favmax": FAV_MAX, "lists": [], "list": 0, "listmax": LIMITS["kListMax"], "sports": [], "sport": "", "sched": 0,
    # Tournament rows (tourney.h): the ones offered now, {"k", "n"}, and the one
    # playing. The panel offers each inside its dates; here a test offers them
    # with a tourneys override, and none are offered by default.
    "tourneys": [], "tourney": "",
    # The WizMote's buttons (set_request.h RemoteTarget), each on its own favorite until set.
    "remote": [{"v": "fav"}, {"v": "fav"}, {"v": "fav"}, {"v": "fav"}],
    # Effect playlists (fx_playlists.h), the one playing (0 none), the limits and wait steps.
    "keep": {"on": False},
    "fxlists": [], "fxlist": 0, "fxlistmax": LIMITS["kFxListMax"], "fxmax": LIMITS["kFxEntryMax"],
    "fxwaits": FX_WAITS, "today": False, "jump": False, "banner": True, "favtake": False, "live": ["nfl", "ncaa"], "live_auto": True, "livesp": "", "games": 1, "gameslook": 0,
    "tz": 1, "tz_name": "US Central", "tz_auto": True,
    "down": True, "count": True, "match": True, "play": True, "odds": True, "leaders": True, "scores": False, "catchup": False, "field": True, "winbar": True, "spark": True, "records": "breaks", "teamup": "off", "teamword_set": False, "teamask": True, "team": [], "opp": True, "celebrate": 2, "walk": False, "bigplays": True, "best": False, "bootaddr": False,
    "autoupd": False, "beta": False, "countdown": True, "top25": True, "news": False, "cdname": "", "cddate": "",
    "gameleaders": True,
    # cards.h: the Between games list, rebuilt by state_doc() from these choices.
    "cards": [{"id": cid, "on": on} for cid, _name, on, _hint in CARDS],
    "msg": "", "msgurl": "", "msgevery": 2, "nick": "",
    # The panel's own address (own_address.h): saved, asked for, and how that goes.
    "addr": "", "addr_try": "", "addr_note": "",
    # The picture card (picture.h): what each kept file is, and how big the next upload can be.
    "pics": [], "picroom": 65536,
    # The game events (ha_events.h, hook.h): the webhook and the reminder's lead.
    "hook": "", "pregame": 15, "hooksaved": True,
    # The weather card (weather.h): the town, the switch and the degrees (0
    # auto, 1 F, 2 C); wx once a town is set.
    "town": "", "wxon": False, "wxunit": 0, "wxline": 0, "wxlook": 1, "wxsrc": 0, "wxkey_set": False, "clklook": 0, "clkdate": True, "clkwx": False,
    # The Weather page (weather_page.h) is up on a lit screen: rebuilt by
    # state_doc().
    "wxpage": False,
    # The leaderboard cards' leagues (leaderboards.h leaderboards_text), every sport written out.
    "leaderboards": "golf:",
    "lbleagues": LB_LEAGUES,
    # The Flights page (flights.h): distance step, facing, receiver, whether
    # an adsb.lol key is set (the key itself is never sent), what an empty
    # sky shows, whether the Space Station does, and fl, what the page is
    # doing: rebuilt by state_doc() from these.
    "flrad": FL_RADIUS_DEFAULT, "flface": 0, "fllook": 0, "fllooks": "radar,around,board,trip,tilted,ride,night,globe", "flside": 0, "flrare": 0, "flkind": 0, "flempty": 0, "fliss": True, "flevery": 3, "flrx": "", "flkey_set": False,
    "fl": {"on": False, "src": "adsblol", "n": 0, "heard": 0, "read_s": -1, "wait_s": 0, "err": "none",
           "place": "", "radius": "", "far": False, "watch": False, "hold": "none", "iss_up": -90},
    # The F1 page (racing.h): the scenes picked in the panel's order, moments,
    # the followed driver, and f1, what the page is doing: rebuilt by
    # state_doc() while it is up.
    "f1scenes": "track,ribbon,battle,driver", "f1moments": True, "f1driver": "", "f1look": 0,
    "f1": {"on": False, "gp": "", "session": "", "lap": 0, "cars": 0, "read_s": -1, "over": False, "fails": 0, "scene": "",
           "drivers": list(F1_GRID)},
    # The golf page (golf_page.h): the scenes picked in the panel's order, and
    # golfpage, what the page is doing: rebuilt by state_doc().
    "golfscenes": "board,golfer,course,holecam",
    "golflook": 0,
    "golfmoments": True,
    "golfpage": {"on": False, "scene": "", "look": 1},
    # The UFC page (ufc.h): what the owner follows (ufc_settings.h), and ufc,
    # what it is doing, rebuilt by state_doc() while it is up.
    "ufccards": "main", "ufcfighters": "",
    **({"pflcards": "off"} if switches()["PFL"] else {}),
    "ufc": {"on": False, "card": "", "bouts": 0, "red": "", "blue": "", "state": "", "round": 0, "clock": 0,
            "title": False, "ahead": 0, "read_s": -1, "fails": 0},
    # night.h: the schedule, and what it is doing now ("", "dim", "off", "game", "skipped")
    "night": False, "nightstart": "23:00", "nightend": "07:00", "nightscreen": True, "nightlevel": 16, "night_now": "",
    # wake.h: Game-day wake, After the game, and what it is doing now ("", "asleep", "clock")
    "wake": False, "wakelead": 15, "after": "scoreboard", "holidayfx": True, "takeover": True, "takeback": "", "wake_now": "",
    "rots": "", "rot": False, "rotrow": 0, "rotgame": False, "rothold": False, "rotwait": "", "rotrows": LIMITS["kRotRows"],
    "misses": 0, "captive": False, "stale_s": 4, "fallback": False, "recap": False, "espn_kb": 412, "espn_reads": 23,
    # GamedayComponent::health_json_(), added at the end of each read.
    "health": {"up": 7260, "start": "restart", "boots": 2, "fault": "crash", "fault_ago": 90000,
               "heap_kb": 143.2, "block_kb": 40.0, "psram_kb": 4100.5, "rssi": -58, "espn": 200,
               "espn_ago": 9, "espn_out": 0, "version": "1.5.4", "built": 1792285260, "channel": "stable",
               # guard_json_keys() (components/gameday/guard.h): heat 1 while the
               # thermometer shows, power "dipped" while the plug does
               "temp": 46.5, "heat": 0, "brownouts": 0, "power": "ok"},
    # Spliced in live by the firmware (wifi_history.h): an hour up, one drop.
    "wifi": {"rssi": -61, "step": 300, "hist": [-58, -59, -60, None, -64, -62, -61, -61, -60, -62, -61, -61],
             "weak": False, "drops": 1, "day": 1, "causes": {"signal": 1}, "last": "signal", "last_ago": 2400,
             "last_down": 42},
    "game": {"s": "PRE", "l": "nfl", "ta": "DAL", "ti": 6, "ts": 0, "oa": "PHI", "oi": 21, "os": 0,
             "tr": "1-0", "or": "0-1", "p": 0, "tt": 3, "ot": 3, "rz": False, "tv": "FOX",
             "venue": "AT&T Stadium", "odds": "DAL -3", "ou": "47.5", "detail": "Sun 3:25 PM",
             "kick": 1792531500, "lp": "", "dd": "", "c": "", "d": "", "k": "Sun 3:25 PM",
             "tc": "041E42", "oc": "004C54", "id": "401772001"},
    "status": "DAL vs PHI | Sun 3:25 PM | on FOX",
    "splash": "", "splash_color": "000000",
    # Favorite teams: one row per favorite, its next game (rebuild_state_).
    "shown": 1, "locked": False,
    "next": [{"slot": 1, "t": team("nfl", 6), "id": "401772001", "s": "PRE", "kick": 1792531500, "oi": 21, "oa": "PHI",
              "ts": 0, "os": 0, "tv": "FOX", "detail": "Sun 3:25 PM", "done": False},
             {"slot": 2, "t": team("nfl", 34), "id": "401772002", "s": "PRE", "kick": 1793136300, "oi": 28, "oa": "WSH",
              "ts": 0, "os": 0, "tv": "CBS", "detail": "Sun 12:00 PM", "done": False},
             {"slot": 3, "t": team("ncaa", 145), "id": "401772003", "s": "PRE", "kick": 1793741100, "oi": 99, "oa": "LSU",
              "ts": 0, "os": 0, "tv": "ESPN", "detail": "Sat 6:30 PM", "done": False}],
}

# ESPHome 2026.x state events (detail=all shape) for the entities app.js uses.
ENTITIES = [
    # The panel's light has no name of its own, so ESPHome gives it the device's.
    {"id": "light/Game Day Scoreboard 2f6a70", "domain": "light", "name": "Game Day Scoreboard 2f6a70", "state": "ON", "brightness": 128,
     "color_mode": "brightness"},
    {"id": "number/Scroll Speed", "domain": "number", "name": "Scroll Speed", "state": "10", "value": "10",
     "min_value": "1", "max_value": "20", "step": "1"},
    {"id": "select/Select Page", "domain": "select", "name": "Select Page", "state": "Scoreboard",
     "value": "Scoreboard", "option": ["Scoreboard", "Clock", "Effects", "Smart board", "Flights", "Weather"]},
    # The Smart board's rows (firmware/pages/smart_board.yaml), which Home Assistant fills
    *({"id": f"text/Smart board row {n}", "domain": "text", "name": f"Smart board row {n}", "state": "",
       "value": "", "max_length": 255} for n in range(1, 5)),
    # Effects mode (firmware/pages/effects.yaml): wled_fx's entities, shown
    # while Select Page is on Effects.
    {"id": "select/Effect", "domain": "select", "name": "Effect", "state": "Matrix", "value": "Matrix",
     "option": ["Matrix", "Metaballs", "DNA", "Fireworks", "Snow Fall", "Distortion Waves", "Drift", "Plasma Ball"]},
    {"id": "select/Effect Palette", "domain": "select", "name": "Effect Palette", "state": "Default",
     "value": "Default", "option": ["Default", "Rainbow", "Ocean", "Fire", "Red & Blue", "Party", "Sunset"]},
    {"id": "number/Effect Speed", "domain": "number", "name": "Effect Speed", "state": "128", "value": "128",
     "min_value": "0", "max_value": "255", "step": "1"},
    {"id": "number/Effect Intensity", "domain": "number", "name": "Effect Intensity", "state": "128",
     "value": "128", "min_value": "0", "max_value": "255", "step": "1"},
    # Home Assistant's effect playlist select (components/gameday select.py fx_playlist):
    # None, then the playlists by name; state_doc() keeps it in step.
    {"id": "select/Effect playlist", "domain": "select", "name": "Effect playlist", "state": "None",
     "value": "None", "option": ["None"]},
    {"id": "text_sensor/Game Status", "domain": "text_sensor", "name": "Game Status",
     "state": INITIAL["status"], "value": INITIAL["status"]},
    {"id": "update/Firmware", "domain": "update", "name": "Firmware", "state": "NO UPDATE", "value": "1.5.4",
     "current_version": "1.5.4", "summary": "", "release_url": ""},
    {"id": "text_sensor/IP", "domain": "text_sensor", "name": "IP", "state": "10.10.10.97", "value": "10.10.10.97"},
    {"id": "text_sensor/WizMote Status", "domain": "text_sensor", "name": "WizMote Status",
     "state": "Paired: 7C:DF:A1:00:00:01", "value": "Paired: 7C:DF:A1:00:00:01"},
    {"id": "switch/WizMote Auto-Discovery", "domain": "switch", "name": "WizMote Auto-Discovery", "state": "OFF",
     "value": False},
    {"id": "button/Clear WizMote Pairing", "domain": "button", "name": "Clear WizMote Pairing", "state": ""},
    {"id": "button/Check for Updates", "domain": "button", "name": "Check for Updates", "state": ""},
    {"id": "button/Refresh Now", "domain": "button", "name": "Refresh Now", "state": ""},
    {"id": "button/Reboot", "domain": "button", "name": "Reboot", "state": ""},
    {"id": "button/Reset Wi-Fi", "domain": "button", "name": "Reset Wi-Fi", "state": ""},
    {"id": "button/Factory Reset", "domain": "button", "name": "Factory Reset", "state": ""},
    # The logger's select (gameday-common.yaml logger: initial_level INFO, level DEBUG).
    {"id": "select/Log Level", "domain": "select", "name": "Log Level", "state": "INFO", "value": "INFO",
     "option": ["NONE", "ERROR", "WARN", "INFO", "DEBUG"]},
    # Diagnostics sensors the page falls back on when the state has no health
    # or Wi-Fi block; the same readings as INITIAL's health and wifi.
    {"id": "sensor/RSSI", "domain": "sensor", "name": "RSSI", "state": "-61 dBm", "value": -61, "uom": "dBm"},
    {"id": "sensor/Free Heap (PSRAM)", "domain": "sensor", "name": "Free Heap (PSRAM)", "state": "4100 KiB",
     "value": 4100.5, "uom": "KiB"},
]
# The entities the page uses, as the firmware names them (scripts/entity_fixture.py
# keeps it in step with app.js and the YAML); selftest() checks ENTITIES has each.
ENTITY_FIXTURE = REPO / "tests/fixtures/api/entities.json"
FIRMWARE = next(e for e in ENTITIES if e["name"] == "Firmware")
ENTITIES_INITIAL = copy.deepcopy(ENTITIES)
# The control actions ESPHome's web server takes for each domain the page posts to.
ENTITY_ACTIONS = {"switch": ("turn_on", "turn_off", "toggle"), "light": ("turn_on", "turn_off", "toggle"),
                  "number": ("set",), "select": ("set",), "text": ("set",),
                  "button": ("press",), "update": ("install",)}


def entity_post_ok(path):
    """POST /{domain}/{entity name}/{action}: only an entity in ENTITIES and an action
    its domain takes, so a renamed entity or a misspelled URL fails the tests."""
    parts = path.split("/")
    if len(parts) != 4 or parts[1] not in ENTITY_ACTIONS or parts[3] not in ENTITY_ACTIONS[parts[1]]:
        return False
    return any(e["domain"] == parts[1] and e["name"] == unquote(parts[2]) for e in ENTITIES)


# Entity states changed since the mock started, in order; each open /events
# stream sends the ones it hasn't yet, as the panel pushes a change to every
# listener.
PUSHED = []

# ESPHome lists an entity whole (detail=all) only in a stream's first events;
# a change after that leaves out its domain and name, and an update entity's
# version and notes. The device page tells the two apart by the name.
DETAIL_ALL_ONLY = ("domain", "name", "current_version", "title", "summary", "release_url")


def state_event(e):
    return {k: v for k, v in e.items() if k not in DETAIL_ALL_ONLY}


def night_light(on):
    """The night schedule turns the panel's light itself (night.h night_light_step)."""
    light = next(e for e in ENTITIES if e["domain"] == "light")
    light["state"] = "ON" if on else "OFF"
    PUSHED.append(copy.deepcopy(light))


def entity_post(path, q):
    """A control post the way ESPHome's web server applies it: the switch turns,
    the number takes value=, the select takes option= from its options. True when
    something changed; a value the entity doesn't take changes nothing."""
    domain, name, action = path.split("/")[1:]
    e = next(x for x in ENTITIES if x["domain"] == domain and x["name"] == unquote(name))
    if domain == "switch":
        on = action == "turn_on" or (action == "toggle" and e["state"] != "ON")
        e["state"], e["value"] = ("ON", True) if on else ("OFF", False)
    elif domain == "light":
        # brightness= is 0 to 255; turn_on with it also turns the light on.
        if "brightness" in q:
            if not re.fullmatch(r"\d+", q["brightness"]) or not 0 <= int(q["brightness"]) <= 255:
                return False
            if int(q["brightness"]) == 0:
                action = "turn_off"
            else:
                e["brightness"] = int(q["brightness"])
        on = action == "turn_on" or (action == "toggle" and e["state"] != "ON")
        if on and e["state"] != "ON" and STATE.get("night_now") in ("dim", "off"):
            STATE["night_now"] = "skipped"  # set_power(): on in the night hours ends that night
        e["state"] = "ON" if on else "OFF"
    elif domain == "number":
        m = re.fullmatch(r"-?\d+(\.\d+)?", q.get("value", ""))
        if not m or not float(e["min_value"]) <= float(m.group()) <= float(e["max_value"]):
            return False
        # A hand pick of the effect's speed or intensity stops the effect playlist.
        if e["name"] in ("Effect Speed", "Effect Intensity") and float(e["value"]) != float(m.group()):
            STATE["fxlist"] = 0
        e["state"] = e["value"] = m.group()
    elif domain == "select":
        if q.get("option") not in e["option"]:
            return False
        was = e["value"]
        e["state"] = e["value"] = q["option"]
        # A page picked by hand stops the rotation (rot_hand_pick_).
        if e["name"] == "Select Page" and was != q["option"] and STATE.get("rot"):
            STATE["rot"], STATE["rotrow"], STATE["rothold"] = False, 0, False
        # Showing leaving Effects ends the effect playlist (set_fx_controls).
        if e["name"] == "Select Page" and q["option"] != "Effects":
            STATE["fxlist"] = 0
        # The Home Assistant select: a name plays it, None stops it.
        if e["name"] == "Effect playlist":
            names = [pl["n"] for pl in STATE["fxlists"]]
            fx_play(names.index(q["option"]) + 1 if q["option"] in names else 0)
        elif e["name"] == "Effect" and was != q["option"]:
            STATE["fxlist"] = 0  # a hand pick stops the effect playlist
        elif e["name"] == "Effect Palette" and was != q["option"]:
            STATE["fxlist"] = 0
    elif domain == "text":
        # ESPHome answers 200 and drops a value over max_length bytes (text_call.cpp).
        if len(q.get("value", "").encode()) > e["max_length"]:
            return True
        e["state"] = e["value"] = q.get("value", "")
    elif domain == "button" and e["name"] == "Clear WizMote Pairing":
        WIZMOTE["mac"] = ""
        wizmote_status()
        return True
    else:
        return True
    PUSHED.append(copy.deepcopy(e))
    # on_turn_on and on_turn_off update WizMote Status after the switch's own state.
    if e["name"] == "WizMote Auto-Discovery":
        wizmote_status()
    # fx_changed_(): Home Assistant's Effect playlist select follows a start or stop.
    if domain in ("select", "number"):
        state_doc()
    return True

def send_pushed(write, sent):
    """Writes the changes in PUSHED after the first `sent` to an open stream and
    returns how many have gone out now. Counted as they are written: a post that
    lands during the writes goes out on the next call, not never."""
    for e in PUSHED[sent:]:
        if e is not None:  # a reset blanks what came before it
            write(("event: state\ndata: " + json.dumps(state_event(e)) + "\n\n").encode())
        sent += 1
    return sent

STATE = copy.deepcopy(INITIAL)
FAIL = set()
# The /gameday/screen size: 128x64 unless the reset body asks for another layout.
SCREEN = {"w": 128, "h": 64}
# MOCK_TEXT_BOARD=1 (the page tests): the Scoreboard sends no picture unless the
# reset body has "picture", so the page draws the game itself, as it does until
# the first picture is in.
TEXT_BOARD = os.environ.get("MOCK_TEXT_BOARD") == "1"
PICTURE = [False]
# The other panels this one has heard from, for GET /gameday/panels.
PANELS = []
# panels_near.h origin_at_home, near enough for the tests' addresses.
HOME_ORIGIN = re.compile(r"http://((127|10|192\.168|169\.254|172\.(1[6-9]|2\d|3[01]))(\.\d+){1,3}|[a-z0-9-]+(\.(local|lan|home|home\.arpa|internal))?)(:\d+)?")
# Until when (time.time()) the panel is restarting under fail "nosave_restart".
DOWN_UNTIL = [0.0]
# The reset's "hang": requests whose address starts with it are never answered.
HANG = [""]
LOG = []

# The reset's "serial": the panel's web server, which runs one handler at a
# time (ESP-IDF httpd, one task) on 7 sockets (WEB_SERVER_MAX_OPEN_SOCKETS,
# ESPHome 2026.11 web_server_idf). "ms" is how long each answer takes; 0 is off,
# and every request is answered at once on its own thread. The test hooks
# (/_...) are never held. Every handler thread reads and writes CONNS, the
# records in it and SERVED under CONNS_LOCK; SERIAL_LOCK is the one handler.
SERIAL = {"ms": 0}
SERIAL_MS_DEFAULT = 100
SOCKETS_MAX = 7
SERIAL_LOCK = threading.Lock()
CONNS_LOCK = threading.Lock()
# Open connections: {"sock", "used", "busy", "dropped"}. "used" is httpd's LRU
# counter: set when the connection opens, moved on when an answer goes out, and
# kept moving on a live event stream (AsyncEventSourceResponse::refresh_lru_).
CONNS = []
USED = [0]
# The addresses answered since the reset, in the order they went out.
SERVED = []


def conn_open(sock):
    """Counts a connection in; past 7 the least recently used one not being answered is closed, as httpd's lru_purge does."""
    with CONNS_LOCK:
        if len(CONNS) >= SOCKETS_MAX:
            idle = [c for c in CONNS if not c["busy"]]
            if idle:
                old = min(idle, key=lambda c: c["used"])
                old["dropped"] = True
                CONNS.remove(old)
                try:
                    old["sock"].shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        c = {"sock": sock, "used": USED[0], "busy": False, "dropped": False}
        CONNS.append(c)
        return c


def conn_used(c, busy=False):
    with CONNS_LOCK:
        USED[0] += 1
        c["used"] = USED[0]
        c["busy"] = busy


def conn_close(c):
    with CONNS_LOCK:
        if c in CONNS:
            CONNS.remove(c)


REPORT_INITIAL = json.loads((REPO / "tests/fixtures/report/report-waveshare.json").read_text())
REPORT = copy.deepcopy(REPORT_INITIAL)
# The saved Wi-Fi networks as GET /gameday/wifi lists them, the one tried first
# first. None: firmware without the list.
WIFI_INITIAL = [{"ssid": "Home", "connected": True}, {"ssid": "iPhone", "connected": False}]
# "move_reads": how many GETs after a forget's move list no network connected,
# and "join_in" how many are left (0: the next network shows connected).
WIFI = {"list": copy.deepcopy(WIFI_INITIAL), "failed": None, "scanned": False, "move_reads": 0, "join_in": 0}
# The networks the mock panel's scans see, and the ones a switch can't join.
WIFI_NEARBY = {"Home", "iPhone", "Cabin", "Attic"}
# What a scan finds, as GET /gameday/wifi lists it under "nearby" (strongest
# first) once a POST scan=1 has run.
WIFI_SCAN = [{"ssid": "Home", "rssi": -48}, {"ssid": "Cabin", "rssi": -58}, {"ssid": "Attic", "rssi": -71},
             {"ssid": "Coffee Shop", "rssi": -80, "open": True}, {"ssid": "iPhone", "rssi": -83}]
WIFI_BAD = {"Attic"}
# Live games' own list (the live mask), kept apart from the state's live list,
# which shows every league instead while no favorite is picked.
LIVE_LIST = [[]]


PIC_FILES = {}  # slot (1 to 4) -> the bytes uploaded
PIC_MAX = 64 * 1024


def add_picture(raw):
    """PictureCard::add(): the first free slot, with the checks the page can hit
    in tests (pic_check() itself is in the host tests)."""
    if not raw:
        return 400, {"error": "That file is empty."}
    if len(raw) > PIC_MAX:
        return 400, {"error": "That file is too big; a picture can be up to 64 KB."}
    if raw[:8] == b"\x89PNG\r\n\x1a\n" and raw[12:16] == b"IHDR":
        kind, w, h, frames = "png", int.from_bytes(raw[16:20], "big"), int.from_bytes(raw[20:24], "big"), 1
    elif raw[:6] in (b"GIF87a", b"GIF89a"):
        kind, w, h = "gif", int.from_bytes(raw[6:8], "little"), int.from_bytes(raw[8:10], "little")
        frames = max(1, raw.count(b"\x21\xf9\x04"))
    else:
        return 400, {"error": "Pictures can be PNG or GIF files."}
    if w > 128 or h > 64:
        return 400, {"error": "Pictures can be up to 128 by 64 pixels."}
    free = [s for s in range(1, 5) if s not in PIC_FILES]
    if not free:
        return 400, {"error": "The panel keeps 4 pictures. Delete one to add another."}
    slot = free[0]
    PIC_FILES[slot] = raw
    STATE["pics"] = [p for p in STATE["pics"] if p["s"] != slot] + [
        {"s": slot, "k": kind, "w": w, "h": h, "f": frames, "b": len(raw), "id": 1000 + len(LOG)}]
    STATE["pics"].sort(key=lambda p: p["s"])
    STATE["picroom"] = 0 if len(PIC_FILES) == 4 else PIC_MAX
    return 200, {"ok": True, "slot": slot}


# The picture library (/gameday/library): None is firmware without it (404).
LIB = {"doc": None, "files": {}, "next": 100}
LIB_MAX = 1024 * 1024
LIB_PLAYED = 1 | 2 | 4 | 8 | 16 | 32  # kLibRulesPlayed in media_lib.h: all six rules
LIB_DAYS = [0, 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
PICS = REPO / "tests" / "fixtures" / "pictures"


def lib_reset(conf):
    LIB["files"] = {}
    LIB["next"] = 100
    if conf is None:
        LIB["doc"] = None
        return
    doc = {"present": bool(conf.get("present")), "used": 0, "total": conf.get("total", 12058624) if conf.get("present") else 0,
           "max": LIB_MAX, "w": 128, "h": 64, "frames": conf.get("frames", 1500), "rules": LIB_PLAYED, "items": []}
    LIB["showing"] = 0
    for it in conf.get("items", []) if doc["present"] else []:
        item = {"id": LIB["next"], "n": "Picture", "k": "gif", "w": 128, "h": 64, "f": 4, "b": 0, "ms": 400,
                "r": 1, "m": 0, "d": 0, "t": 0}
        item.update(it)
        raw = (PICS / ("box_d2.gif" if item["k"] == "gif" else "blue.png")).read_bytes()
        item["b"] = len(raw)
        LIB["files"][item["id"]] = raw
        LIB["next"] = max(LIB["next"], item["id"]) + 1
        doc["items"].append(item)
    LIB["doc"] = doc
    lib_used()


def lib_used():
    LIB["doc"]["used"] = sum(len(v) for v in LIB["files"].values())


def lib_rules(item, q):
    """The fields a set carries, checked as the panel would (lib_change, lib_set_name)."""
    if "r" in q:
        if not (q["r"].isascii() and q["r"].isdigit()) or len(q["r"]) > 3 or int(q["r"]) > 255:
            return "r is a number from 0 to 255"
        r = int(q["r"])
        if r & ~LIB_PLAYED:
            return "This panel's firmware doesn't play that rule. Update the panel first."
        item["r"] = r
    if "m" in q or "d" in q:
        if not all(q.get(k, "").isascii() and q.get(k, "").isdigit() and len(q[k]) <= 3 and int(q[k]) <= 255 for k in "md"):
            return "m and d are a month and a day, as numbers"
        m, d = int(q["m"]), int(q["d"])
        if not (1 <= m <= 12 and 1 <= d <= LIB_DAYS[m]):
            return "That date isn't one. Pick a month and a day in it."
        item["m"], item["d"] = m, d
    if "t" in q:
        if not (q["t"].isascii() and q["t"].isdigit()) or len(q["t"]) > 4:
            return "t is a time of day, in minutes from 0 to 1439"
        if int(q["t"]) > 1439:
            return "That time isn't one. Pick an hour and a minute."
        item["t"] = int(q["t"])
    if item.get("r", 0) & 16 and not item.get("d"):
        return "Pick a date for On a date."
    if "name" in q:
        name = q["name"].replace('"', "").replace("\\", "").strip()
        item["n"] = name.encode()[:31].decode("utf-8", "ignore") or "Picture"
    return ""


def lib_add(raw, q):
    doc = LIB["doc"]
    if not raw:
        return 400, {"error": "That file is empty."}
    if len(raw) > LIB_MAX:
        return 400, {"error": "That file is too big; a picture can be up to 1024 KB."}
    if raw[:8] == b"\x89PNG\r\n\x1a\n" and raw[12:16] == b"IHDR":
        kind, w, h, frames, ms = "png", int.from_bytes(raw[16:20], "big"), int.from_bytes(raw[20:24], "big"), 1, 0
    elif raw[:6] in (b"GIF87a", b"GIF89a"):
        kind, w, h = "gif", int.from_bytes(raw[6:8], "little"), int.from_bytes(raw[8:10], "little")
        delays = [raw[i + 4] | raw[i + 5] << 8 for i in range(len(raw) - 6) if raw[i:i + 3] == b"\x21\xf9\x04"]
        frames = max(1, len(delays))
        ms = sum(100 if d <= 1 else d * 10 for d in delays) if frames > 1 else 0
    else:
        return 400, {"error": "Pictures can be PNG or GIF files."}
    if w > doc["w"] or h > doc["h"]:
        return 400, {"error": "Pictures can be up to 128 by 64 pixels."}
    if doc["used"] + len(raw) > doc["total"]:
        return 400, {"error": "The library has no room for that file. Delete a picture or two first."}
    item = {"id": LIB["next"], "n": "Picture", "k": kind, "w": w, "h": h, "f": frames, "b": len(raw), "ms": ms,
            "r": 1, "m": 0, "d": 0, "t": 0}
    why = lib_rules(item, {"name": q["name"]} if "name" in q else {})
    if why:
        return 400, {"error": why}
    LIB["next"] += 1
    LIB["files"][item["id"]] = raw
    doc["items"].append(item)
    lib_used()
    return 200, {"ok": True, "id": item["id"]}


def lib_post(raw, q):
    doc = LIB["doc"]
    if not doc["present"]:
        return 404, {"error": "This panel has no room set aside for a picture library."}
    if "delete" in q:
        ids = {atoi(x) for x in q["delete"].split(",")}
        before = len(doc["items"])
        doc["items"] = [it for it in doc["items"] if it["id"] not in ids]
        for i in ids:
            LIB["files"].pop(i, None)
        if LIB["showing"] in ids:
            LIB["showing"] = 0
        lib_used()
        return 200, {"ok": True, "deleted": before - len(doc["items"])}
    for verb in ("set", "play"):
        if verb in q:
            item = next((it for it in doc["items"] if it["id"] == atoi(q[verb])), None)
            if item is None:
                return 404, {"error": "no picture there"}
            if verb == "play":
                LIB["showing"] = item["id"]
                return 200, {"ok": True}
            trial = dict(item)
            why = lib_rules(trial, {k: v for k, v in q.items() if k != "set"})
            if why:
                return 400, {"error": why}
            item.update(trial)
            return 200, {"ok": True}
    return lib_add(raw, q)


# The adsb.lol key and the weather source's the page set: kept here, never in the state (set_key_secret).
FL_KEY = [""]
WX_KEYS = {}  # by source: one is never sent to another
TEAM_WORD = [""]


def reset_state(overrides):
    keep_reset()
    PIC_FILES.clear()
    FAV_NAMES.clear()
    STATE.clear()
    STATE.update(copy.deepcopy(INITIAL))
    STATE.update(overrides)
    FL_KEY[0] = STATE.pop("flkey", "")
    if FL_KEY[0]:
        STATE["flkey_set"] = True
    WX_KEYS.clear()
    if "wxkey" in STATE:
        WX_KEYS[STATE["wxsrc"]] = STATE.pop("wxkey")
        STATE["wxkey_set"] = bool(WX_KEYS.get(STATE["wxsrc"]))
    TEAM_WORD[0] = STATE.pop("teamword", "")
    if TEAM_WORD[0]:
        STATE["teamword_set"] = True
    # A null override drops the key, like firmware that doesn't send it.
    for k in [k for k, v in STATE.items() if v is None]:
        del STATE[k]
    LIVE_LIST[0] = [] if STATE.get("live_auto", True) else list(STATE.get("live", []))


def atoi(v):
    m = re.match(r"\s*[+-]?\d+", v)
    return int(m.group()) if m else 0


def whole_int(v):
    # set_request.h parse_whole_int: an optional minus and up to six digits, nothing else
    return re.fullmatch(r"-?[0-9]{1,6}", v) is not None


def clamp(v, lo, hi):
    return min(LIMITS[hi], max(LIMITS[lo], v))


# Switch every's steps under a minute (startup.h kRotateSecondSteps).
ROTATE_SECOND_STEPS = tuple(int(n) for n in re.findall(r"\d+", re.search(
    r"kRotateSecondSteps\[\] = \{(.*?)\};", (REPO / "components/gameday/startup.h").read_text(encoding="utf-8")).group(1)))


def snap_rotate_seconds(v):
    # startup.h snap_rotate_seconds: the nearest step under a minute, whole minutes from there
    if v >= 60:
        return clamp(v // 60 + (1 if v % 60 >= 30 else 0), "kRotateMinMinutes", "kRotateMaxMinutes") * 60
    if v > ROTATE_SECOND_STEPS[-1] and 60 - v <= v - ROTATE_SECOND_STEPS[-1]:
        return 60
    return min(reversed(ROTATE_SECOND_STEPS), key=lambda s: abs(v - s))


def set_rotate_seconds(v):
    # set_rotate_seconds: under a minute the minutes read 1, for firmware without the seconds
    STATE["rotsec"] = v
    STATE["rotate"] = v // 60 if v >= 60 else LIMITS["kRotateMinMinutes"]


# message.h's emoji(): left out of a message rather than drawn as '?'.
EMOJI = re.compile("[\U0001F000-\U0001FAFF\u2600-\u27BF\u2B00-\u2BFF\uFE00-\uFE0F\u200D\u20E3\U000E0000-\U000E007F]")


# Keep score's games: key, to, win by, the bags each side throws in a round, serve, minutes.
KEEP_GAMES = [(k, int(to), int(by), int(bags), serve == "true", int(mins)) for k, to, by, bags, serve, mins in re.findall(
    r'\{"(\w+)",\s*"[^"]*",\s*"[^"]*",\s*(\d+),\s*(\d+),\s*(\d+),\s*(true|false),\s*(\d+)\}',
    (REPO / "components/gameday/keep_score.h").read_text(encoding="utf-8"))]
KEEP_HIST, KEEP_UNDO = 48, 24  # kKeepHistMax, kKeepUndoMax
KEEP = {}
# What Undo gives back; names, colors and the clock stay as they are.
KEEP_SCORE = ("score", "round", "hole", "wins", "round_n", "over", "winner", "serve", "hist")


def keep_reset():
    KEEP.clear()
    KEEP.update(on=False, game=KEEP_GAMES[0], to=0, by=1, mins=0, score=[0, 0], round=[0, 0], hole=[0, 0], wins=[0, 0],
                round_n=1, over=False, winner=0, serve=0, name=["Home", "Away"], rgb=["E8303A", "2F7BFF"], title="",
                clock=-1, since=None, hist=[], undo=[])


keep_reset()


def keep_clock():
    k = KEEP
    ran = int(time.time() - k["since"]) if k["since"] is not None else 0
    return k["clock"] if k["clock"] < 0 else max(0, k["clock"] - ran) if k["mins"] else min(5999, k["clock"] + ran)


def keep_server():
    k = KEEP
    total, close = sum(k["score"]), 2 * (k["to"] - 1)
    deuce = k["to"] > 0 and min(k["score"]) >= k["to"] - 1
    return (k["serve"] + (close // 2 + total - close if deuce else total // 2)) % 2


def keep_undo_next():
    k = KEEP
    if k["undo"]:
        return k["undo"][-1][0]
    if k["game"][3] and k["hist"] and not any(k["round"]):
        return "round"
    return "point" if k["over"] and not k["game"][3] else ""


def keep_tick():
    """keep_tick() in keep_score.h: the clock ran out."""
    if KEEP["since"] is not None and KEEP["mins"] and keep_clock() == 0:
        keep_stop()
        keep_check()


def keep_wait(secs):
    """A running clock, that much later."""
    if KEEP["since"] is not None:
        KEEP["since"] -= secs
    keep_tick()


def keep_doc():
    k = KEEP
    keep_tick()
    return {"on": k["on"], "game": k["game"][0], "title": k["title"], "to": k["to"], "by": k["by"], "mins": k["mins"],
            "bags": k["game"][3], "round": k["round_n"], "undo": keep_undo_next(), "over": k["over"],
            "winner": k["winner"] if k["over"] else -1,
            "serve": keep_server() if k["game"][4] and not k["over"] else -1,
            "clock": keep_clock(), "running": k["since"] is not None,
            "sides": [{"name": k["name"][i], "rgb": k["rgb"][i], "score": k["score"][i], "round": k["round"][i],
                       "hole": k["hole"][i], "wins": k["wins"][i]} for i in (0, 1)],
            "first": k["round_n"] - len(k["hist"]), "hist": k["hist"]}


def keep_stop():
    KEEP["clock"], KEEP["since"] = keep_clock(), None


def keep_buzzer():
    return KEEP["mins"] > 0 and KEEP["clock"] == 0 and KEEP["since"] is None


def keep_unwin():
    KEEP["over"] = False
    KEEP["wins"][KEEP["winner"]] -= 1


def keep_net(row, sign):
    k = KEEP
    net = row[0] - row[1]
    side = 0 if net > 0 else 1
    score = k["score"][side] + sign * abs(net)
    k["score"][side] = min(199, max(0, score))
    if score > 199:
        k["hist"] = []


def keep_round_back():
    k = KEEP
    if not k["game"][3] or not k["hist"] or any(k["round"]):
        return False
    if k["over"]:
        keep_unwin()
    row = k["hist"].pop()
    keep_net(row, -1)
    k.update(round=row[:2], hole=row[2:], round_n=max(1, k["round_n"] - 1))
    return True


def keep_check():
    k = KEEP
    lead = 0 if k["score"][0] > k["score"][1] else 1
    ahead = k["score"][lead] - k["score"][1 - lead]
    if k["over"] or ahead == 0 or not (k["to"] and k["score"][lead] >= k["to"] and ahead >= k["by"]
                                      or keep_buzzer() and not any(k["round"])):
        return
    keep_stop()
    k["over"], k["winner"] = True, lead
    k["wins"][lead] += 1


def keep_new():
    k = KEEP
    k.update(score=[0, 0], round=[0, 0], hole=[0, 0], hist=[], round_n=1, over=False, serve=1 - k["serve"], since=None)
    k["clock"] = k["mins"] * 60 if k["mins"] else 0 if k["clock"] >= 0 else -1


def keep_add(side, n):
    k = KEEP
    bags = k["game"][3]
    if bags:
        if n < 0 and not k["round"][side]:
            keep_round_back()
            return
        p = k["round"][side] = min(bags * 3, max(0, k["round"][side] + n))
        k["hole"][side] = min(p // 3, max(k["hole"][side], (p - bags + 1) // 2 if p > bags else 0))
        return
    if k["over"]:
        keep_unwin()
    k["score"][side] = min(199, max(0, k["score"][side] + n))
    keep_check()


def keep_swap():
    k = KEEP
    for a in ("score", "round", "hole", "wins", "name", "rgb"):
        k[a].reverse()
    k["hist"] = [[b, a, d, c] for a, b, c, d in k["hist"]]
    k["winner"], k["serve"] = 1 - k["winner"], 1 - k["serve"]


def keep_undo():
    k, did = KEEP, keep_undo_next()
    if not did:
        return False
    if not k["undo"]:
        if did == "round":
            return keep_round_back()
        keep_add(k["winner"], -1)
        return True
    _, was, clock = k["undo"].pop()
    if did == "swap":
        keep_swap()
        return True
    if did == "new":
        k.update(clock=clock, since=None)
    k.update(copy.deepcopy(was))
    return True


def keep_request(q):
    """keep_request() and what it calls in keep_score.h: None, or why not."""
    keep_tick()  # the panel's loop has, before a request gets here
    k, act = KEEP, q.get("do", "")
    q = {a: v for a, v in q.items() if v != ""}

    def whole(a, lo, hi, default=None):
        if a not in q:
            return default
        return int(q[a]) if re.fullmatch(r"-?[0-9]{1,4}", q[a]) and lo <= int(q[a]) <= hi else None

    if not act:
        return "do is required"
    rgb = {i: q[a].lstrip("#").upper() for i, a in enumerate(("lc", "rc")) if a in q}
    if any(not re.fullmatch("[0-9A-F]{6}", c) for c in rgb.values()):
        return "A color is six hex digits, like E8303A."
    was, was_clock, did = copy.deepcopy({a: k[a] for a in KEEP_SCORE}), keep_clock(), ""
    if act == "start":
        if k["on"] and q.get("idle") == "1":
            return "A game is on already."
        game = next((g for g in KEEP_GAMES if g[0] == q.get("game", k["game"][0])), None)
        if game is None:
            return "This panel doesn't know that game."
        to, by, mins = whole("to", 0, 99, game[1]), whole("by", 1, 2, game[2]), whole("mins", 0, 99, game[5])
        if to is None:
            return "A game goes to 1 to 99 points, or 0 for no end."
        if by is None:
            return "Win by 1 or 2."
        if mins is None:
            return "The clock counts down from 1 to 99 minutes, or 0 for no clock."
        k.update(on=True, game=game, to=to, by=by, mins=mins, wins=[0, 0], serve=1, clock=-1, undo=[])
        keep_new()
    elif act != "names":
        if not k["on"]:
            return "Start a game first."
        side, n = whole("side", 0, 1), whole("n", -9, 9)
        if act in ("add", "serve", "bag") and side is None:
            return "side is 0 or 1."
        at, on = whole("at", 1, 99), whole("on", 0, 1)
        if "at" in q and at is None:
            return "at is a round, 1 to 99."
        if "on" in q and on is None:
            return "on is 1 or 0."
        on = None if on is None else on == 1
        if act == "add":
            if not n:
                return "n is 1 to 9, or -1 to -9 to take points back."
            if k["over"] and n > 0 and (k["game"][3] or not keep_buzzer()):
                return "This game is over. Start the next one, or take the last point back."
            keep_add(side, n)
            did = "point"
        elif act == "bag":
            hole = whole("hole", 0, 1)
            if not k["game"][3] or hole is None or n not in (1, -1):
                return "A bag is hole=1 or 0, and n=1 or -1."
            if k["over"]:
                return "This game is over. Start the next one, or undo the last round."
            board = k["round"][side] - 3 * k["hole"][side]
            if n > 0 and k["hole"][side] + board >= k["game"][3]:
                return "That's both shoes." if k["game"][3] == 2 else "That's all 4 bags."
            if n > 0 or (k["hole"][side] if hole else board):
                k["hole"][side] += n * hole
                k["round"][side] += n * (3 if hole else 1)
            did = "bag"
        elif act == "fix":
            rows = [re.fullmatch(r"([0-9]{1,2}),([0-9])", q.get(a, "")) for a in ("l", "r")]
            rows = [tuple(int(x) for x in m.groups()) if m else None for m in rows]
            if "at" not in q or any(m is None or m[1] * 3 > m[0] or m[0] - 2 * m[1] > k["game"][3] for m in rows):
                return "That isn't a round this game can have."
            i = at - (k["round_n"] - len(k["hist"]))
            if not 0 <= i < len(k["hist"]):
                return "The panel doesn't have that round any more."
            if k["over"]:
                keep_unwin()
            keep_net(k["hist"][i], -1)
            k["hist"][i] = [rows[0][0], rows[1][0], rows[0][1], rows[1][1]]
            keep_net(k["hist"][i], 1)
            keep_check()
            did = "fix"
        elif act == "serve":
            k["serve"] ^= keep_server() != side
        elif act == "round":
            if k["game"][3] and not k["over"] and at in (None, k["round_n"]):
                row = k["round"] + k["hole"]
                k["hist"] = (k["hist"] + [row])[-KEEP_HIST:] if k["round_n"] < 99 else []
                k.update(round=[0, 0], hole=[0, 0], round_n=min(99, k["round_n"] + 1))
                keep_net(row, 1)
                keep_check()
            did = "round"
        elif act == "undo":
            if not keep_undo():
                return "There's nothing to undo."
        elif act == "clock":
            if on == (k["since"] is not None):
                pass
            elif k["since"] is not None:
                keep_stop()
            elif not k["over"]:
                k["clock"] = max(0, k["clock"])
                if not k["mins"] or k["clock"]:
                    k["since"] = time.time()
        elif act == "reset":
            k.update(since=None, clock=k["mins"] * 60 if k["mins"] else min(0, k["clock"]))
        elif act == "new":
            fresh = k["round_n"] == 1 and not any(k["score"] + k["round"]) and k["clock"] in (-1, k["mins"] * 60)
            if k["over"] or k["since"] is not None or not fresh:
                keep_new()
                k["undo"].append(("new", was, was_clock))
        elif act == "swap":
            keep_swap()
            k["undo"].append(("swap", was, was_clock))
        elif act == "end":
            keep_stop()
            k["on"] = False
        else:
            return "unknown do"
        if did and any(was[a] != k[a] for a in KEEP_SCORE):
            k["undo"].append((did, was, was_clock))
        del k["undo"][:-KEEP_UNDO]
    clean = lambda a, most: "".join(c for c in q.get(a, "") if " " <= c <= "~").lstrip(" ")[:most].rstrip(" ")
    for i, a in enumerate(("left", "right")):
        k["name"][i] = clean(a, 10) or k["name"][i]
        k["rgb"][i] = rgb.get(i, k["rgb"][i])
    if "title" in q:
        k["title"] = "" if q["title"] == "-" else clean("title", 12)
    STATE["keep"] = {"on": k["on"]}
    return None


def message_clean(v, cap, lines):
    """message_clean() in components/gameday/message.h."""
    v = EMOJI.sub("", v).replace("\t", " ")
    v = "".join(c for c in v if c == "\n" or (ord(c) >= 0x20 and ord(c) != 0x7F))
    out = ("\n" if lines else " ").join(ln.strip(" ") for ln in v.split("\n") if ln.strip(" "))
    out = re.sub(r"(?<=[ \n]) +", "", out)
    raw = out.encode("utf-8")
    if len(raw) > cap:
        out = raw[:cap].decode("utf-8", "ignore").rstrip(" \n")
    return out


# What something else on the mock's network has: refused as an address.
ADDR_TAKEN = ("printer",)


def addr_clean(v):
    """addr_clean() in components/gameday/own_address.h."""
    v = v.strip(" \t")
    v = "".join(chr(ord(c) + 32) if "A" <= c <= "Z" else c for c in v)
    return v[:-len(".local")] if v.endswith(".local") else v


def addr_ok(v):
    """addr_ok() in components/gameday/own_address.h."""
    return (re.fullmatch(r"[a-z0-9]([a-z0-9-]*[a-z0-9])?", v) is not None and len(v) <= LIMITS["kAddrMax"]
            and re.fullmatch(r"gameday-[0-9a-f]{6}", v) is None)


def addr_want(name):
    """The panel's own address, as if the network answered at once."""
    if "addrnosave" in FAIL and name != STATE["addr"]:  # the flash refuses the write
        STATE["addr_try"], STATE["addr_note"] = name, "unsaved"
        return
    if "addrwait" in FAIL and name:  # and one that never gets as far as answering to it
        STATE["addr"], STATE["addr_try"], STATE["addr_note"] = name, "", "checking"
        return
    if "addrcheck" in FAIL and name:
        STATE["addr_try"], STATE["addr_note"] = name, "checking"
        return
    taken = name in ADDR_TAKEN
    STATE["addr_try"], STATE["addr_note"] = (name, "taken") if taken else ("", "")
    if not taken:
        STATE["addr"] = "" if name == STATE["name"] else name


def msg_url_ok(v):
    """msg_url_ok() in components/gameday/message.h."""
    if not v:
        return True
    rest = v[7:] if v.startswith("http://") else v[8:] if v.startswith("https://") else ""
    return len(v) <= LIMITS["kMsgUrlMax"] and bool(rest) and all(0x20 < ord(c) < 0x7F for c in v)


def hook_url_ok(v):
    """hook_url_ok() in components/gameday/hook.h: plain http only."""
    if not v:
        return True
    if len(v) > LIMITS["kHookUrlMax"] or not v.startswith("http://") or len(v) == 7 or v[7] in ":/?#":
        return False
    return all(0x20 < ord(c) < 0x7F for c in v)


def parse_team_ref(v):
    """parse_team_ref() plus known_team(): (league, id) of a team in teams.h, else None."""
    lg, colon, tid = v.partition(":")
    m = re.match(r"\s*\d+", tid)
    ref = (lg, int(m.group())) if colon and lg in LEAGUES and m else None
    return ref if ref in TEAMS or (ref and athlete_league(lg) and ref[1] > 0) else None


def athlete_name_clean(v):
    """fav_names.h athlete_name_clean(): one line, no list separators, 23 bytes at most."""
    return message_clean(v.replace(",", "").replace(";", "").replace("�", ""), 23, False)


def timezone_index(v):
    if v.isdigit():
        return int(v) if int(v) < len(TZ_ROWS) else -1
    return next((i for i, (name, _posix, iana) in enumerate(TZ_ROWS) if v in (name, iana)), -1) if v else -1


def counts(t):
    """fav_counts(): a team there and not button-only (playlists.h)."""
    return bool(t) and not t.get("btn")


def live_auto_leagues():
    """live_leagues() with a mask of 0: the favorites' leagues,
    no_team_leagues() with none."""
    used = {t["l"] for t in STATE["favs"] if counts(t)}
    return [lg for lg in GAME_LEAGUES if lg in used] or list(NO_TEAM_LEAGUES)


def no_team_default():
    """set_request.h no_team_default(): Favorites with none set."""
    return STATE["mode"] == 4 and not any(counts(t) and t["l"] in GAME_LEAGUES for t in STATE["favs"])


def sport_rows():
    """sport_rows_(): a row per sport among the favorites, with two sports or more."""
    have = {LEAGUE_SPORT.get(t["l"]) for t in STATE["favs"] if counts(t)}
    rows = [k for k in SPORT_KEYS if k in have and k not in LEADERBOARD_SPORTS]
    return rows if len(rows) >= 2 else []


def tourney_keys():
    """The tournament rows offered now (tourney.h tourney_window()), by key."""
    return [t["k"] for t in STATE.get("tourneys") or []]


def state_doc():
    """rebuild_state_() works the leagues out each time: no_team_leagues() with
    no favorite picked, else the auto leagues from the favorites.
    The sport rows come from the favorites too."""
    if "sport" in STATE:
        STATE["sports"] = sport_rows()
        if STATE["sport"] not in STATE["sports"]:
            STATE["sport"] = ""
    # A tournament row no longer offered stops.
    if STATE.get("tourney") and STATE["tourney"] not in tourney_keys():
        STATE["tourney"] = ""
    if no_team_default():
        STATE["live"] = list(NO_TEAM_LEAGUES)
    elif STATE.get("live_auto"):
        STATE["live"] = live_auto_leagues()
    else:
        STATE["live"] = list(LIVE_LIST[0])
    if "cards" in STATE:
        on = cards_on()
        STATE["cards"] = []
        for cid, name, _default, hint in CARDS:
            STATE["cards"].append({"id": cid, "name": name, "on": on[cid], "ok": card_ok(cid), "hint": hint})
    STATE["lists"] = [norm_list(pl) for pl in STATE["lists"]]
    STATE.setdefault("sched", 0)
    if "fxlists" in STATE:
        # fx_changed_(): Home Assistant's select follows the playlists and the one playing.
        sel = entity("Effect playlist")
        names = [pl["n"] for pl in STATE["fxlists"]]
        playing = names[STATE["fxlist"] - 1] if 0 < STATE.get("fxlist", 0) <= len(names) else "None"
        if sel["option"] != ["None"] + names or sel["value"] != playing:
            sel["option"], sel["state"], sel["value"] = ["None"] + names, playing, playing
            PUSHED.append(copy.deepcopy(sel))
    # No remote presses here: no button is ever in use.
    STATE.setdefault("held", 0)
    STATE.setdefault("live_only", "")
    STATE["remote"] = [{"v": b.get("v", "fav"), "gone": remote_gone(i + 1, b.get("v", "fav"))}
                       for i, b in enumerate((STATE.get("remote") or [{}] * 4)[:4])]
    if "wxpage" in STATE:
        light = next(e for e in ENTITIES if e["domain"] == "light")
        STATE["wxpage"] = entity("Select Page")["value"] == "Weather" and light["state"] == "ON"
    if "fl" in STATE:
        # The weather town is home; the distance in the weather's units (auto is miles for these Texas towns).
        fl = STATE["fl"]
        step = STATE.get("flrad", FL_RADIUS_DEFAULT)
        km = STATE.get("wxunit") == 2
        fl["radius"] = f"{FL_RADIUS_KM[step]} km" if km else f"{FL_RADIUS_MI[step]} mi"
        fl["place"] = (STATE.get("wx") or {}).get("place", "")
        fl["src"] = "receiver" if STATE.get("flrx") else "adsblol"
        # It reads only while Flights is up on a lit screen. The first read
        # finds the planes near the Coppell fixture (flights_adsblol_point_dfw25.json):
        # 11 within the distance, 8 of them on the card's list. A test that
        # sets read_s or err keeps them.
        light = next(e for e in ENTITIES if e["domain"] == "light")
        fl["on"] = entity("Select Page")["value"] == "Flights" and light["state"] == "ON"
        if fl["on"] and fl["place"] and fl["read_s"] < 0 and fl["err"] == "none":
            fl.update(n=8, heard=11, read_s=20)
        elif not fl["on"] and fl["read_s"] < 0:
            fl.update(n=0, heard=0)
    f1 = STATE.get("f1")
    if f1 is not None:
        # Up on a lit screen it reads the Qatar race from the recording
        # (tests/fixtures/f1): lap 34, the track map on screen. A test that
        # sets gp, read_s or fails keeps its own.
        light = next(e for e in ENTITIES if e["domain"] == "light")
        f1["on"] = board_has("f1", light)
        if f1["on"] and not f1["gp"] and f1["read_s"] < 0 and f1["fails"] == 0:
            f1.update(gp="QATAR GRAND PRIX", session="RACE", lap=34, cars=22, read_s=4,
                      scene=STATE["f1scenes"].split(",")[0], drivers=list(F1_DRIVERS + tuple(c for c in F1_GRID if c not in F1_DRIVERS)))
    gp = STATE.get("golfpage")
    if gp is not None:
        light = next(e for e in ENTITIES if e["domain"] == "light")
        gp["on"] = board_has("golf", light)
        gp["scene"] = STATE["golfscenes"].split(",")[0] if gp["on"] else ""
        # golf_settings.h golf_look_now: the pick, or the screen's
        if "golflook" in STATE:
            gp["look"] = STATE["golflook"] or (2 if STATE.get("panels", 1) >= 4 or STATE.get("rows", 1) > 1 else 1)
        else:
            gp.pop("look", None)
    ufc = STATE.get("ufc")
    if ufc is not None:
        light = next(e for e in ENTITIES if e["domain"] == "light")
        was = ufc["on"]
        ufc["on"] = board_has("ufc", light)
        # Coming up on a lit screen it reads the 12/5/2026 card from the
        # recording (tests/fixtures/ufc/card_main_r3.json): the main event in
        # round 3 with 2:17 left. A test that sets ufc with on keeps its own.
        if ufc["on"] and not was and not ufc["card"] and ufc["read_s"] < 0 and ufc["fails"] == 0:
            ufc.update(card="UFC FIGHT NIGHT: ADESANYA VS KOPYLOV", bouts=14, red="ADESANYA", blue="KOPYLOV",
                       state="live", round=3, clock=137, read_s=6)
    return STATE


def favorites_mode(s):
    """favorites_mode_(): Favorite teams with a favorite set and no sport
    playlist or tournament row playing (sport_list_())."""
    if s["mode"] != 4 or not any(counts(t) for t in s["favs"]) or s.get("tourney"):
        return False
    pl = s["lists"][s["list"] - 1] if 0 < s.get("list", 0) <= len(s["lists"]) else None
    return not (pl and pl.get("lg"))


def state_view():
    """GET /gameday/state: rebuild_state_() writes shown and locked only in
    Favorite teams mode, though next lists the team's upcoming games in every mode."""
    s = state_doc()
    if favorites_mode(s):
        return s
    return {k: v for k, v in s.items() if k not in ("shown", "locked")}


# Which of F1, Golf, UFC and two or four games the Scoreboard has up
# (sport_turn.h), "" for the board itself: the firmware works it out from
# what's on; here a test sets it with POST /_sportup?s=f1|golf|ufc|games (s=
# for none).
SPORT_UP = [""]
SPORTS_UP = ("f1", "golf", "ufc", "games")


def board_has(sport, light):
    return SPORT_UP[0] == sport and entity("Select Page")["value"] == "Scoreboard" and light["state"] == "ON"


# The golf tours in kLeagues order: PGA, LPGA, DP World Tour.
GOLF_TOURS = tuple(lg for lg in LEAGUES if LEAGUE_SPORT[lg] == "golf")


def parse_leaderboards(v):
    """leaderboards.h parse_leaderboards(): (on, named sports, skipped) from
    "golf:pga,lpga;racing:"; a sport or league this firmware lacks is skipped."""
    on, named, skipped = {}, set(), []
    for part in v.split(";"):
        if not part:
            continue
        sport, colon, keys = part.partition(":")
        if not colon or sport not in LEADERBOARD_SPORTS:
            skipped.append(sport)
            continue
        named.add(sport)
        on[sport] = set()
        for key in keys.split(","):
            if not key:
                continue
            if LEAGUE_SPORT.get(key) == sport:
                on[sport].add(key)
            else:
                skipped.append(f"{sport}:{key}")
    return on, named, skipped


def leaderboards_text(on):
    """leaderboards.h leaderboards_text(): every leaderboard sport, its leagues in kLeagues order."""
    return ";".join(sport + ":" + ",".join(lg for lg in LEAGUES if lg in on.get(sport, ()))
                    for sport in SPORT_KEYS if sport in LEADERBOARD_SPORTS)


def leaderboards_on():
    return parse_leaderboards(STATE.get("leaderboards", ""))[0]


def fl_text_ok(v):
    """set_request.h fl_text_ok(): printable ASCII with no spaces, at most kFlTextMax bytes."""
    return len(v.encode()) <= LIMITS["kFlTextMax"] and all("!" <= c <= "~" for c in v)


def cards_on():
    """card_on() for each card: its own key for the cards that kept one, else the list."""
    listed = {c["id"]: c["on"] for c in STATE.get("cards", []) if "id" in c}
    key = OWN_SWITCH_CARDS.get
    return {cid: STATE[key(cid)] if key(cid) in STATE else listed.get(cid, default)
            for cid, _name, default, _hint in CARDS}


def card_ok(cid):
    """card_ok_(): the custom countdown needs a day, the message card text or a
    list, Top 25 a college football or men's basketball team (top25_slots_)."""
    if cid == "custom":
        return bool(STATE.get("cddate"))
    if cid == "message":
        return bool(STATE.get("msg") or STATE.get("msgurl"))
    if cid == "picture":
        return bool(STATE.get("pics"))
    if cid == "weather":
        return bool((STATE.get("wx") or {}).get("place"))
    if cid == "top25":
        leagues = {t["l"] for t in STATE["favs"] if counts(t)} | (set(STATE.get("live", [])) if STATE["mode"] == 5 else set())
        return not no_team_default() and bool(leagues & {"ncaa", "mcbb"})
    if cid == "golf":
        # golf_slots_(): a tour picked on the card, or a followed golfer's tour.
        return bool(leaderboards_on().get("golf")) or any(t.get("l") in GOLF_TOURS for t in STATE["favs"] if t)
    return True


def set_cards(v):
    """cards= (cards.h parse_cards): the cards named, on for 1 and off for 0;
    an id this firmware lacks, or a value other than 0 or 1, is left out."""
    on = cards_on()
    for pair in v.split(","):
        cid, _colon, val = pair.partition(":")
        if cid in on and val in ("0", "1"):
            on[cid] = val == "1"
    for cid, key in OWN_SWITCH_CARDS.items():
        if key in STATE:
            STATE[key] = on[cid]
    STATE["cards"] = [{"id": cid, "on": on[cid]} for cid, _name, _default, _hint in CARDS]


def fav_refs():
    return [(t["l"], t["id"]) if t else None for t in STATE["favs"]]


def remap_lists(before):
    """remap_lists_(): each playlist keeps its teams wherever the favorites moved them."""
    after = fav_refs()
    for pl in STATE["lists"]:
        teams = [before[i] for i in pl["f"] if i < len(before) and before[i]]
        pl["f"] = [i for i, r in enumerate(after) if r and r in teams]
    # A sport row the favorites have no row for now stops.
    if STATE.get("sport") and STATE["sport"] not in sport_rows():
        STATE["sport"] = ""


def remote_fx_parse(v):
    """remote_fx_parse(): "Rain,Party,40,200" (after fx:) as the panel writes it back, or None.
    The names are the Effect and Effect Palette entities' options, in any case."""
    parts = v.split(",")
    if len(parts) > 4:
        return None
    parts += [""] * (4 - len(parts))
    effects = entity("Effect")["option"]
    palettes = entity("Effect Palette")["option"]
    effect = next((e for e in effects if e.lower() == parts[0].lower()), None)
    palette = palettes[0] if not parts[1] else next((p for p in palettes if p.lower() == parts[1].lower()), None)
    if effect is None or palette is None:
        return None
    nums = []
    for n in parts[2:]:
        if not n:
            nums.append(128)
        elif re.fullmatch(r"\d{1,3}", n) and int(n) <= 255:
            nums.append(int(n))
        else:
            return None
    return f"fx:{effect},{palette},{nums[0]},{nums[1]}"


def remote_parse(v):
    """remote_parse(): the text of a button's target, canonical, or None when the panel refuses it."""
    if v in ("fav", "all", "live", "none", "scoreboard", "clock", "smartboard", "keep"):
        return v
    if v.startswith("fx:"):
        return remote_fx_parse(v[3:])
    if v.startswith("team:"):
        ref = parse_team_ref(v[5:])
        return f"team:{ref[0]}:{ref[1]}" if ref else None
    if v.startswith("sport:"):
        return v if v[6:] in SPORT_KEYS else None
    if v.startswith("league:"):
        return v if v[7:] in GAME_LEAGUES else None
    if v.startswith("list:") and len(v) > 5:
        return "list:" + v[5:].encode("utf-8")[:16].decode("utf-8", "ignore")
    if v.startswith("fxlist:") and len(v) > 7:
        return "fxlist:" + v[7:].encode("utf-8")[:16].decode("utf-8", "ignore")
    return None


def remote_gone(button, v):
    """remote_resolve().gone: the button's team, playlist or sport row is gone, so it does its default."""
    if v.startswith("team:"):
        ref = parse_team_ref(v[5:])
        return ref not in fav_refs()
    if v.startswith("list:"):
        return v[5:] not in [pl["n"] for pl in STATE["lists"]]
    if v.startswith("sport:"):
        return v[6:] not in sport_rows()
    if v.startswith("fx:"):
        return v[3:].split(",")[0] not in entity("Effect")["option"]
    if v.startswith("fxlist:"):
        # An effect playlist with no effects can't play: gone too.
        return not any(pl["n"] == v[7:] and pl["fx"] for pl in STATE.get("fxlists", []))
    return False


def list_time(v):
    """list_parse_time(): "11:00" -> "HH:MM" as the state writes it, None for anything else."""
    m = re.fullmatch(r"(\d{1,2}):(\d{2})", v)
    if not m or int(m[1]) > 23 or int(m[2]) > 59:
        return None
    return f"{int(m[1]):02d}:{m[2]}"


def norm_list(pl):
    """A playlist with every option the state document writes (a test's override may leave them out)."""
    out = {"n": pl["n"], "f": pl["f"], "days": pl.get("days", ""), "start": pl.get("start", "00:00"),
           "end": pl.get("end", "00:00"), "only": bool(pl.get("only"))}
    if "today" in pl:
        out["today"] = pl["today"]
    out["color"] = pl.get("color", "")
    out["icon"] = pl.get("icon", "")
    # Its sports by league key, in kLeagues order (list_league_token).
    out["lg"] = [lg for lg in LEAGUES if lg in pl.get("lg", [])]
    return out


def list_opt_token(tok, opt):
    """list_opt_token(): one @ token of a playlist's teams into its options."""
    if tok.startswith("@d:"):
        opt["days"] = "".join(d for d in "0123456" if d in tok[3:])
    elif tok.startswith("@t:"):
        start, dash, end = tok[3:].partition("-")
        if dash and list_time(start) and list_time(end):
            opt["start"], opt["end"] = list_time(start), list_time(end)
    elif tok == "@only":
        opt["only"] = True
    elif tok in ("@today:1", "@today:0"):
        opt["today"] = tok == "@today:1"
    elif tok.startswith("@c:"):
        # list_mark_token(): one it doesn't know is no color.
        opt["color"] = tok[3:] if tok[3:] in LIST_COLORS else ""
    elif tok.startswith("@i:"):
        opt["icon"] = tok[3:] if tok[3:] in LIST_ICONS else ""
    elif tok == "@lg":
        # list_league_token(): keep the sports the playlist of this name has.
        opt["keep_lg"] = True
    elif tok.startswith("@lg:"):
        # list_league_token(): a league it doesn't know drops.
        if tok[4:] in LEAGUES and tok[4:] not in opt.setdefault("lg", []):
            opt["lg"].append(tok[4:])


def list_opt_text(pl):
    """list_opt_text(): a playlist's options back as their tokens."""
    pl = norm_list(pl)
    out = ""
    if pl["days"]:
        out += ",@d:" + pl["days"]
        if pl["start"] != pl["end"]:
            out += f",@t:{pl['start']}-{pl['end']}"
    if pl["only"]:
        out += ",@only"
    if "today" in pl:
        out += ",@today:1" if pl["today"] else ",@today:0"
    # list_mark_text(): its color and icon.
    if pl["color"]:
        out += ",@c:" + pl["color"]
    if pl["icon"]:
        out += ",@i:" + pl["icon"]
    # list_leagues_text(): its sports, in kLeagues order.
    for lg in pl["lg"]:
        out += ",@lg:" + lg
    return out


def was_text(e):
    """settings_was(): a playlist's "was" as its '@was:' token."""
    if e.get("was") is None:
        return ""
    return ",@was:" + message_clean(e["was"].replace(";", "").replace("=", ""), LIMITS["kListNameMax"], False)


def list_take_was(body):
    """list_take_was(): the '@was:' off the end of a playlist's text. (the rest, the name or None)."""
    at = body.find("@was:")
    if at < 0 or (at > 0 and body[at - 1] != ","):
        return body, None
    was = body[at + 5:].replace(";", "").replace("=", "")
    return body[:at], message_clean(was, LIMITS["kListNameMax"], False)


def list_renamed(before, after, name):
    """list_renamed() in components/gameday/playlists.h: the new name of a playlist that was
    renamed. after: (name, what it says it was called, None when it doesn't say)."""
    if not name or name not in before or any(n == name for n, _was in after):
        return ""
    for n, was in after:
        if was == name and n not in before:
            return n
    if len(before) != len(after):
        return ""
    to, was = after[before.index(name)]
    says_no = was is not None and (not was or was == to or was in before)
    return "" if says_no or to in before else to


def parse_lists(v, posted):
    """parse_lists() in components/gameday/playlists.h, with list_mask() against the favorites.
    posted gets each one's name and '@was:'."""
    out = []
    for part in v.split(";") if v else []:
        if len(out) >= LIMITS["kListMax"]:
            break
        name, _eq, refs = part.partition("=")
        name = message_clean(name.replace("=", ""), LIMITS["kListNameMax"], False)
        if not name:
            continue
        refs, was = list_take_was(refs)
        posted.append((name, was))
        teams, opt = [], {}
        for r in refs.split(",") if refs else []:
            if r.startswith("@"):
                list_opt_token(r, opt)
                continue
            ref = parse_team_ref(r)
            if ref and ref not in teams and len(teams) < FAV_MAX:
                teams.append(ref)
        if opt.pop("keep_lg", False):
            # list_leagues_after(): the sports of the playlist of that name now.
            had = next((pl.get("lg", []) for pl in STATE["lists"] if pl["n"] == name), [])
            opt["lg"] = list(dict.fromkeys(opt.get("lg", []) + had))
        out.append(norm_list({"n": name, "f": [i for i, r in enumerate(fav_refs()) if r and r in teams], **opt}))
    return out


def fx_options(name):
    return entity(name)["option"]


def fx_wait_step(s):
    """fx_wait_step(): the nearest step, ties to the shorter one."""
    return min(range(len(FX_WAITS)), key=lambda i: (abs(s - FX_WAITS[i]), i))


def fx_byte(v, dflt):
    return int(v) if re.fullmatch(r"\d{1,3}", v) and int(v) <= 255 else dflt


def parse_fx_lists(v, posted):
    """parse_fx_lists() in components/gameday/fx_playlists.h, as the state document
    writes the result: an effect by name, its palette by name, w in seconds."""
    out = []
    for part in v.split(";") if v else []:
        if len(out) >= LIMITS["kFxListMax"]:
            break
        name, _eq, body = part.partition("=")
        name = message_clean(name, LIMITS["kListNameMax"], False)
        # "None" is kFxListStop, Home Assistant's stop choice.
        if not name or name == "None" or any(pl["n"] == name for pl in out):
            continue
        body, was = list_take_was(body)
        posted.append((name, was))
        pl = {"n": name, "shuffle": False, "fx": []}
        for tok in body.split(",") if body else []:
            if tok == "@shuffle":
                pl["shuffle"] = True
                continue
            if not tok or tok[0] == "@" or len(pl["fx"]) >= LIMITS["kFxEntryMax"]:
                continue
            f = (tok.split("|") + [""] * 5)[:5]
            # FxNames: an effect or palette in any case, in the panel's spelling.
            eff = next((e for e in fx_options("Effect") if e.lower() == f[0].lower()), None)
            if eff is None or len(eff.encode()) > LIMITS["kFxEffectNameMax"]:
                continue
            f[0] = eff
            pals = fx_options("Effect Palette")
            pal = next((p for p in pals if p.lower() == f[1].lower()), pals[0]) if f[1] else pals[0]
            w = FX_WAITS[fx_wait_step(int(f[4]))] if whole_int(f[4]) else FX_WAITS[FX_WAIT_DEFAULT]
            pl["fx"].append({"e": f[0], "p": pal, "s": fx_byte(f[2], 128), "i": fx_byte(f[3], 128), "w": w})
        out.append(pl)
    return out


FX_POS = [0]  # FxPlayer.pos: the effect up now in the playlist playing


def fx_show(pl, pos):
    """fx_show(): the playlist writes the four effect controls itself (the guard flag
    keeps that from counting as a hand pick)."""
    e = pl["fx"][pos]
    for name, v in (("Effect", e["e"]), ("Effect Palette", e["p"]), ("Effect Speed", str(e["s"])),
                    ("Effect Intensity", str(e["i"]))):
        ent = entity(name)
        if ent["value"] != v:
            ent["state"] = ent["value"] = v
            PUSHED.append(copy.deepcopy(ent))


def fx_play(n):
    """play_fx_list_(): from the top, and Showing goes to Effects. An empty one doesn't start."""
    lists = STATE["fxlists"]
    if n == 0 or n > len(lists) or not lists[n - 1]["fx"]:
        STATE["fxlist"] = 0
        return
    STATE["fxlist"] = n
    FX_POS[0] = 0
    fx_show(lists[n - 1], 0)
    page = entity("Select Page")
    if page["value"] != "Effects":
        page["state"] = page["value"] = "Effects"
        PUSHED.append(copy.deepcopy(page))


# rotation.h kRotPages: a screen's word and its option in Select Page.
ROT_PAGES = dict(re.findall(r'\{RotKind::\w+, "(\w+)", "([^"]+)"\}',
                            (REPO / "components/gameday/rotation.h").read_text(encoding="utf-8")))


def rot_rows(text):
    return [r.split("|")[0] for r in text.partition("=")[2].split(",") if r]


def rot_plays(text):
    """rot_plays(): the Scoreboard alone is the panel as it is with no rotation."""
    return rot_rows(text) not in ([], ["scoreboard"])


def rot_row(tok):
    """rot_parse_row(): a row as the panel writes it, None for one it can't show."""
    what, _bar, secs = tok.partition("|")
    m = re.fullmatch(r"(?:lib|pic):(\d+)", what)
    if not (what in ROT_PAGES or (m and 0 < int(m[1]) < 2**32)):
        return None
    if m:
        what = what[:4] + str(int(m[1]))
    return f"{what}|{min(3600, max(5, int(secs))) if whole_int(secs) else 30}"


def rot_moved_to(was, at, now):
    """rot_moved_to(): where row at (from 0) of the rows was is in now, None when taken out."""
    kinds = [[r.split("|")[0] for r in rows] for rows in (was, now)]
    if kinds[0] == kinds[1]:
        return at
    same = [i for i, r in enumerate(now) if r == was[at]]
    if same:
        return same[min(was[:at].count(was[at]), len(same) - 1)]
    return kinds[1].index(kinds[0][at]) if kinds[0][at] in kinds[1] else None


def rot_left_out(v):
    """rot_left_out(): the rows and rotations of a set text rot_parse() leaves out."""
    out, lists = [], 0
    for part in v.split(";"):
        name, _eq, body = part.partition("=")
        if not message_clean(name, LIMITS["kListNameMax"], False):
            continue
        lists += 1
        if lists > 1:
            out.append(name)
            continue
        rows = 0
        for tok in filter(None, body.split(",")):
            rows += rot_row(tok) is not None
            if rot_row(tok) is None or rows > LIMITS["kRotRows"]:
                out.append(tok)
    return out


def rot_parse(v):
    """rot_parse() and rot_text() in components/gameday/rotation.h: the first rotation
    with a name, without the rows the panel can't show."""
    for part in v.split(";"):
        name, _eq, body = part.partition("=")
        name = message_clean(name, LIMITS["kListNameMax"], False)
        if not name:
            continue
        rows = [r for r in map(rot_row, body.split(",")) if r]
        return name + "=" + ",".join(rows[:LIMITS["kRotRows"]])
    return ""


def rot_put(n):
    """A row of the rotation up, from 1: its page, or the Scoreboard under a picture. 0: off."""
    STATE["rotrow"] = n
    page = entity("Select Page")
    want = ROT_PAGES.get(rot_rows(STATE["rots"])[n - 1], "Scoreboard") if n else "Scoreboard"
    if page["value"] != want:
        page["state"] = page["value"] = want
        PUSHED.append(copy.deepcopy(page))


def night_time(v):
    """night_parse_time() in components/gameday/night.h, as the state document writes it."""
    m = re.fullmatch(r"(\d{1,2}):(\d{2})", v)
    if not m or int(m[1]) > 23 or int(m[2]) > 59:
        return None
    return f"{int(m[1]):02d}:{m[2]}"


def wx_lookup(town, again=False):
    """The lookup and first forecast read, answered at once. A town starting
    with "nowhere" is one Open-Meteo doesn't know. again: the same town sent
    once more after a lookup that found nothing."""
    if not town:
        STATE.pop("wx", None)
        return
    if town.lower().startswith("nowhere"):
        # "nowhere, twice" is found the second time it is looked up.
        if not (again and town.lower().endswith("twice")):
            STATE["wx"] = {"place": "", "lat": 0, "lon": 0, "lookup": 200, "read": -1}
            return
    place = "Coppell, Texas" if town == "75019" else f"{town}, Texas"
    STATE["wx"] = {"place": place, "lat": 32.95, "lon": -97.02, "lookup": 200, "read": 200, "read_s": 60,
                   "unit": "F", "temp": 71, "hi": 81, "lo": 61, "code": 3, "cond": "Cloudy", "night": False,
                   "src": "nws", "nws": 200,
                   "days": [{"d": "Thu", "hi": 80, "lo": 66, "code": 61}, {"d": "Fri", "hi": 75, "lo": 67, "code": 2}]}
    wx_units()


def wx_units():
    """The forecast in the unit the panel shows: auto is F for this mock's
    Texas towns and US Central."""
    wx = STATE.get("wx")
    if not wx or "temp" not in wx:
        return
    want = "C" if STATE.get("wxunit") == 2 else "F"
    if wx["unit"] == want:
        return
    conv = (lambda f: round((f - 32) * 5 / 9)) if want == "C" else (lambda c: round(c * 9 / 5 + 32))
    for d in [wx] + wx["days"]:
        for k in ("temp", "hi", "lo"):
            if k in d:
                d[k] = conv(d[k])
    wx["unit"] = want


def apply_set(kv):
    """GamedayComponent::apply_set_ through set_request.h's parse_set."""
    hours = (STATE["nightstart"], STATE["nightend"])
    # apply_ops_: list= with lists= names the playlist playing after the change.
    with_lists = any(k == "lists" for k, _ in kv)
    keep_list = next((atoi(v) for k, v in kv if k == "list" and v[:1].isdigit() and atoi(v) <= LIMITS["kListMax"]), -1)
    # A sport row or tournament row picked takes over list= in the same
    # request, even one refused below.
    sport_pick = any((k == "sport" and v in SPORT_KEYS) or (k == "tourney" and v in TOURNEY_KEYS) for k, v in kv)
    no_src = False
    for k, v in kv:
        # fail "nosave": the panel layout's own saves fail (panel_layout.cpp
        # store_), so the panel keeps what it had and doesn't restart.
        if "nosave" in FAIL and k in ("panels", "big", "serpentine"):
            continue
        # fail "nosave_restart": the save failed and the panel restarts anyway,
        # 4 seconds of no answers, then back as it was.
        if "nosave_restart" in FAIL and k in ("panels", "big", "serpentine"):
            DOWN_UNTIL[0] = time.time() + 4
            continue
        before = fav_refs()
        if k == "mode":
            # read_mode(): My team's 0 is Favorites.
            if whole_int(v) and 0 <= int(v) < LIMITS["kModeCount"]:
                STATE["mode"] = int(v) or 4
                # mark_setup_done_(): the first mode or team picked ends setup.
                STATE["setup"] = True
        elif k == "rotate":
            if whole_int(v):
                STATE["rotate"] = clamp(int(v), "kRotateMinMinutes", "kRotateMaxMinutes")
                STATE["rotsec"] = STATE["rotate"] * 60
        elif k == "rotsec":
            if whole_int(v):
                set_rotate_seconds(snap_rotate_seconds(int(v)))
        elif k == "lockon":
            if whole_int(v):
                STATE["lockon"] = clamp(int(v), "kLockonMinMinutes", "kLockonMaxMinutes")
        elif k == "release":
            if whole_int(v):
                STATE["release"] = clamp(int(v), "kReleaseMinSeconds", "kReleaseMaxSeconds")
        elif k == "tv_delay":
            if whole_int(v):
                STATE["tv_delay"] = clamp(int(v), "kTvDelayMinSeconds", "kTvDelayMaxSeconds")
        elif k == "tv_sync":
            # No play ever comes in here: waiting in a live game, none
            # outside one. A test sets the other results in the reset body,
            # with the plays Wrong play? lists in "plays".
            if v == "1":
                now, on = int(time.time()), (STATE.get("game") or {}).get("s") == "IN"
                STATE["tv_sync"] = {**STATE["tv_sync"], "result": "waiting" if on else "none", "tap": now,
                                    "at": 0 if on else now, "scores": []}
            elif v == "0":
                STATE["tv_sync"] = {**STATE["tv_sync"], "result": "idle", "at": 0, "scores": []}
        elif k == "tv_pick":
            sync = STATE["tv_sync"]
            if sync["result"] in ("pick", "waiting") and whole_int(v) and -1 <= int(v) < len(sync["scores"]):
                if int(v) >= 0:
                    got = sync["scores"][int(v)]
                    late = sync["result"] == "waiting"  # it came after the tap: the TV is ahead
                    STATE["tv_delay"] = 0 if late else got["ago"]
                    STATE["tv_sync"] = {**sync, "result": "ahead" if late else "set", "at": int(time.time()),
                                        "scores": [], "matched": got, **({"ahead_s": -got["ago"]} if late else {})}
                elif sync["result"] == "pick":
                    STATE["tv_sync"] = {**sync, "result": "waiting", "at": 0, "scores": []}
        elif k == "tv_reject":
            if v == "1" and STATE["tv_sync"]["result"] == "set":
                STATE["tv_delay"] = 0
                STATE["tv_sync"] = {n: x for n, x in STATE["tv_sync"].items() if n != "matched"}
                STATE["tv_sync"].update(result="pick", at=0, scores=STATE["tv_sync"].get("plays", []))
        elif k == "collide":
            STATE["collide"] = 1 if v == "1" else 0
        elif k == "favs":
            refs = []
            for part in v.split(",") if v else []:
                if len(refs) >= FAV_MAX:
                    break
                ref = parse_team_ref(part)
                if ref and ref not in refs:
                    refs.append(ref)
                    # An athlete's name after the id, kept with its league and id.
                    name = athlete_name_clean(part.split(":", 2)[2]) if athlete_league(ref[0]) and part.count(":") >= 2 else ""
                    if name:
                        FAV_NAMES[ref] = name
            # set_favorites_(): the list in order, then empty slots up to the four remote slots.
            # A button-only team keeps its mark wherever it moved (remap_lists_).
            solo = {r for r, t in zip(before, STATE["favs"]) if r and t.get("btn")}
            STATE["favs"] = [dict(team(*r), **({"btn": True} if r in solo else {})) for r in refs] + [{}] * (4 - len(refs))
            remap_lists(before)
            if refs:
                STATE["setup"] = True
        elif k in ("fav1", "fav2", "fav3", "fav4"):
            ref = parse_team_ref(v)
            if ref is None and v not in ("none", ""):
                continue
            slot = int(k[3]) - 1
            # set_favorite_(): a team already in another slot is refused.
            if ref and any(i != slot and (f.get("l"), f.get("id")) == ref for i, f in enumerate(STATE["favs"])):
                continue
            STATE["favs"][slot] = team(*ref) if ref else {}
            remap_lists(before)
            if ref:
                STATE["setup"] = True
        elif k == "lists":
            # set_lists_(): the playlist being played stays chosen by its name.
            active = STATE["lists"][STATE["list"] - 1]["n"] if STATE["list"] else ""
            old_names = [pl["n"] for pl in STATE["lists"]]
            new_names = []
            STATE["lists"] = parse_lists(v, new_names)
            # A WizMote button on a renamed playlist follows it (list_renamed()).
            for b in STATE["remote"]:
                if b["v"].startswith("list:"):
                    to = list_renamed(old_names, new_names, b["v"][5:])
                    if to:
                        b["v"] = "list:" + to
            STATE["list"] = next((i + 1 for i, pl in enumerate(STATE["lists"]) if active and pl["n"] == active), 0)
            if 0 <= keep_list <= len(STATE["lists"]):
                STATE["list"] = keep_list
                STATE["sport"] = STATE["tourney"] = ""
        elif k == "list":
            # set_active_list_() plays it in Favorite teams; with lists= set_lists_() took it,
            # and with a sport row picked set_sport_row_() does.
            if not with_lists and not sport_pick and v[:1].isdigit() and atoi(v) <= len(STATE["lists"]):
                STATE["list"] = atoi(v)
                STATE["sport"] = STATE["tourney"] = ""
                STATE["mode"] = 4
        elif k == "fxlists":
            # set_fx_lists_() and fx_after_edit(): the one playing keeps playing and
            # keeps its place (moved, or renamed in its place unchanged); when the
            # effect up now was changed or taken out the one at its place goes up;
            # it stops when it is gone or empty.
            n = STATE.get("fxlist", 0)
            before = STATE["fxlists"][n - 1] if n else None
            old_names = [pl["n"] for pl in STATE["fxlists"]]
            new_names = []
            STATE["fxlists"] = parse_fx_lists(v, new_names)
            # A WizMote button on a renamed effect playlist follows it (list_renamed()).
            for b in STATE["remote"]:
                if b["v"].startswith("fxlist:"):
                    to = list_renamed(old_names, new_names, b["v"][7:])
                    if to:
                        b["v"] = "fxlist:" + to
            STATE["fxlist"] = 0
            if before:
                same = lambda a, b: a["fx"] == b["fx"] and a["shuffle"] == b["shuffle"]  # noqa: E731
                at = next((i for i, pl in enumerate(STATE["fxlists"]) if pl["n"] == before["n"]), -1)
                if at >= 0 and STATE["fxlists"][at]["fx"]:
                    STATE["fxlist"] = at + 1
                    now = STATE["fxlists"][at]
                    if not same(before, now):
                        pos = FX_POS[0]
                        e = before["fx"][pos] if pos < len(before["fx"]) else None
                        if pos < len(now["fx"]) and now["fx"][pos] == e:
                            pass
                        elif e in now["fx"]:
                            FX_POS[0] = now["fx"].index(e)
                        else:
                            FX_POS[0] = pos if pos < len(now["fx"]) else 0
                            fx_show(now, FX_POS[0])
                elif at < 0 and n <= len(STATE["fxlists"]) and STATE["fxlists"][n - 1]["fx"] and \
                        same(before, STATE["fxlists"][n - 1]):
                    STATE["fxlist"] = n
        elif k in ("rots", "rot", "rotgo", "rothold") and "rots" not in STATE:
            pass  # a reset with "rots": null is firmware from before the list
        elif k == "rots":
            # set_rotations_(): the row up stays up, wherever it moved to.
            was = [r for r in STATE["rots"].partition("=")[2].split(",") if r]
            STATE["rots"] = rot_parse(v)
            rows = [r for r in STATE["rots"].partition("=")[2].split(",") if r]
            up = STATE["rotrow"]
            if STATE["rot"] and not rot_plays(STATE["rots"]):
                STATE["rot"] = STATE["rothold"] = False
                rot_put(0)
            elif STATE["rot"] and up:
                at = rot_moved_to(was, up - 1, rows)
                if at is not None:
                    STATE["rotrow"] = at + 1
                else:  # the row now in its place, or the game it was up over
                    STATE["rothold"] = False
                    rot_put(0 if STATE["rotgame"] else up if up <= len(rows) else 1)
        elif k == "rot":
            on = v == "1" and rot_plays(STATE["rots"])
            if v == "1" and not on and rot_rows(STATE["rots"]):
                rot_put(1)  # the Scoreboard alone: its page goes up
                STATE["rotrow"] = 0
            if on != STATE["rot"] and (on or v != "1"):
                STATE["rot"], STATE["rothold"] = on, False
                rot_put(1 if on else 0)
        elif k == "rothold" and v == "0":
            # rot_play_on_(): the row has its time, or the game it was up over is back.
            if STATE["rot"] and STATE["rothold"]:
                STATE["rothold"] = False
                if STATE["rotgame"]:
                    rot_put(0)
        elif k in ("rotgo", "rothold"):
            # rot_show_now_() and rot_find(): the place, or where the row it names is now.
            place, colon, what = v.partition(":")
            rows = rot_rows(STATE["rots"])
            if STATE["rot"] and whole_int(place) and 1 <= int(place) <= LIMITS["kRotRows"]:
                at = int(place)
                if colon and what and rows[at - 1:at] != [what]:
                    at = rows.index(what) + 1 if what in rows else 0
                if 1 <= at <= len(rows):
                    STATE["rothold"] = k == "rothold"
                    rot_put(at)
        elif k == "fxlist":
            # play_fx_list_(): 0 stops; one past the last playlist is refused.
            if whole_int(v) and 0 <= int(v) <= LIMITS["kFxListMax"] and int(v) <= len(STATE["fxlists"]):
                fx_play(int(v))
        elif k == "sport":
            # set_sport_row_() plays a row the favorites give; none stops the one
            # playing unless list= says what plays.
            if (v in sport_rows()) if v != "none" else (keep_list < 0 and STATE.get("sport")):
                STATE["list"] = 0
                STATE["sport"] = "" if v == "none" else v
                STATE["mode"] = 4
                if v != "none":
                    STATE["tourney"] = ""
        elif k == "tourney":
            # A tournament row offered now plays in Favorite teams in place of
            # the sport row or playlist; none stops the one playing. One not
            # offered now is refused.
            if v == "none":
                STATE["tourney"] = ""
            elif v in tourney_keys():
                STATE["tourney"], STATE["list"], STATE["sport"], STATE["mode"] = v, 0, "", 4
        elif k in ("today", "jump", "banner", "favtake"):
            STATE[k] = v == "1"
        elif k == "live":
            keys = [lg for lg in GAME_LEAGUES if lg in v.split(",")]
            STATE["live_auto"] = not keys
            LIVE_LIST[0] = keys
        elif k == "livesp":
            # live_sports.h: the sports in the chips' order, the rest skipped
            words = [w.strip() for w in v.split(",")]
            STATE["livesp"] = ",".join(sp for sp in LIVE_SPORTS if sp in words)
        elif k == "games":
            if v in ("1", "2", "4"):
                STATE["games"] = int(v)
        elif k == "gameslook":
            if whole_int(v) and 0 <= int(v) <= 2:
                STATE["gameslook"] = int(v)
        elif k == "tz":
            i = timezone_index(v)
            if i >= 0:
                STATE["tz"], STATE["tz_name"] = i, TZS[i]
        elif k == "tzauto":
            STATE["tz_auto"] = v == "1"
        elif k in ("down", "count", "match", "play", "odds", "leaders", "scores", "catchup", "field", "winbar", "spark", "opp", "bigplays", "best", "bootaddr", "autoupd", "beta", "serpentine"):
            STATE[k] = v == "1"
        elif k == "panels":
            shape = parse_shape(v)
            if shape and shape_ok(*shape):
                STATE["panels"], STATE["rows"] = shape
        elif k in ("countdown", "top25", "news", "gameleaders"):
            STATE[k] = v == "1"
        elif k == "cards":
            if "cards" in STATE:
                set_cards(v)
        elif k == "cdname":
            STATE["cdname"] = countdown_name(v)
        elif k == "cddate":
            day = countdown_date(v)
            if day is not None:
                STATE["cddate"] = day
        elif k == "msg":
            STATE["msg"] = message_clean(v, LIMITS["kMsgTextMax"], True)
        elif k == "town":
            # set_town(): a new town turns the card on and is looked up; the
            # same town again leaves the switch alone, and is looked up once
            # more when the last lookup found nothing.
            town = message_clean(v.replace("\ufffd", ""), LIMITS["kTownMax"], False)
            STATE.pop("townguess", None)  # the owner's town now, the same one too
            if town != STATE.get("town", ""):
                STATE["town"], STATE["wxon"] = town, bool(town)
                wx_lookup(town)
            elif town and not (STATE.get("wx") or {}).get("place"):
                wx_lookup(town, again=True)
        elif k == "wxon":
            STATE["wxon"] = v == "1"
        elif k == "leaderboards":
            # The sports named take their leagues; the others keep theirs.
            on, named, _skipped = parse_leaderboards(v)
            if named:
                cur = leaderboards_on()
                cur.update(on)
                STATE["leaderboards"] = leaderboards_text(cur)
        elif k == "wxunit":
            if v in ("0", "1", "2"):
                STATE["wxunit"] = int(v)
                wx_units()
        elif k == "wxline":
            if whole_int(v) and 0 <= int(v) <= 5:
                STATE["wxline"] = int(v)
        elif k == "wxlook":
            if whole_int(v) and 0 <= int(v) <= 4:
                STATE["wxlook"] = int(v)
        elif k == "wxsrc":
            if whole_int(v) and 0 <= int(v) <= 2:
                STATE["wxsrc"] = int(v)
                STATE["wxkey_set"] = bool(WX_KEYS.get(int(v)))
            else:
                no_src = True  # its key is refused with it (SetRequest)
        elif k == "wxkey":
            if fl_text_ok(v) and STATE["wxsrc"] != 0 and not no_src:
                WX_KEYS[STATE["wxsrc"]] = v
                STATE["wxkey_set"] = bool(v)
        elif k == "clklook":
            if whole_int(v) and 0 <= int(v) <= 6:
                STATE["clklook"] = int(v)
        elif k == "clkdate":
            STATE["clkdate"] = v == "1"
        elif k == "clkwx":
            STATE["clkwx"] = v == "1"
        elif k == "flrad":
            if whole_int(v) and 0 <= int(v) < len(FL_RADIUS_MI):
                STATE["flrad"] = int(v)
        elif k == "flface":
            if whole_int(v) and 0 <= int(v) <= 8:
                STATE["flface"] = int(v)
        elif k == "fllook":
            # flights_settings.h fl_looks_of_pick: one look alone, 0 for all
            if whole_int(v) and 0 <= int(v) <= len(FL_LOOKS):
                STATE["fllook"] = int(v)
                STATE["fllooks"] = FL_LOOKS[int(v) - 1] if int(v) else ",".join(FL_LOOKS)
        elif k == "fllooks":
            words = v.split(",")
            if v and all(w in FL_LOOKS for w in words) and len(set(words)) == len(words):
                STATE["fllooks"] = ",".join(w for w in FL_LOOKS if w in words)
                STATE["fllook"] = FL_LOOKS.index(v) + 1 if len(words) == 1 else 0
        elif k == "flside":
            if v in ("0", "1"):
                STATE["flside"] = int(v)
        elif k in ("flrare", "flkind"):
            if whole_int(v) and 0 <= int(v) <= (2 if k == "flrare" and "watch" in STATE.get("fl", {}) else 1):
                STATE[k] = int(v)
        elif k == "flempty":
            if whole_int(v) and 0 <= int(v) <= 2:
                STATE["flempty"] = int(v)
        elif k == "fliss":
            STATE["fliss"] = v == "1"
        elif k == "flevery":
            if whole_int(v) and 3 <= int(v) <= 30:
                STATE["flevery"] = int(v)
        elif k == "flrx":
            if fl_text_ok(v):
                STATE["flrx"] = v
        elif k == "flkey":
            if fl_text_ok(v):
                FL_KEY[0] = v
                STATE["flkey_set"] = bool(v)
        elif k == "f1scenes":
            # racing_settings.h f1_scenes_from: the words in any order, at
            # least one, no repeats; the state says them in the panel's order
            words = v.split(",")
            if v and all(w in F1_SCENES for w in words) and len(set(words)) == len(words):
                STATE["f1scenes"] = ",".join(w for w in F1_SCENES if w in words)
        elif k == "golfmoments":
            STATE["golfmoments"] = v == "1"
        elif k in ("ufccards", "pflcards"):
            if v in UFC_CARDS:
                STATE[k] = v
        elif k == "ufcfighters":
            fighters = ufc_fighters(v)
            if fighters is not None:
                STATE["ufcfighters"] = fighters
        elif k == "golfscenes":
            # golf_settings.h golf_scenes_from, as f1scenes
            words = v.split(",")
            if v and all(w in GOLF_SCENES for w in words) and len(set(words)) == len(words):
                STATE["golfscenes"] = ",".join(w for w in GOLF_SCENES if w in words)
        elif k == "golflook":
            if whole_int(v) and 0 <= int(v) <= 2:
                STATE["golflook"] = int(v)
        elif k == "f1moments":
            STATE["f1moments"] = v == "1"
        elif k == "f1look":
            if whole_int(v) and 0 <= int(v) <= 2:
                STATE["f1look"] = int(v)
        elif k == "f1driver":
            # f1_code_ok: two or three letters, lower case read as upper, "" for none
            if re.fullmatch(r"([A-Za-z]{2,3})?", v):
                STATE["f1driver"] = v.upper()
        elif k in ("nascardriver", "indycardriver"):
            if board_driver(v) is not None:
                STATE[k] = board_driver(v)
        elif k == "nick":
            # utf8_only(): parse_qs turns bytes that aren't UTF-8 into U+FFFD; the firmware drops them.
            STATE["nick"] = message_clean(v.replace("\ufffd", ""), LIMITS["kNickMax"], False)
        elif k == "addr":
            name = addr_clean(v)
            if not name or addr_ok(name):
                addr_want(name)
        elif k == "msgurl":
            if msg_url_ok(v):
                STATE["msgurl"] = v
        elif k == "msgevery":
            if v[:1].isdigit():
                STATE["msgevery"] = min(LIMITS["kMsgEveryMax"], atoi(v))
        elif re.fullmatch(r"remote[1-4]", k):
            # set_remote_(): a playlist's name as the playlists keep it.
            v = remote_parse(v)
            if v is None:
                continue
            if v.startswith("list:") or v.startswith("fxlist:"):
                kind, raw = v.split(":", 1)
                name = message_clean(raw.replace(";", "").replace("=", ""), LIMITS["kListNameMax"], False)
                v = kind + ":" + name if name else "fav"
            if v.startswith("team:") and parse_team_ref(v[5:]) not in fav_refs():
                # A team that isn't a favorite joins them as a button-only
                # team (solo_slot): after the last team, else the first gap,
                # and with 16 taken the button stays as it was.
                refs = fav_refs() + [None] * (FAV_MAX - len(STATE["favs"]))
                last = max([i for i, r in enumerate(refs) if r] or [-1])
                free = [i for i in range(last + 1, FAV_MAX) if not refs[i]] or [i for i, r in enumerate(refs) if not r]
                if not free:
                    continue
                STATE["favs"] += [{}] * (free[0] + 1 - len(STATE["favs"]))
                STATE["favs"][free[0]] = dict(team(*parse_team_ref(v[5:])), btn=True)
            STATE["remote"][int(k[6]) - 1] = {"v": v}
            # solo_unused(): a button-only team no button is set to leaves.
            used = {b["v"] for b in STATE["remote"]}
            for i, t in enumerate(STATE["favs"]):
                if t.get("btn") and f"team:{t['l']}:{t['id']}" not in used:
                    STATE["favs"][i] = {}
            while len(STATE["favs"]) > 4 and not STATE["favs"][-1]:
                STATE["favs"].pop()
        elif k == "keepfav":
            # keep_favorite_(): a button-only team becomes a full favorite.
            ref = parse_team_ref(v)
            for t in STATE["favs"]:
                if t and (t["l"], t["id"]) == ref:
                    t.pop("btn", None)
        elif k == "hook":
            if hook_url_ok(v) and "lost_hook" not in FAIL:
                # fail "late_hook": the panel answers, then takes 600 ms to apply it
                if "late_hook" in FAIL:
                    threading.Timer(0.6, STATE.update, kwargs={"hook": v, "hooksaved": True}).start()
                    continue
                if v != STATE["hook"]:
                    STATE.pop("hookpost", None)
                STATE["hook"] = v
                STATE["hooksaved"] = "nosave_hook" not in FAIL
        elif k == "pregame":
            if whole_int(v):
                STATE["pregame"] = max(0, min(LIMITS["kPregameMax"], int(v)))
                STATE["hooksaved"] = "nosave_hook" not in FAIL
        elif k in ("night", "nightscreen"):
            STATE[k] = v == "1"
        elif k in ("nightstart", "nightend"):
            if night_time(v):
                STATE[k] = night_time(v)
        elif k == "nightlevel":
            STATE["nightlevel"] = min(255, max(1, atoi(v)))
        elif k == "wake":
            STATE["wake"] = v == "1"
        elif k == "wakelead":
            if whole_int(v):
                STATE["wakelead"] = clamp(int(v), "kWakeLeadMin", "kWakeLeadMax")
        elif k == "after":
            if v in AFTER:
                STATE["after"] = v
        elif k == "records":
            if v in RECORDS:
                STATE["records"] = v
        elif k == "teamup":
            if v in TEAM_UP:
                STATE["teamup"] = v
                if v != "off":
                    STATE["teamask"] = False
                # One other panel hears this one, as in a house with two.
                STATE["team"] = [] if v == "off" else [{"name": "Garage", "game": "DAL vs PHI"}]
        elif k == "teamask":
            if v in ("0", "1"):
                STATE["teamask"] = v == "1" and STATE["teamup"] == "off"
        elif k == "teamword":
            if len(v.encode()) <= TEAM_WORD_MAX and re.fullmatch(r"[ -~]*", v):
                TEAM_WORD[0] = v
                STATE["teamword_set"] = bool(v)
        elif k == "big":
            if v in BIG:
                STATE["big"] = v
        elif k == "holidayfx":
            STATE["holidayfx"] = v == "1"
        elif k == "takeover":
            STATE["takeover"] = v == "1"
            if v != "1":
                STATE["takeback"] = ""
        elif k == "celebrate":
            if v in ("0", "1", "2"):
                STATE["celebrate"] = int(v)
        elif k == "celebnow":
            # celebrate_now_(): a show on the panel, nothing in the state.
            # The request was refused already when it wouldn't play.
            pass
        elif k == "walk":
            # walk_set_(): the setup screen while a walkthrough is open, and
            # through You're all set (2) until it ends by itself.
            if v in ("0", "1", "2"):
                STATE["walk"] = v != "0"
        elif k in ("hometeams", "offer"):
            # walk_set_(): the count, or Use my location's offered teams, on the
            # setup screen's Where's home; nothing in the state.
            pass
    # The same start and end keeps the hours it had (night_keep_hours).
    if STATE["nightstart"] == STATE["nightend"]:
        STATE["nightstart"], STATE["nightend"] = hours


def entity(name):
    return next(e for e in ENTITIES if e["name"] == name)


# The paired WiZmote's address, "" with none (pages/wizmote.yaml wizmote_mac_address).
WIZMOTE = {"mac": "7C:DF:A1:00:00:01"}


def wizmote_status():
    """pages/wizmote.yaml wizmote_status, sent on the open streams: listening,
    no remote, or the paired one."""
    wiz = entity("WizMote Status")
    if entity("WizMote Auto-Discovery")["value"]:
        text = "Listening: press any button on your WiZmote"
    else:
        text = "Paired: " + WIZMOTE["mac"] if WIZMOTE["mac"] else "No remote paired"
    wiz["state"] = wiz["value"] = text
    PUSHED.append(copy.deepcopy(wiz))


def wizmote_listen_off():
    sw = entity("WizMote Auto-Discovery")
    sw["state"], sw["value"] = "OFF", False
    PUSHED.append(copy.deepcopy(sw))
    wizmote_status()


def screen_dark():
    return next(e for e in ENTITIES if e["domain"] == "light")["state"] != "ON" or STATE.get("night_now") == "off"


def celeb_now_block():
    """celeb_now.h celeb_now_block for the mock panel: the "why" it won't play
    a celebration now, "" when it will. Off, a dark screen (the light off or
    the night's screen-off), a live game on the board, another page up, Golf's
    or two or four games' in the board's place included."""
    if STATE.get("celebrate") == 0:
        return "off"
    if screen_dark():
        return "dark"
    if (STATE.get("game") or {}).get("s") == "IN":
        return "live"
    if entity("Select Page")["value"] != "Scoreboard" or SPORT_UP[0]:
        return "page"
    return ""


def team_text(t):
    return f"{t['l']}:{t['id']}" if t and t.get("id") else ""


def fav_text(t):
    """settings_doc.h fav_ref_text(): an athlete's kept name rides after the id."""
    ref = team_text(t)
    name = athlete_name_clean(t.get("name", "")) if ref and athlete_league(t["l"]) else ""
    return ref + ":" + name if name else ref


def settings_doc():
    """settings_from_state(): the backup GET /gameday/settings writes."""
    s = state_doc()
    out = {"schema": SETTINGS_SCHEMA, "version": s["version"], "name": s["name"]}
    for k in SETTINGS_ORDER:
        if k == "favs":
            # A button-only team stays out: its button's team brings it back.
            favs = [fav_text(t) if counts(t) else "" for t in s["favs"]]
            while favs and not favs[-1]:
                favs.pop()
            out["favs"] = favs
        elif k == "lists":
            # The state's teams are places in favs; the backup names them.
            out["lists"] = []
            for pl in s.get("lists", []):
                e = {"n": pl["n"], "t": [team_text(s["favs"][i]) for i in pl["f"] if team_text(s["favs"][i])]}
                # Its options, only what is set (settings_from_state).
                if pl.get("days"):
                    e["days"] = pl["days"]
                    if pl["start"] != pl["end"]:
                        e["start"], e["end"] = pl["start"], pl["end"]
                if pl.get("only"):
                    e["only"] = True
                if "today" in pl:
                    e["today"] = pl["today"]
                for key in ("color", "icon"):
                    if pl.get(key):
                        e[key] = pl[key]
                # Its sports, [] for none, so a restore sets them.
                if isinstance(pl.get("lg"), list):
                    e["lg"] = list(pl["lg"])
                out["lists"].append(e)
        elif k == "live":
            # Live games' own list, not the state's (no_team_leagues() with no favorite picked).
            out["live"] = list(LIVE_LIST[0])
        elif k == "tz":
            out["tz"] = s["tz_name"]
        elif k == "tzauto":
            out["tzauto"] = s["tz_auto"]
        elif k == "sport":
            # Only in Favorite teams: on a restore the row would switch the mode to it.
            if "sport" in s and s.get("mode", 4) == 4:
                out["sport"] = s["sport"] or "none"
        elif k == "cards":
            if "cards" in s:
                out["cards"] = {c["id"]: c["on"] for c in s["cards"]}
        elif k == "fxlists":
            # Shuffle only when on; which one plays isn't kept.
            if "fxlists" in s:
                out["fxlists"] = [dict({"n": pl["n"]}, **({"shuffle": True} if pl.get("shuffle") else {}),
                                       fx=[{key: e[key] for key in ("e", "p", "s", "i", "w")} for e in pl["fx"]])
                                  for pl in s["fxlists"]]
        elif re.fullmatch(r"remote[1-4]", k):
            out[k] = s["remote"][int(k[6]) - 1]["v"]
        elif k in s:
            out[k] = s[k]
    if s.get("panels"):
        out["panels"] = s["panels"]
        if s.get("rows", 1) > 1:
            out["rows"] = s["rows"]
    out["brightness"] = int(entity("Game Day Scoreboard 2f6a70")["brightness"])
    out["speed"] = int(entity("Scroll Speed")["value"])
    return out


BEST_DEFAULT_ON_UNTIL = re.search(r'kBestDefaultOnUntil = "([^"]+)"',
                                  (REPO / "components/gameday/settings_doc.h").read_text(encoding="utf-8")).group(1)


def version_parts(v):
    """auto_update.h parse_version_parts(): (numbers, beta, build), None for no leading digit."""
    m = re.match(r"(\d+(?:\.\d+){0,3})(?:-beta\.(\d+))?", v)
    if not m:
        return None
    n = [int(x) for x in m.group(1).split(".")] + [0] * 4
    return n[:4], m.group(2) is not None, int(m.group(2) or 0)


def backup_after_best_default_on(version):
    """settings_doc.h: a backup from after Pick the best game's old on default."""
    if not isinstance(version, str):
        return False
    a, b = version_parts(version[1:] if version.startswith("v") else version), version_parts(BEST_DEFAULT_ON_UNTIL)
    if a is None:
        return False
    if a[0] != b[0]:
        return a[0] > b[0]
    if a[1] != b[1]:
        return not a[1]
    return a[1] and a[2] > b[2]


def import_settings(doc):
    """parse_settings() and apply_settings_(): (code, reply). Nothing changes on a 400."""
    def fail(why):
        return 400, {"error": why}

    def is_int(v):
        return isinstance(v, int) and not isinstance(v, bool)

    def team_ref(v):
        """settings_team(): 1 known, 0 empty, -1 unknown here, -2 not a team."""
        if v in ("", "none"):
            return 0
        lg, colon, tid = v.partition(":")
        m = re.match(r"\s*\d+", tid)
        if not colon or not lg or not m or int(m.group()) == 0:
            return -2
        return 1 if parse_team_ref(v) else -1

    if not isinstance(doc, dict) or not is_int(doc.get("schema")) or doc["schema"] < 1:
        return fail("Not a settings backup.")
    if doc["schema"] > SETTINGS_SCHEMA:
        return fail("This backup is from newer firmware. Update the panel, then restore it.")
    kv, skipped, kept, favs, numbers = [], [], [], None, {}
    # The nickname and layout come back only onto the panel the file is from.
    same_panel = isinstance(doc.get("name"), str) and doc["name"] == STATE.get("name")
    ranges = {"rotate": ("kRotateMinMinutes", "kRotateMaxMinutes"), "lockon": ("kLockonMinMinutes", "kLockonMaxMinutes"),
              "release": ("kReleaseMinSeconds", "kReleaseMaxSeconds"),
              "tv_delay": ("kTvDelayMinSeconds", "kTvDelayMaxSeconds"),
              "wakelead": ("kWakeLeadMin", "kWakeLeadMax")}
    # A sport row only plays in Favorite teams (settings_doc.h).
    favorites = not is_int(doc.get("mode")) or doc["mode"] == 4
    for k in SET_KEYS:
        if k not in doc or doc[k] is None:
            continue
        # set_key_once: no setting to restore; set_key_secret: never in a backup
        if (k == "sport" and not favorites) or k in ("keepfav", "fxlist", "tourney", "celebnow", "walk", "hometeams", "offer", "teamask", "tv_sync", "tv_pick", "tv_reject", "flkey", "wxkey", "teamword"):
            continue
        v, kind = doc[k], SETTINGS_TYPES.get(k)
        if k == "lists":
            # The PLAYLISTS case: into lists= text, unknown teams, nameless
            # playlists and any past kListMax left out and listed.
            bad = 'lists should be playlists like {"n": "Football", "t": ["nfl:6"]}.'
            if not isinstance(v, list):
                return fail(bad)
            parts = []
            for e in v:
                if not isinstance(e, dict) or not isinstance(e.get("n"), str) or not isinstance(e.get("t"), list):
                    return fail(bad)
                name = message_clean(e["n"].replace(";", "").replace("=", ""), LIMITS["kListNameMax"], False)
                refs = []
                for t in e["t"]:
                    if not isinstance(t, str):
                        return fail(bad)
                    r = team_ref(t)
                    if r in (-2, 0):
                        return fail("lists should list teams like nfl:6.")
                    if r == -1:
                        skipped.append(f"lists={name}:{t}")
                        continue
                    refs.append(t)
                opt = {}
                if e.get("days") is not None:
                    if not isinstance(e["days"], str):
                        return fail('lists days should be digits like "06" (0 Sunday to 6 Saturday).')
                    list_opt_token("@d:" + e["days"], opt)
                if e.get("start") is not None or e.get("end") is not None:
                    if not isinstance(e.get("start"), str) or not isinstance(e.get("end"), str):
                        return fail('lists start and end should be times like "11:00".')
                    list_opt_token("@t:" + e["start"] + "-" + e["end"], opt)
                    if "start" not in opt and (e["start"], e["end"]) not in (("00:00", "00:00"), ("0:00", "0:00")):
                        skipped.append(f"lists={name}:{e['start']}-{e['end']}")
                for b in ("only", "today"):
                    if e.get(b) is not None:
                        if not isinstance(e[b], bool):
                            return fail(f"lists {b} should be true or false.")
                        if b == "only" and e[b] or b == "today":
                            opt[b] = e[b]
                # Its color and icon; one this firmware doesn't have is left out and listed.
                for key, known, eg in (("color", LIST_COLORS, "blue"), ("icon", LIST_ICONS, "star")):
                    if e.get(key) is None:
                        continue
                    if not isinstance(e[key], str):
                        return fail(f'lists {key} should be a name like "{eg}".')
                    if e[key] and e[key] not in known:
                        skipped.append(f"lists={name}:{key}={e[key]}")
                    elif e[key]:
                        opt[key] = e[key]
                # Its sports; a league this firmware doesn't have is left out and listed.
                # No lg at all keeps the playlist's sports ('@lg').
                keep = ",@lg" if e.get("lg") is None else ""
                if e.get("lg") is not None:
                    if not isinstance(e["lg"], list) or not all(isinstance(k, str) for k in e["lg"]):
                        return fail('lists lg should be leagues like ["nfl"].')
                    for k in e["lg"]:
                        if k in LEAGUES:
                            list_opt_token("@lg:" + k, opt)
                        else:
                            skipped.append(f"lists={name}:lg={k}")
                if e.get("was") is not None and not isinstance(e["was"], str):
                    return fail('lists was should be the playlist\'s name before, or "" for a new one.')
                if not name or len(parts) == LIMITS["kListMax"]:
                    skipped.append("lists=" + name)
                    continue
                parts.append(name + "=" + ",".join(refs) + list_opt_text({"n": name, "f": [], **opt}) + keep + was_text(e))
            kv.append(("lists", ";".join(parts)))
            continue
        if k == "fxlists":
            # The FX_PLAYLISTS case: into fxlists= text, the defaults filled in, nameless
            # playlists, one named "None", any past kFxListMax, effects past kFxEntryMax
            # and names holding a separator left out and listed.
            bad = 'fxlists should be effect playlists like {"n": "Party", "fx": [{"e": "Matrix", "w": 15}]}.'
            if not isinstance(v, list):
                return fail(bad)
            parts = []
            for pl in v:
                if not isinstance(pl, dict) or not isinstance(pl.get("n"), str) or \
                        not isinstance(pl.get("fx") or [], list) or \
                        not (pl.get("shuffle") is None or isinstance(pl["shuffle"], bool)):
                    return fail(bad)
                name = message_clean(pl["n"].replace(";", "").replace("=", ""), LIMITS["kListNameMax"], False)
                if not name or name == "None" or len(parts) == LIMITS["kFxListMax"]:
                    skipped.append("fxlists=" + name)
                    continue
                body = []
                for e in pl.get("fx") or []:
                    if not isinstance(e, dict) or not isinstance(e.get("e"), str) or \
                            not isinstance(e.get("p", ""), str):
                        return fail(bad)
                    for key in ("s", "i", "w"):
                        if e.get(key) is not None and not is_int(e[key]):
                            return fail(f"fxlists {key} should be a whole number.")
                    sp, it, w = e.get("s", 128), e.get("i", 128), e.get("w", FX_WAITS[FX_WAIT_DEFAULT])
                    if not 0 <= sp <= 255 or not 0 <= it <= 255:
                        return fail("fxlists speed and intensity should be 0 to 255.")
                    if len(body) == LIMITS["kFxEntryMax"] or re.search(r"[|,;=]", e["e"] + e.get("p", "")):
                        skipped.append(f"fxlists={name}:{e['e']}")
                        continue
                    body.append(f"{e['e']}|{e.get('p', '')}|{sp}|{it}|{FX_WAITS[fx_wait_step(w)]}")
                if pl.get("shuffle"):
                    body.append("@shuffle")
                if pl.get("was") is not None and not isinstance(pl["was"], str):
                    return fail('fxlists was should be the playlist\'s name before, or "" for a new one.')
                parts.append(name + "=" + ",".join(body) + was_text(pl))
            kv.append(("fxlists", ";".join(parts)))
            continue
        if k == "cards":
            # The CARDS case: into cards= text, a card this firmware lacks left out and listed.
            bad = 'cards should be cards like {"next": true}.'
            if not isinstance(v, dict) or any(not isinstance(e, bool) for e in v.values()):
                return fail(bad)
            ids = [cid for cid, _name, _default, _hint in CARDS]
            skipped += ["cards=" + cid for cid in v if cid not in ids]
            pairs = [f"{cid}:{1 if on else 0}" for cid, on in v.items() if cid in ids]
            if pairs:
                kv.append(("cards", ",".join(pairs)))
            continue
        if kind == "Bool":
            if not isinstance(v, bool):
                return fail(k + " should be true or false.")
            if k == "beta" and "beta" not in STATE or k == "autoupd" and "autoupd" not in STATE:
                skipped.append(k)
                continue
            if k == "best" and v and not backup_after_best_default_on(doc.get("version")):
                continue
            # How this panel's rows are cabled, like its shape: another panel's is kept out.
            if k == "serpentine" and not same_panel:
                if v != STATE.get("serpentine", False):
                    kept.append(k)
                continue
            kv.append((k, "1" if v else "0"))
        elif kind == "Int":
            if not is_int(v):
                return fail(k + " should be a whole number.")
            lo, hi = {"mode": (0, LIMITS["kModeCount"] - 1), "collide": (0, 1),
                      "msgevery": (0, LIMITS["kMsgEveryMax"]), "nightlevel": (1, 255), "celebrate": (0, 2),
                      "pregame": (0, LIMITS["kPregameMax"]), "wxunit": (0, 2), "wxline": (0, 5), "wxlook": (0, 4), "wxsrc": (0, 2), "clklook": (0, 6),
                      "flrad": (0, len(FL_RADIUS_MI) - 1), "flface": (0, 8), "fllook": (0, len(FL_LOOKS)), "flside": (0, 1), "flrare": (0, 2 if "watch" in STATE.get("fl", {}) else 1), "flkind": (0, 1), "flevery": (3, 30), "flempty": (0, 2), "f1look": (0, 2), "golflook": (0, 2), "gameslook": (0, 2),
                      "list": (0, LIMITS["kListMax"]), "fxlist": (0, LIMITS["kFxListMax"])}.get(k, (None, None))
            if k in ranges:
                lo, hi = LIMITS[ranges[k][0]], LIMITS[ranges[k][1]]
            # Out of range is left out and listed (newer firmware may take more).
            if ((lo is not None and not lo <= v <= hi) or (k == "rotsec" and snap_rotate_seconds(v) != v) or
                    (k == "games" and v not in (1, 2, 4))):
                skipped.append(f"{k}={v}")
                continue
            if k == "panels":
                # The shape is panels wide by rows; a backup with no rows is one row.
                rows = doc.get("rows", 1) if is_int(doc.get("rows", 1)) else 1
                text = f"{v}x{rows}" if rows > 1 else str(v)
                if not shape_ok(v, rows):
                    skipped.append(f"{k}={text}")
                    continue
                if not same_panel:
                    if (v, rows) != (STATE.get("panels"), STATE.get("rows", 1)):
                        kept.append(k)
                    continue
                kv.append((k, text))
                continue
            kv.append((k, str(v)))
        elif kind == "Text":
            if not isinstance(v, str):
                return fail(k + " should be text.")
            if re.fullmatch(r"fav[1-4]", k):
                r = team_ref(v)
                if r == -2:
                    return fail(k + " should be a team like nfl:6, or none.")
                if r == -1:
                    skipped.append(f"{k}={v}")
                    continue
                kv.append((k, v if r == 1 else "none"))
            elif (k == "tz" and timezone_index(v) < 0) or (k == "msgurl" and not msg_url_ok(v)) or (
                    k == "hook" and not hook_url_ok(v)) or (k == "sport" and v != "none" and v not in SPORT_KEYS) or (
                    k == "after" and v not in AFTER) or (k == "records" and v not in RECORDS) or (k == "teamup" and v not in TEAM_UP) or (k == "big" and v not in BIG) or (
                    k in ("ufccards", "pflcards") and v not in UFC_CARDS) or (
                    re.fullmatch(r"remote[1-4]", k) and remote_parse(v) is None):
                skipped.append(f"{k}={v}")
            elif k == "rots":
                skipped += [f"{k}={row}" for row in rot_left_out(v)]
                kv.append((k, v))
            elif k == "ufcfighters" and v:
                # A ninth fighter, or one the panel can't read, is left out and listed.
                taken = []
                for one in filter(None, v.split(",")):
                    if ufc_fighters(one) is None or ufc_fighters(",".join(taken + [one])) is None:
                        skipped.append(f"{k}={one}")
                    else:
                        taken.append(one)
                if taken:
                    kv.append((k, ",".join(taken)))
            elif k == "leaderboards":
                _on, named, lb_skipped = parse_leaderboards(v)
                skipped += [f"{k}={e}" for e in lb_skipped]
                if named:
                    kv.append((k, v))
            elif k == "addr" and v and not addr_ok(addr_clean(v)):
                skipped.append(f"{k}={v}")
            elif k in ("nick", "addr") and not same_panel:
                if (addr_clean(v) if k == "addr" else v) != STATE.get(k, ""):
                    kept.append(k)
            elif (k in ("nightstart", "nightend") and not night_time(v)) or (k == "flrx" and not fl_text_ok(v)):
                return fail(k + " isn't a value the panel takes.")
            else:
                kv.append((k, v))
        elif kind == "List":
            if not isinstance(v, list):
                return fail(k + " should be a list.")
            if any(not isinstance(e, str) for e in v):
                return fail(k + " should be a list of text.")
            if k == "live":
                skipped += [f"live={e}" for e in v if e not in GAME_LEAGUES]
                kv.append(("live", ",".join(e for e in v if e in GAME_LEAGUES)))
                continue
            favs = []
            for e in v:
                if len(favs) == FAV_MAX:
                    if e not in ("", "none"):
                        skipped.append("favs=" + e)
                    continue
                r = team_ref(e)
                if r == -2:
                    return fail("favs should list teams like nfl:6.")
                if r == -1:
                    skipped.append("favs=" + e)
                ref = parse_team_ref(e) if r == 1 else None
                # A team already in an earlier slot leaves this one empty.
                favs.append(None if ref and ref in favs else ref)
        else:
            skipped.append(k)
    # The same start and end: the end is left out (settings_doc.h).
    hours = dict(p for p in kv if p[0] in ("nightstart", "nightend"))
    if len(hours) == 2 and night_time(hours["nightstart"]) == night_time(hours["nightend"]):
        kv = [p for p in kv if p[0] != "nightend"]
        skipped.append("nightend=" + night_time(hours["nightend"]))
    for name, ent, lo, hi in (("brightness", "Game Day Scoreboard 2f6a70", 1, 255), ("speed", "Scroll Speed", 1, 20)):
        if name in doc and doc[name] is not None:
            if not is_int(doc[name]):
                return fail(name + " should be a whole number.")
            if not lo <= doc[name] <= hi:
                skipped.append(f"{name}={doc[name]}")
                continue
            numbers[ent] = doc[name]
    known = (set(SET_KEYS) - {"keepfav", "fxlist", "tourney", "celebnow", "walk", "hometeams", "offer", "teamask", "tv_sync", "tv_pick", "tv_reject", "flkey", "wxkey", "teamword", "rot", "rotgo", "rothold"}) | {"schema", "version", "name", "brightness", "speed", "rows"}
    skipped += [k for k in doc if k not in known]
    restart = any(k == "panels" and parse_shape(v) != (STATE.get("panels"), STATE.get("rows", 1)) for k, v in kv) or any(
        k == "big" and v != STATE.get("big") and (STATE.get("rows", 1) >= 2 or STATE.get("panels", 1) >= 4) for k, v in kv) or any(
        k == "serpentine" and (v == "1") != STATE.get("serpentine", False) and STATE.get("rows", 1) >= 2 for k, v in kv)
    # Applied in kSetKeys order; favs slot by slot, keeping empty slots.
    apply_set([p for p in kv if SET_KEYS.index(p[0]) < SET_KEYS.index("favs")])
    if favs is not None:
        STATE["favs"] = [team(*r) if r else {} for r in favs] + [{}] * (4 - len(favs))
    apply_set([p for p in kv if SET_KEYS.index(p[0]) > SET_KEYS.index("favs")])
    for ent, value in numbers.items():
        # The light's brightness alone: a restore leaves it on or off.
        if ent == "Game Day Scoreboard 2f6a70":
            entity(ent)["brightness"] = value
        else:
            entity(ent)["value"] = entity(ent)["state"] = str(value)
    return 200, {"ok": True, "restart": restart, "skipped": skipped, "kept": kept}


def countdown_name(v):
    """countdown.h's countdown_name(): trimmed, no control characters or emoji, at most kCountdownNameMax bytes."""
    v = "".join(c for c in EMOJI.sub("", v) if c >= " " and c != "\x7f")
    raw = re.sub(r" {2,}", " ", v).strip(" ").encode("utf-8")
    return raw[:COUNTDOWN_NAME_MAX].decode("utf-8", "ignore").rstrip(" ")


def countdown_date(v):
    """countdown.h's parse_countdown_date(): "" for none, the day as given, or None when refused."""
    if v in ("", "none"):
        return ""
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", v):
        return None
    try:
        day = datetime.date.fromisoformat(v)
    except ValueError:
        return None
    return v if 2020 <= day.year <= 2099 else None


def selftest():
    """Runs tests/fixtures/set_cases.json through apply_set and state_doc."""
    fx = json.loads(FIXTURE.read_text(encoding="utf-8"))

    def to_team(ref):
        return team(*parse_team_ref(ref)) if ref else {}

    def compact(key, value):
        if key == "team":
            return f'{value["l"]}:{value["id"]}' if value else ""
        if key == "favs":
            return [compact("team", t) for t in value]
        if key == "cards":
            # set_cases.json lists the cards as the backup does: {"next": true, ...}.
            return {c["id"]: c["on"] for c in value}
        return value

    def favnames(favs):
        """Each followed athlete's name and abbr as favs[] reports them, by league:id."""
        return {f'{t["l"]}:{t["id"]}': {k: t[k] for k in ("name", "abbr") if k in t}
                for t in favs if t and athlete_league(t["l"]) and t.get("name")}

    bad = 0
    cases = [c for c in fx["cases"] if switches().get(c.get("if"), True)]
    for case in cases:
        start = {**fx["base"], **case.get("start", {})}
        names = start.pop("favnames", {})
        solo = start.pop("favbtn", [])
        refs = start["favs"]
        if "cards" in start:
            start["cards"] = [{"id": cid, "on": on} for cid, on in start["cards"].items()]
        reset_state(start)
        if STATE["rot"]:
            rot_put(1)
        # Names already kept, followed or not, then the start's favorites with theirs.
        for ref, name in names.items():
            FAV_NAMES[parse_team_ref(ref)] = name
        STATE["favs"] = [to_team(r) for r in refs]
        # Button-only teams by their place in favs.
        for i in solo:
            STATE["favs"][i]["btn"] = True
        kv = [(k, v) for key in SET_KEYS for k, v in case["set"] if k == key]
        status, why = 200 if kv else 400, ""
        light = next(e for e in ENTITIES if e["domain"] == "light")
        if any(k == "celebnow" for k, _ in kv):
            # What the panel is doing ("panel" in the case): a dark screen, a
            # live game on the board, another page up, "up" for one in the
            # board's place. None unless it says.
            panel = case.get("panel", {})
            light["state"] = "OFF" if panel.get("dark") else "ON"
            STATE["game"] = {"s": "IN" if panel.get("live") else "PRE"}
            entity("Select Page")["value"] = "Clock" if panel.get("page") else "Scoreboard"
            SPORT_UP[0] = panel.get("up", "")
            if SPORT_UP[0] and SPORT_UP[0] not in SPORTS_UP:
                bad += 1
                print(f"FAIL {case['name']}: {SPORT_UP[0]} is no page the Scoreboard puts up")
            why = celeb_now_block()
            status = 409 if why else 200
        if status == 200 and kv:
            apply_set(kv)
        light["state"] = "ON"
        entity("Select Page")["value"] = "Scoreboard"
        SPORT_UP[0] = ""
        got = state_doc()
        if status != case.get("status", 200) or why != case.get("why", ""):
            bad += 1
            print(f"FAIL {case['name']}: status {status} {why}")
        for key, want in case["expect"].items():
            if want == "every":
                want = [k for k in fx["every"] if switches()[k.upper()]]
            if key == "favnames":
                have = favnames(got["favs"])
            elif key == "favbtn":
                have = [i for i, t in enumerate(got["favs"]) if t and t.get("btn")]
            else:
                have = compact(key, got.get(key))
            if json.dumps(have) != json.dumps(want):
                bad += 1
                print(f"FAIL {case['name']}: {key} is {json.dumps(have)}, expected {json.dumps(want)}")
    reset_state({})
    print(f"{len(cases)} set cases, {bad} failures")

    # Keep score's cases, the table tests/test_keep_score.cpp checks the panel's rules against.
    games = json.loads((REPO / "tests/fixtures/keep_cases.json").read_text(encoding="utf-8"))["cases"]
    for case in games:
        reset_state({})
        for i, (post, want) in enumerate(case["steps"]):
            if post.startswith("wait="):
                why = keep_wait(int(post[5:]))
            else:
                why = keep_request({a: v[0] for a, v in parse_qs(post, keep_blank_values=True).items()})
            doc = keep_doc()
            have = {"refused": True} if why else {}
            # "points" is each side's points in the round; "round" is which round it is
            have.update({a: [x["round" if a == "points" else a] for x in doc["sides"]]
                         if a in ("score", "points", "hole", "wins", "name", "rgb") else doc[a] for a in want if a != "refused"})
            if have != want:
                bad += 1
                print(f"FAIL {case['name']}, step {i + 1} ({post}): {json.dumps(have)}, expected {json.dumps(want)}")
    reset_state({})
    print(f"{len(games)} Keep score cases, {bad} failures")

    # The export of the API fixture's state is the API fixture's backup, as in
    # tests/test_settings.cpp, and the backup comes back with nothing left out.
    api = REPO / "tests/fixtures/api"
    fixture_state = json.loads((api / "state.json").read_text(encoding="utf-8"))
    want = json.loads((api / "settings.json").read_text(encoding="utf-8"))
    reset_state(fixture_state)
    STATE["live"] = fixture_state["live"]
    LIVE_LIST[0] = []
    entity("Game Day Scoreboard 2f6a70")["brightness"], entity("Scroll Speed")["value"] = want["brightness"], str(want["speed"])

    def exported():
        # Without a key only a build with PFL on has: the apps' fixture leaves it out
        return {k: v for k, v in settings_doc().items() if k != "pflcards"}

    have = exported()
    if have != want or list(have) != list(want):
        bad += 1
        print("FAIL the export of fixtures/api/state.json isn't fixtures/api/settings.json:\n  "
              + json.dumps(have) + "\n  " + json.dumps(want))
    code, reply = import_settings(want)
    if code != 200 or reply["skipped"] or exported() != want:
        bad += 1
        print(f"FAIL the settings fixture didn't come back whole: {code} {json.dumps(reply)}")
    for doc in ({"schema": 1, "mode": "4"}, {"schema": 2}, {"schema": 1, "brightness": 40, "speed": "5"}):
        before = json.dumps(STATE, sort_keys=True)
        code, _ = import_settings(doc)
        if code != 400 or json.dumps(STATE, sort_keys=True) != before:
            bad += 1
            print(f"FAIL {json.dumps(doc)} wasn't refused whole")
    # Pick the best game's old default stays out of a restore (settings_doc.h).
    for version, on, want in (("v2026.11.2", True, False), (None, True, False), ("v2026.11.2-beta.700", True, False),
                              ("v2026.11.3", True, True), ("v2026.11.3-beta.900", True, True),
                              ("v2026.11.3", False, False)):
        reset_state({"best": False})
        doc = {"schema": 1, "best": on}
        if version is not None:
            doc["version"] = version
        code, reply = import_settings(doc)
        if code != 200 or reply["skipped"] or STATE["best"] != want:
            bad += 1
            print(f"FAIL best {on} from {version} restored as {STATE['best']}")
    reset_state({"best": True})
    import_settings({"schema": 1, "version": "v2026.11.3", "best": False})
    if STATE["best"]:
        bad += 1
        print("FAIL best false from a new backup didn't restore")
    # One team in two slots restores, with the second slot empty.
    code, _ = import_settings({"schema": 1, "favs": ["nfl:6", "mlb:15", "nfl:6"]})
    if code != 200 or [f.get("abbr", "") for f in STATE["favs"][:3]] != ["DAL", "ATL", ""]:
        bad += 1
        print(f"FAIL a favorite listed twice didn't restore with the slot empty: {code} {STATE['favs'][:3]}")
    # UFC: a choice from newer firmware and a ninth fighter are left out, the rest restores.
    nine = [f"{i}:Fighter {i}" for i in range(1, 10)]
    code, reply = import_settings({"schema": 1, "winbar": False, "ufccards": "title", "ufcfighters": ",".join(nine)})
    if code != 200 or sorted(reply["skipped"]) != ["ufccards=title", "ufcfighters=9:Fighter 9"] or (
            STATE["winbar"], STATE["ufccards"], STATE["ufcfighters"]) != (False, "main", ",".join(nine[:8])):
        bad += 1
        print(f"FAIL a newer UFC choice and a ninth fighter: {code} {reply} {STATE['ufcfighters']}")
    # A Live games backup's sport row stays out, so the mode stays Live games.
    reset_state({})
    code, _ = import_settings({"schema": 1, "mode": 5, "sport": "football"})
    if code != 200 or STATE["mode"] != 5:
        bad += 1
        print(f"FAIL a Live games backup's sport row switched the mode: {code} mode {STATE['mode']}")
    reset_state({})
    for e in ENTITIES:
        e.update(next(x for x in ENTITIES_INITIAL if x["id"] == e["id"]))
    print(f"settings backup: {bad} failures in all")

    # The adsb.lol key goes in and never comes back out, in the state or a backup.
    reset_state({})
    apply_set([("wxsrc", "1"), ("wxkey", "sekrit-key-456")])
    if not state_doc()["wxkey_set"] or "sekrit" in json.dumps(state_doc()) or "sekrit" in json.dumps(settings_doc()):
        bad += 1
        print("FAIL the weather key wasn't kept, or came back in the state or the backup")
    reset_state({})
    apply_set([("flkey", "sekrit-key-123")])
    if not state_doc()["flkey_set"] or "sekrit" in json.dumps(state_doc()) or "sekrit" in json.dumps(settings_doc()):
        bad += 1
        print("FAIL the adsb.lol key wasn't kept, or came back in the state or the backup")
    apply_set([("flkey", "two words")])
    apply_set([("flrx", "a b")])
    if FL_KEY[0] != "sekrit-key-123" or STATE["flrx"] != "":
        bad += 1
        print("FAIL a key or receiver address with a space was taken")
    apply_set([("flkey", "")])
    if state_doc()["flkey_set"]:
        bad += 1
        print("FAIL an empty key didn't clear it")
    reset_state({})

    # So does Team up's team word.
    apply_set([("teamword", "back bar"), ("teamup", "split")])
    if not state_doc()["teamword_set"] or "back bar" in json.dumps(state_doc()) or "back bar" in json.dumps(settings_doc()):
        bad += 1
        print("FAIL the team word wasn't kept, or came back in the state or the backup")
    if state_doc()["teamup"] != "split" or settings_doc()["teamup"] != "split" or not state_doc()["team"]:
        bad += 1
        print("FAIL Team up wasn't kept, or isn't in the backup")
    reset_state({})

    for path, want in (("/button/Reset%20Wi-Fi/press", True), ("/light/Game%20Day%20Scoreboard%202f6a70/turn_off", True),
                       ("/number/Scroll%20Speed/set", True), ("/update/Firmware/install", True),
                       ("/button/Reset%20WiFi/press", False), ("/button/Reboot/turn_on", False),
                       ("/switch/Power/turn_on", False), ("/text_sensor/IP/set", False)):
        if entity_post_ok(path) != want:
            bad += 1
            print(f"FAIL POST {path} should {'pass' if want else 'get a 404'}")
    # The names the mock takes are the firmware's, so renaming one there fails here.
    yaml = (REPO / "firmware/gameday-common.yaml").read_text(encoding="utf-8")
    yaml += (REPO / "firmware/pages/effects.yaml").read_text(encoding="utf-8")
    yaml += (REPO / "firmware/pages/wizmote.yaml").read_text(encoding="utf-8")
    yaml += (REPO / "firmware/pages/smart_board.yaml").read_text(encoding="utf-8")
    for e in ENTITIES:
        named = "name: None" if e["domain"] == "light" else f'name: "{e["name"]}"'
        if e["domain"] in ENTITY_ACTIONS and named not in yaml:
            bad += 1
            print(f"FAIL {e['id']} isn't an entity in firmware/gameday-common.yaml, pages/effects.yaml or pages/wizmote.yaml")
    # Every entity the page uses is in the mock, or the page's row for it is
    # never drawn under test; a select's options are ones the firmware offers.
    for key, options in json.loads(ENTITY_FIXTURE.read_text(encoding="utf-8")).items():
        domain, name = key.split("/", 1)
        mine = [e for e in ENTITIES if e["domain"] == domain and (name == "*" or e["name"] == name)]
        if not mine:
            bad += 1
            print(f"FAIL tests/fixtures/api/entities.json lists {key}, which ENTITIES lacks")
        for e in mine:
            extra = [o for o in e.get("option", []) if o not in options]
            if options and extra:
                bad += 1
                print(f"FAIL {key} offers {extra}, which entities.json doesn't list")
    # Control posts change the entity and are pushed to the event stream.
    PUSHED.clear()
    entity_post("/select/Select%20Page/set", {"option": "Effects"})
    entity_post("/number/Effect%20Speed/set", {"value": "40"})
    if entity("Select Page")["value"] != "Effects" or entity("Effect Speed")["value"] != "40" or len(PUSHED) != 2:
        bad += 1
        print("FAIL an entity post didn't change the entity or wasn't pushed")
    if entity_post("/select/Effect/set", {"option": "Lava Lamp"}) or entity_post("/number/Effect%20Speed/set", {"value": "300"}):
        bad += 1
        print("FAIL an option or value the entity doesn't take was applied")
    for e in ENTITIES:
        e.update(copy.deepcopy(next(x for x in ENTITIES_INITIAL if x["id"] == e["id"])))
    PUSHED.clear()
    print(f"entity URLs: {bad} failures in all")
    # A post that lands while a stream is writing the one before it still goes out.
    wrote = []

    def write_as_a_post_lands(data):
        wrote.append(data)
        if len(wrote) == 1:
            entity_post("/number/Effect%20Speed/set", {"value": "41"})
    entity_post("/number/Effect%20Speed/set", {"value": "40"})
    send_pushed(write_as_a_post_lands, send_pushed(write_as_a_post_lands, 0))
    if len(wrote) != 2 or b'"41"' not in wrote[-1]:
        bad += 1
        print(f"FAIL a change made while a stream was writing: {len(wrote)} of 2 sent")
    next(e for e in ENTITIES if e["name"] == "Effect Speed").update(
        copy.deepcopy(next(x for x in ENTITIES_INITIAL if x["name"] == "Effect Speed")))
    PUSHED.clear()
    # The picture library: add, rename (a long name cut to 31 bytes, quotes dropped), delete two at once.
    lib_reset({"present": True, "items": [{"n": "Old"}]})
    gif = (PICS / "box_d2.gif").read_bytes()
    code, j = lib_post(gif, {"name": "Fireworks"})
    item = LIB["doc"]["items"][-1]
    ok = (code == 200 and item["id"] == j["id"] and item["k"] == "gif" and item["f"] == 4 and item["n"] == "Fireworks"
          and lib_post(b"", {"set": str(j["id"]), "name": 'Go "team"'})[0] == 200 and item["n"] == "Go team"
          and lib_post(b"", {"set": str(j["id"]), "name": "x" * 40})[0] == 200 and item["n"] == "x" * 31
          and lib_post(b"", {"play": "999"})[0] == 404
          and lib_post(b"", {"set": str(j["id"]), "r": "17"})[0] == 400 and item["r"] == 1
          and lib_post(b"", {"set": str(j["id"]), "r": "17", "m": "2", "d": "30"})[0] == 400
          and lib_post(b"", {"set": str(j["id"]), "r": "64"})[0] == 400 and item["r"] == 1
          and lib_post(b"", {"set": str(j["id"]), "r": "33"})[0] == 200 and item["r"] == 33
          and lib_post(b"", {"set": str(j["id"]), "r": "9", "t": "1020"})[0] == 200 and (item["r"], item["t"]) == (9, 1020)
          and lib_post(b"", {"set": str(j["id"]), "t": "1440"})[0] == 400 and lib_post(b"", {"set": str(j["id"]), "t": "5pm"})[0] == 400
          and item["t"] == 1020
          and lib_post(b"", {"set": str(j["id"]), "r": "3"})[0] == 200 and item["r"] == 3
          and lib_post(b"", {"set": str(j["id"]), "r": "x", "name": "Other"})[0] == 400 and item["n"] != "Other"
          and lib_post(b"", {"set": str(j["id"]), "r": "0"})[0] == 200 and item["r"] == 0
          and lib_post(b"", {"set": str(j["id"]), "r": "1"})[0] == 200 and item["r"] == 1
          and lib_post(b"", {"set": str(j["id"]), "r": "16", "m": "x", "d": "1"})[0] == 400 and item["r"] == 1
          and lib_post(b"", {"set": str(j["id"]), "r": "16", "m": "2", "d": "29"})[0] == 200
          and (item["r"], item["m"], item["d"]) == (16, 2, 29)
          and LIB["doc"]["used"] == 2 * len(gif)
          and lib_post(b"", {"delete": "100," + str(j["id"])}) == (200, {"ok": True, "deleted": 2})
          and LIB["doc"]["items"] == [] and LIB["doc"]["used"] == 0)
    lib_reset(None)
    if not ok:
        bad += 1
        print("FAIL the picture library mock")
    return bad == 0


# The demo build's /gameday/demo (components/gameday/demo.cpp), with the
# stock matchups and made-up teams from demo.h.
DEMO_KEYS = ("do", "kind", "pro_home", "pro_away", "college_home", "college_away", "madeup")
DEMO_INITIAL = {"kind": "off", "madeup": False,
                "picks": {"pro_home": ("nfl", 6), "pro_away": ("nfl", 21),
                          "college_home": ("ncaa", 194), "college_away": ("ncaa", 130)}}
DEMO = copy.deepcopy(DEMO_INITIAL)
MADE_UP = {"pro": ({"abbr": "HBR", "name": "Harbor City Hawks"}, {"abbr": "IRN", "name": "Iron Valley Miners"}),
           "college": ({"abbr": "SUM", "name": "Summit State Peaks"}, {"abbr": "CPT", "name": "Capitol Tech Comets"})}


def demo_doc():
    doc = {"kind": DEMO["kind"], "playing": DEMO["kind"] != "off", "madeup": DEMO["madeup"]}
    for kind in ("pro", "college"):
        side = {}
        for end in ("home", "away"):
            lg, tid = DEMO["picks"][kind + "_" + end]
            abbr, name = TEAMS[(lg, tid)]
            side[end] = {"l": lg, "id": tid, "abbr": abbr, "name": name}
        side["madeup_home"], side["madeup_away"] = MADE_UP[kind]
        doc[kind] = side
    return doc


def apply_demo(q):
    for k in ("pro_home", "pro_away", "college_home", "college_away"):
        if k in q:
            lg, _, tid = q[k].partition(":")
            if (lg, int(tid or 0)) in TEAMS:
                DEMO["picks"][k] = (lg, int(tid))
    if "madeup" in q:
        DEMO["madeup"] = q["madeup"] == "1"
    if q.get("do") == "start":
        DEMO["kind"] = "college" if q.get("kind") == "college" else "pro"
    elif q.get("do") == "stop":
        DEMO["kind"] = "off"


def panels_doc(ip):
    """GET /gameday/panels, with the keys panels_json writes."""
    light = next(e for e in ENTITIES if e["domain"] == "light")
    on = light["state"] == "ON"
    fw = FIRMWARE
    line = STATE.get("panel_line")
    if line is None:
        g = STATE.get("game") or {}
        line = "Live | {ta} {ts}, {oa} {os}".format(**g) if g.get("s") == "IN" else "No upcoming game"
    return {"me": {"name": STATE["name"], "nick": STATE.get("nick", ""), "ip": ip, "version": STATE["version"].lstrip("v"),
                   "update": fw.get("latest_version", "") if fw.get("state") == "UPDATE AVAILABLE" else "",
                   "page": entity("Select Page")["value"], "line": line, "w": SCREEN["w"], "h": SCREEN["h"],
                   "on": on, "dark": not on or STATE.get("night_now") == "off",
                   "teamup": STATE.get("teamup", "off"), "teamask": STATE.get("teamask", False)},
            "panels": [p for p in PANELS if p["name"] != STATE["name"]], "looking": False}


def screen_frame(page, seq):
    """The /gameday/screen picture: MOCK_SCREEN_DIR/<page>.rgb565 when there is one, else a frame in
    a color for the page and a bar at a column that moves with seq."""
    d = os.environ.get("MOCK_SCREEN_DIR")
    if d:
        f = Path(d) / (page + ".rgb565")
        if f.is_file():
            return f.read_bytes()
    w, h = SCREEN["w"], SCREEN["h"]
    color = (0xF800, 0x07E0, 0x001F, 0xFFE0, 0xF81F, 0x07FF)[sum(page.encode()) % 6]
    px = [0] * (w * h)
    for x in range(w):
        px[x] = px[(h - 1) * w + x] = color
    for y in range(h):
        px[y * w] = px[y * w + w - 1] = color
        px[y * w + 2 + seq % (w - 4)] = 0xFFFF
    return struct.pack("<%dH" % (w * h), *px)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def _send(self, code, ctype, body):
        b = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(b)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(b)

    def _refused(self, path):
        """Answers a page from another address, or at a .local name the panel doesn't have, the way the panel does: True when it was refused."""
        host = self.headers.get("Host", "").split(":")[0].lower().rstrip(".")
        if host.endswith(".local") and host[:-len(".local")] not in (STATE["name"], STATE["addr"]) and not path.startswith("/_"):
            self._send(403, "text/plain", "")
            return True
        origin = self.headers.get("Origin")
        if not origin or origin == "http://" + self.headers.get("Host", "") or path.startswith("/_"):
            return False
        if path in ("/gameday/panels", "/gameday/screen") and HOME_ORIGIN.fullmatch(origin):
            return False
        self._send(403, "text/plain", "")
        return True

    def _json(self, code, doc):
        self._send(code, "application/json", json.dumps(doc))

    def _stall(self, body):
        """Wi-Fi dropping mid-answer: the headers and half the body, then nothing until the page gives up."""
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body[: len(body) // 2])
            self.wfile.flush()
            while self.rfile.read(1):
                pass
        except OSError:
            pass
        self.close_connection = True

    def _hung(self, u):
        """True when the panel is set to hang on this address: logged, then held unanswered until the page drops it."""
        if not HANG[0] or u.path.startswith("/_") or not (u.path + ("?" + u.query if u.query else "")).startswith(HANG[0]):
            return False
        LOG.append({"path": u.path, "q": {k: v[0] for k, v in parse_qs(u.query, keep_blank_values=True).items()}, "hung": True})
        self._held = True
        try:
            while self.rfile.read(1):
                pass
        except OSError:
            pass
        self.close_connection = True
        return True

    def _gone(self, path):
        """True when the panel is set to not answer this path; the connection closes unanswered."""
        if path in ("/_reset", "/_log", "/_leagues", "/_push", "/_serial"):
            return False
        if "down" in FAIL or ("events" in FAIL and path == "/events") or time.time() < DOWN_UNTIL[0]:
            self.close_connection = True
            return True
        return False

    def _serially(self, answer):
        """Answers the request, one at a time and each taking SERIAL["ms"] in serial mode."""
        path = urlparse(self.path).path
        if not SERIAL["ms"] or path.startswith("/_"):
            return answer()
        conn = self._conn = conn_open(self.connection)
        try:
            # The stream's first answer is quick on the panel, and its events
            # go out from the main loop, not the handler.
            if path == "/events":
                return answer()
            with SERIAL_LOCK:
                with CONNS_LOCK:
                    # Closed by an eighth connection while it waited.
                    gone = conn["dropped"]
                    conn["busy"] = not gone
                if gone:
                    self.close_connection = True
                    return
                time.sleep(SERIAL["ms"] / 1000)
                try:
                    answer()
                except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                    # The page went while the request stood in line.
                    self.close_connection = True
                    return
                if not getattr(self, "_held", False):
                    with CONNS_LOCK:
                        SERVED.append(self.command + " " + self.path)
                conn_used(conn)
        finally:
            conn_close(conn)

    def do_GET(self):
        self._serially(self._get)

    def do_POST(self):
        self._serially(self._post)

    def _get(self):
        u = urlparse(self.path)
        if self._gone(u.path) or self._hung(u) or self._refused(u.path):
            return
        if u.path == "/":
            js = "/0.js?demo" if "demo" in parse_qs(u.query, keep_blank_values=True) else "/0.js"
            html = ("<!DOCTYPE html><html><head><meta charset=UTF-8><link rel=icon href=data:>"
                    "<link rel=stylesheet href=/0.css></head><body><script src=" + js + "></script></body></html>")
            return self._send(200, "text/html", html)
        if u.path == "/0.js":
            bundle = "bundle-demo.js" if "demo" in parse_qs(u.query, keep_blank_values=True) else "bundle.js"
            return self._send(200, "text/javascript", (WEB / bundle).read_bytes())
        if u.path == "/gameday/demo":
            return self._json(200, demo_doc())
        if u.path == "/0.css":
            return self._send(200, "text/css", (WEB / "app.css").read_bytes())
        if u.path == "/gameday/state":
            if "state" in FAIL:
                return self._send(500, "text/plain", "")
            return self._json(200, state_view())
        if u.path == "/update/Firmware":
            return self._json(200, FIRMWARE)
        if u.path == "/gameday/keep" and "keep" in STATE:
            return self._json(200, keep_doc())
        if u.path == "/gameday/settings":
            if "settings" in FAIL:
                return self._json(404, {"error": "unknown route"})
            return self._json(200, settings_doc())
        if u.path == "/gameday/wifi":
            if WIFI["list"] is None:
                return self._json(404, {"error": "unknown route"})
            if WIFI["join_in"]:
                WIFI["join_in"] -= 1
                if not WIFI["join_in"] and WIFI["list"]:
                    WIFI["list"][0]["connected"] = True
            doc = {"networks": [dict(n, seen=n["ssid"] in WIFI_NEARBY) for n in WIFI["list"]], "max": 5,
                   "scanning": False, "nearby": copy.deepcopy(WIFI_SCAN) if WIFI["scanned"] else []}
            if WIFI["failed"]:
                doc["failed"] = WIFI["failed"]
            return self._json(200, doc)
        if u.path == "/gameday/picture":
            slot = atoi(parse_qs(u.query).get("slot", ["0"])[0])
            if slot not in PIC_FILES:
                return self._json(404, {"error": "no picture there"})
            kind = next(p["k"] for p in STATE["pics"] if p["s"] == slot)
            return self._send(200, "image/" + kind, PIC_FILES[slot])
        if u.path == "/gameday/screen":
            if "screen" in FAIL:
                return self._json(404, {"error": "unknown route"})
            if "screen_starting" in FAIL:
                return self._json(409, {"error": "starting"})
            # screen_answer.h: a dark screen first, then Effects
            light = next(e for e in ENTITIES if e["domain"] == "light")
            if light["state"] != "ON" or STATE.get("night_now") == "off":
                return self._json(200, {"drawn": "dark"})
            if entity("Select Page")["value"] == "Effects":
                return self._json(200, {"drawn": "effects"})
            if TEXT_BOARD and not PICTURE[0] and entity("Select Page")["value"] == "Scoreboard":
                return self._json(409, {"error": "starting"})
            seq = str(int(time.time() * 2))
            if parse_qs(u.query).get("seq", [""])[0] == seq:
                self.send_response(204)
                self.send_header("Access-Control-Allow-Origin", "*")
                self.end_headers()
                return
            body = screen_frame(entity("Select Page")["value"], int(seq))
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("X-Frame-Size", "%dx%d" % (SCREEN["w"], SCREEN["h"]))
            self.send_header("X-Frame-Seq", seq)
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Expose-Headers", "X-Frame-Seq, X-Frame-Size")
            self.end_headers()
            self.wfile.write(body)
            return
        if u.path == "/gameday/panels":
            if "panels" in FAIL:
                return self._json(404, {"error": "unknown route"})
            return self._json(200, panels_doc(self.server.server_address[0]))
        if u.path == "/gameday/library" and LIB["doc"] is not None:
            q = {k: v[0] for k, v in parse_qs(u.query).items()}
            if "file" in q:
                fid = atoi(q["file"])
                if fid not in LIB["files"]:
                    return self._json(404, {"error": "no picture there"})
                kind = next(it["k"] for it in LIB["doc"]["items"] if it["id"] == fid)
                return self._send(200, "image/" + kind, LIB["files"][fid])
            return self._json(200, LIB["doc"])
        if u.path == "/gameday/report":
            if "report" in FAIL:
                return self._json(404, {"error": "unknown route"})
            if "report_full" in FAIL:
                return self._json(500, {"error": "no room for the report"})
            if "report_stall" in FAIL:
                return self._stall(json.dumps(REPORT).encode())
            return self._json(200, REPORT)
        if u.path == "/events":
            return self._events()
        if u.path == "/_log":
            return self._json(200, LOG)
        if u.path == "/_leagues":
            return self._json(200, [{"key": r["key"], "tab": r["prefix"], "name": r["live_name"][0].upper() + r["live_name"][1:],
                                     "sport": LEAGUE_SPORT[r["key"]], "games": r["key"] in GAME_LEAGUES,
                                     "college": r["logo_dir"] == "ncaa"} for r in leagues()])
        if u.path == "/_serial":
            with CONNS_LOCK:
                return self._json(200, {"ms": SERIAL["ms"], "open": len(CONNS), "served": list(SERVED)})
        self._send(404, "text/plain", "Not Found")

    def _peer_closed(self):
        try:
            ready, _, _ = select.select([self.connection], [], [], 0)
            return bool(ready) and not self.connection.recv(1, socket.MSG_PEEK)
        except OSError:
            return True

    def _events(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        try:
            # ESPHome's first ping sets the browser's reconnect wait to 30 s, so
            # a page that waits for the browser to reopen a dropped stream waits
            # that long here too.
            ping = {"title": "Game Day Scoreboard", "comment": STATE["version"]}
            self.wfile.write(("retry: 30000\nevent: ping\ndata: " + json.dumps(ping) + "\n\n").encode())
            # Marked before the dump: a post that lands while it is written is
            # sent again after it, not lost between the two.
            sent = len(PUSHED)
            for e in ENTITIES:
                self.wfile.write(("event: state\ndata: " + json.dumps(e) + "\n\n").encode())
            self.wfile.flush()
            for tick in itertools.count():
                time.sleep(0.5)
                if "down" in FAIL or "events" in FAIL:
                    return
                conn = getattr(self, "_conn", None)
                if conn:
                    # httpd closes a session the browser closed at once, not
                    # at the next write, so it stops counting against the 7.
                    with CONNS_LOCK:
                        dropped = conn["dropped"]
                    if dropped or self._peer_closed():
                        return
                    conn_used(conn)
                sent = send_pushed(self.wfile.write, sent)
                if tick % 10 == 9:
                    self.wfile.write(b"event: ping\ndata: \n\n")
                self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            return

    def _post(self):
        u = urlparse(self.path)
        if self._gone(u.path) or self._hung(u) or self._refused(u.path):
            return
        pairs = parse_qs(u.query, keep_blank_values=True)
        if u.path == "/_reset":
            n = int(self.headers.get("Content-Length") or 0)
            body = json.loads(self.rfile.read(n) or b"{}")
            LOG.clear()
            reset_state(body.get("state") or {})
            FAIL.clear()
            FAIL.update(body.get("fail") or [])
            PANELS[:] = body.get("panels") or []
            DOWN_UNTIL[0] = 0.0
            HANG[0] = body.get("hang") or ""
            serial = body.get("serial")
            SERIAL["ms"] = SERIAL_MS_DEFAULT if serial is True else int(serial or 0)
            with CONNS_LOCK:
                SERVED.clear()
            PICTURE[0] = bool(body.get("picture"))
            SCREEN["w"], SCREEN["h"] = (int(n) for n in (body.get("screen") or "128x64").split("x"))
            REPORT.clear()
            REPORT.update(copy.deepcopy(REPORT_INITIAL))
            REPORT.update(body.get("report") or {})
            DEMO.clear()
            DEMO.update(copy.deepcopy(DEMO_INITIAL))
            lib_reset(body.get("library"))
            WIFI["list"] = body["wifi"] if "wifi" in body else copy.deepcopy(WIFI_INITIAL)
            WIFI["failed"] = None
            WIFI["scanned"] = False
            WIFI["move_reads"] = int(body.get("wifimove") or 0)
            WIFI["join_in"] = 0
            for e in ENTITIES:
                e.update(copy.deepcopy(next(x for x in ENTITIES_INITIAL if x["id"] == e["id"])))
            if STATE.get("night_now") == "off":
                next(e for e in ENTITIES if e["domain"] == "light")["state"] = "OFF"
            # A rotation that is on starts with its first row up.
            if STATE.get("rot") and not STATE["rotrow"] and not STATE["rotgame"]:
                rot_put(1)
            WIZMOTE["mac"] = "7C:DF:A1:00:00:01"
            if "wizmote" in body:
                wiz = entity("WizMote Status")
                wiz["state"] = wiz["value"] = body["wizmote"]
                WIZMOTE["mac"] = body["wizmote"][len("Paired: "):] if body["wizmote"].startswith("Paired: ") else ""
            # Blanked, not emptied: an open stream counts its place in the list,
            # and would take the first push after this for one it has sent.
            PUSHED[:] = [None] * len(PUSHED)
            SPORT_UP[0] = ""
            return self._json(200, {"ok": True})
        if u.path == "/_sportup":
            s = pairs.get("s", [""])[0]
            SPORT_UP[0] = s if s in SPORTS_UP else ""
            return self._json(200, {"ok": True, "up": SPORT_UP[0]})
        if u.path == "/_keep":
            keep_wait(int(pairs.get("wait", ["0"])[0]))
            return self._json(200, {"ok": True})
        if u.path == "/_wizmote":
            n = int(self.headers.get("Content-Length") or 0)
            body = json.loads(self.rfile.read(n) or b"{}")
            listening = entity("WizMote Auto-Discovery")["value"]
            if body.get("press") and listening:
                WIZMOTE["mac"] = body["press"]
                wizmote_listen_off()
            elif body.get("timeout") and listening:
                wizmote_listen_off()
            return self._json(200, {"ok": True, "paired": WIZMOTE["mac"]})
        if u.path == "/_push":
            # The panel's next board update, which publishes Game Status
            # (gameday-common.yaml on_update) whether or not its text changed.
            e = copy.deepcopy(entity(pairs.get("name", ["Game Status"])[0]))
            if e["name"] == "Game Status":
                e["state"] = e["value"] = STATE.get("status", e["value"])
            # state= sends it with another state, as an update's install does.
            if "state" in pairs:
                e["state"] = pairs["state"][0]
            PUSHED.append(e)
            return self._json(200, {"ok": True})
        if u.path == "/gameday/wifi":
            q = {k: v[0] for k, v in pairs.items()}
            n = int(self.headers.get("Content-Length") or 0)
            form = {k: v[0] for k, v in parse_qs(self.rfile.read(n).decode("utf-8", "replace"),
                                                  keep_blank_values=True).items()}
            LOG.append({"path": u.path, "q": q, "form": form} if form else {"path": u.path, "q": q})
            if WIFI["list"] is None:
                return self._json(404, {"error": "unknown route"})
            nets = WIFI["list"]
            if "ssid" in form:
                ssid = form["ssid"]
                if not ssid or len(ssid.encode()) > 32 or len(form.get("password", "").encode()) > 64:
                    return self._json(400, {"error": "A network name is 1 to 32 characters, a password up to 64."})
                if any(x["ssid"] == ssid and x["connected"] for x in nets):
                    return self._json(400, {"error": "The panel is on that network now."})
                if any(x["ssid"] == ssid for x in nets):
                    return self._json(200, {"ok": True, "added": False})
                nets.insert(1 if nets else 0, {"ssid": ssid, "connected": False})
                del nets[5:]
                return self._json(200, {"ok": True, "added": True})
            if "scan" in q:
                WIFI["scanned"] = True
                return self._json(200, {"ok": True})
            if "switch" in q:
                to = q["switch"]
                if not any(x["ssid"] == to and not x["connected"] for x in nets):
                    return self._json(400, {"error": "The panel can't switch to that network now."})
                WIFI["failed"] = None
                if to in WIFI_BAD:
                    WIFI["failed"] = to
                else:
                    for x in nets:
                        x["connected"] = x["ssid"] == to
                    nets.sort(key=lambda x: not x["connected"])
                return self._json(200, {"ok": True})
            if not q.get("forget"):
                return self._json(400, {"error": "forget, ssid, switch or scan is required"})
            keep = [n for n in WIFI["list"] if n["ssid"] != q["forget"]]
            if len(keep) == len(WIFI["list"]):
                return self._json(404, {"error": "not a saved network"})
            # Forgetting the network the panel is on, with another left, moves
            # it to the top one left (saved_networks.cpp, leave_()).
            gone = next(n for n in WIFI["list"] if n["ssid"] == q["forget"])
            moving = gone["connected"] and len(keep) > 0
            if moving:
                keep = [dict(n, connected=(i == 0 and not WIFI["move_reads"])) for i, n in enumerate(keep)]
                # One more than the GETs that list none: the one that lists it connected.
                WIFI["join_in"] = WIFI["move_reads"] + 1 if WIFI["move_reads"] else 0
            WIFI["list"] = keep
            return self._json(200, {"ok": True, "moving": moving})
        if u.path == "/gameday/picture":
            n = int(self.headers.get("Content-Length") or 0)
            raw = self.rfile.read(n)
            q = {k: v[0] for k, v in pairs.items()}
            LOG.append({"path": u.path, "q": q, "bytes": n, "type": self.headers.get("Content-Type", "")})
            if "delete" in q:
                slot = atoi(q["delete"])
                if PIC_FILES.pop(slot, None) is None:
                    return self._json(404, {"error": "no picture there"})
                STATE["pics"] = [p for p in STATE["pics"] if p["s"] != slot]
                STATE["picroom"] = PIC_MAX
                return self._json(200, {"ok": True})
            return self._json(*add_picture(raw))
        if u.path == "/gameday/library" and LIB["doc"] is not None:
            n = int(self.headers.get("Content-Length") or 0)
            raw = self.rfile.read(n)
            q = {k: v[0] for k, v in pairs.items()}
            LOG.append({"path": u.path, "q": q, "bytes": n, "type": self.headers.get("Content-Type", "")})
            return self._json(*lib_post(raw, q))
        if u.path == "/gameday/keep" and "keep" in STATE:
            n = int(self.headers.get("Content-Length") or 0)
            q = {k: v[0] for k, v in parse_qs(self.rfile.read(n).decode("utf-8", "replace"), keep_blank_values=True).items()}
            LOG.append({"path": u.path, "q": q})
            why = keep_request(q)
            return self._json(400, {"error": why}) if why else self._json(200, keep_doc())
        if u.path == "/gameday/settings":
            n = int(self.headers.get("Content-Length") or 0)
            raw = self.rfile.read(n)
            LOG.append({"path": u.path, "body": raw.decode("utf-8", "replace")})
            if "settings" in FAIL:
                return self._json(404, {"error": "unknown route"})
            if n > SETTINGS_MAX:
                return self._json(400, {"error": "That file is too big to be a settings backup."})
            try:
                doc = json.loads(raw)
            except ValueError:
                return self._json(400, {"error": "Not a settings backup."})
            return self._json(*import_settings(doc))
        if u.path == "/gameday/set":
            if len(self.path) > URI_MAX:
                return self._json(414, {"error": "URI too long"})
            n = int(self.headers.get("Content-Length") or 0)
            if n > FORM_MAX:
                return self._json(400, {"error": "Request size is too big"})
            body = parse_qs(self.rfile.read(n).decode("utf-8", "replace"), keep_blank_values=True)
            q = {k: v[0] for k, v in pairs.items()}
            q.update({k: v[0] for k, v in body.items()})
            LOG.append({"path": u.path, "q": q})
            if "set" in FAIL:
                return self._send(500, "text/plain", "")
            kv = [(k, q[k]) for k in SET_KEYS if k in q]
            if not kv:
                return self._json(400, {"error": "nothing to set"})
            # handle_set_: celebnow the panel won't play now refuses the whole request.
            why = celeb_now_block() if "celebnow" in q else ""
            if why:
                return self._json(409, {"error": CELEB_NOW_WORDS[why], "why": why})
            if ("rotgo" in q or q.get("rothold", "0") != "0") and screen_dark():
                return self._json(409, {"error": "The panel's screen is dark right now, so there's nothing to see.", "why": "dark"})
            apply_set(kv)
            return self._json(200, {"ok": True})
        if u.path == "/gameday/panels":
            team = {k: pairs[k][0] for k in ("teamup", "teamask") if pairs.get(k, [""])[0]}
            if team:
                LOG.append({"path": u.path, "q": team})
                if team.get("teamup", "off") not in TEAM_UP or team.get("teamask", "0") != "0":
                    return self._json(400, {"error": "teamup is off, split or same, and teamask is 0"})
                apply_set([("teamask", "0")] + [(k, v) for k, v in team.items() if k == "teamup"])
                return self._json(200, {"ok": True})
            on = (pairs.get("on") or [""])[0]
            LOG.append({"path": u.path, "q": {"on": on}})
            if on not in ("0", "1"):
                return self._json(400, {"error": "on is 1 or 0"})
            if on == "1" and STATE.get("night_now") == "off":
                STATE["night_now"] = "skipped"
            night_light(on == "1")
            return self._json(200, {"ok": True})
        if u.path == "/gameday/action":
            if len(self.path) > URI_MAX:
                return self._json(414, {"error": "URI too long"})
            n = int(self.headers.get("Content-Length") or 0)
            if n > FORM_MAX:
                return self._json(400, {"error": "Request size is too big"})
            body = parse_qs(self.rfile.read(n).decode("utf-8", "replace"), keep_blank_values=True)
            q = {k: v[0] for k, v in pairs.items()}
            q.update({k: v[0] for k, v in body.items()})
            LOG.append({"path": u.path, "q": q})
            if not q.get("do"):
                return self._json(400, {"error": "do is required"})
            if q["do"] not in ("refresh", "qc", "say", "regulatory", "night_skip", "night_resume", "event_test"):
                return self._json(404, {"error": "unknown action"})
            if q["do"] == "say":
                STATE["say"] = message_clean(q.get("text", ""), LIMITS["kMsgTextMax"], True)
            if q["do"] == "event_test":
                STATE["eventtest"] = {"n": STATE.get("eventtest", {"n": 0})["n"] + 1, "ha": "noha" not in FAIL}
            if q["do"] == "night_skip" and STATE.get("night_now") in ("dim", "off"):
                if STATE["night_now"] == "off":
                    night_light(True)
                STATE["night_now"] = "skipped"
            if q["do"] == "night_resume" and STATE.get("night_now") == "skipped":
                STATE["night_now"] = "dim" if STATE.get("nightscreen") else "off"
                if STATE["night_now"] == "off":
                    night_light(False)
            return self._json(200, {"ok": True})
        if u.path == "/gameday/demo":
            q = {k: v[0] for k, v in pairs.items()}
            LOG.append({"path": u.path, "q": q})
            if not any(k in q for k in DEMO_KEYS):
                return self._json(400, {"error": "nothing to do"})
            apply_demo(q)
            return self._json(200, {"ok": True})
        if u.path.startswith("/gameday/"):
            return self._json(404, {"error": "unknown route"})
        if entity_post_ok(u.path):
            q = {k: v[0] for k, v in pairs.items()}
            LOG.append({"path": u.path, "q": q})
            if not entity_post(u.path, q):
                return self._send(400, "text/plain", "")
            return self._send(200, "text/plain", "")
        self._send(404, "text/plain", "Not Found")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        sys.exit(0 if selftest() else 1)
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    # Python queues 5 connections by default, and Windows resets the ones past that.
    ThreadingHTTPServer.request_queue_size = 128
    host = sys.argv[2] if len(sys.argv) > 2 else "127.0.0.1"
    ThreadingHTTPServer((host, port), Handler).serve_forever()
