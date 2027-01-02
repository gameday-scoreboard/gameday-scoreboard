# Test fixtures

Recorded from ESPN on 2026-09-05 with a `curl/8.0` User-Agent (ESPN returns
403 to most other agents).

## Trimmed to what the panel reads

Every ESPN document here (the `day_`, `event_`, `scoreboard_`, `schedule_`,
`team_`, `summary_`, `rankings_`, `news_`, `golf_` and `espn_` files and
`f1/`) holds only the fields the panel's parsers read. The scores, clocks,
names, records and plays they use are as ESPN sent them, numbers and key
order included; ESPN's articles and recaps, the betting providers' lines the
panel doesn't show, and the links to pages, photos and videos are gone.
A parse of a trimmed file gives what a parse of the recording gave.

`espn_fields.json` lists those fields: every ArduinoJson filter the parsers
build, merged. `scripts/espn_fixture_trim.py` keeps both in step:

- A new recording: `python3 scripts/espn_fixture_trim.py trim
  tests/fixtures/<file>` before it is committed. `make -C tests` fails on a
  fixture that holds a field no parser reads, and names the command.
- A parser that starts reading a new field: `python3
  scripts/espn_fixture_trim.py learn` rewrites `espn_fields.json` from the
  parsers. A field already trimmed away is gone from the old files, so a
  test of it needs a recording that has it.

`golf_rsm_2026.json` (a course's pars, the cut and rounds to par) and
`plays_*.json` (one list per play) are already shapes of their own, not
ESPN's, and aren't checked.

| File | Source |
| --- | --- |
| `team_nfl_dal.json` | `.../football/nfl/teams/dal` |
| `team_ncaa_bc.json` | `.../football/college-football/teams/103` |
| `scoreboard_nfl.json` | `.../football/nfl/scoreboard` (week 1, all pre) |
| `schedule_nfl_dal.json` | `.../football/nfl/teams/6/schedule`, trimmed to the first 5 events (recorded 2026-09-08) |
| `schedule_ncaa_bc.json` | `.../football/college-football/teams/103/schedule`, trimmed to the first 5 events (recorded 2026-09-08; the first is already final) |
| `scoreboard_ncaa_live.json` | `.../football/college-football/scoreboard?groups=80&limit=200` (mix of pre, in, post) |
| `scoreboard_ncaa_live.json.gz` | `scoreboard_ncaa_live.json` gzipped by Python (file name in the header, mtime 0) |
| `espn_team_nfl_dal.json.gz` | `.../football/nfl/teams/dal` recorded with `Accept-Encoding: gzip` (2026-10-13), trimmed and gzipped again by Python |
| `scoreboard_ncaa_conf_titles.json` | `.../college-football/scoreboard?groups=80&limit=300&dates=20251206`, conference title games, all final (recorded 2026-10-08) |
| `scoreboard_ncaa_cfp_quarterfinals.json` | `.../college-football/scoreboard?groups=80&limit=300&dates=20260101`, CFP quarterfinals at neutral sites (recorded 2026-10-08) |
| `scoreboard_ncaa_cfp_final.json` | `.../college-football/scoreboard?groups=80&limit=300&dates=20260119`, CFP national championship (recorded 2026-10-08) |
| `scoreboard_nfl_wild_card.json` | `.../football/nfl/scoreboard?dates=20260110`, two wild card games (recorded 2026-10-08) |
| `scoreboard_nfl_super_bowl.json` | `.../football/nfl/scoreboard?dates=20260208`, Super Bowl LX (recorded 2026-10-08) |
| `event_ncaa_live.json` | `.../college-football/scoreboard/401871053`, one game on its own: FIU @ JXST, 0:33 left in the 4th (recorded 2026-10-13) |
| `event_nfl_pre.json` | `.../football/nfl/scoreboard/401872999`, CHI @ ATL a week out, with odds (recorded 2026-10-13) |
| `event_nfl_super_bowl.json` | `.../football/nfl/scoreboard/401772988`, Super Bowl LX on its own (recorded 2026-10-13) |
| `event_nfl_ot.json` | `.../football/nfl/scoreboard/401772834`, NYG @ DAL, Final/OT 37-40, period 5 (recorded 2026-11-06) |
| `event_nfl_ot_tie.json` | `.../football/nfl/scoreboard/401772921`, GB @ DAL, Final/OT 40-40: overtime ran out, no winner on either side (recorded 2026-11-06) |
| `event_nfl_pre_dal.json` | `.../football/nfl/scoreboard/401873007`, DAL @ GB four days out, with both records and each side's passing, rushing and receiving leaders (recorded 2026-10-14) |
| `event_nfl_sack_before.json`, `event_nfl_sack.json` | `.../football/nfl/scoreboard/401873045`, NYJ @ KC live, the read before KC sacks G.Smith and the read with it: last play type "Sack", the play's team and the ball both NYJ's (recorded 2026-11-08) |
| `event_nfl_fumble_before.json`, `event_nfl_fumble.json` | `.../football/nfl/scoreboard/401873040`, DAL @ IND live, the read before DAL recovers J.Taylor's fumble and the read with it: "Fumble Recovery (Opponent)", the play's team and the ball both DAL's (recorded 2026-11-08) |
| `event_nfl_interception_before.json`, `event_nfl_interception.json` | `.../football/nfl/scoreboard/401873049`, GB @ NE live, the read before GB intercepts D.Maye and the read with it: "Pass Interception Return", the play's team and the ball both GB's (recorded 2026-11-08) |
| `event_ncaa_pre_weather.json` | `.../college-football/scoreboard/401858498`, RUTG @ NU (24) the morning of the game: week 8, and a forecast with its words in `conditionId` and "33" in `displayValue` (recorded 2026-10-24) |
| `rankings_cfb_20261025.json` | `sports.core.api.espn.com/v2/sports/football/leagues/college-football/rankings/1`, the AP poll for week 9, with a tie at 20 and two newly ranked teams (recorded 2026-10-29) |
| `rankings_mcbb_20261019.json` | `sports.core.api.espn.com/v2/sports/basketball/leagues/mens-college-basketball/rankings/1`, the preseason AP poll, every record 0-0 (recorded 2026-10-29) |
| `news_nfl.json` | `.../football/nfl/news?limit=6`, the league's six latest headlines (recorded 2026-10-29) |
| `schedule_nfl_dal_inseason.json` | `.../football/nfl/teams/6/schedule`, week 9: seven finals (3-4) and ten games ahead (recorded 2026-10-31) |
| `schedule_wnba_dal_offseason.json` | `.../basketball/wnba/teams/3/schedule` after the season: 44 regular-season finals (27-17) and a first-round loss (recorded 2026-10-31) |
| `schedule_mlb_nyy_offseason.json` | `.../baseball/mlb/teams/10/schedule` after the ALDS: the five playoff games only, so the record is the team read's (recorded 2026-10-31) |
| `schedule_mls_cin_2025.json` | `.../soccer/usa.1/teams/18267/schedule?season=2025`: results newest first, draws, and the playoffs named by season type (recorded 2026-10-31) |
| `event_nwsl_final.json` | `.../soccer/usa.nwsl/scoreboard/401934232`, the 2026 NWSL final: KC 2-1 at WAS, two goals in stoppage time, no records (recorded 2026-12-08) |
| `team_nwsl_kc.json` | `.../soccer/usa.nwsl/teams/20907` after the season: no next game, record 16-5-9 (recorded 2026-12-08) |
| `schedule_nwsl_kc_2026.json` | `.../soccer/usa.nwsl/teams/20907/schedule?season=2026`: 30 regular-season games (16-5-9) and three playoff wins, the rounds named "Playoffs - Quarterfinals" to "Playoffs - Championship" (recorded 2026-12-08) |
| `schedule_ncaa_ala_2025_post.json` | `.../college-football/teams/333/schedule?season=2025&seasontype=3`: two playoff games, the second "at the Rose Bowl Presented by Prudential" (recorded 2026-10-31) |
| `schedule_nba_phi_2026_post.json` | `.../basketball/nba/teams/20/schedule?season=2026&seasontype=3`: two playoff series, "East Semifinals - Game 4" last (recorded 2026-10-31) |
| `schedule_mlb_col_missed.json` | `.../baseball/mlb/teams/27/schedule` during the playoffs, for a team that missed them: the season's year and an empty `events` list (recorded 2026-10-31) |

| `schedule_nba_dal_inseason.json` | `.../basketball/nba/teams/6/schedule` in season: seven finals (4-3) and 73 games ahead, NBA Cup notes (recorded 2026-11-03) |
| `schedule_nhl_ana_inseason.json` | `.../hockey/nhl/teams/25/schedule` in season: 14 finals (6-7-1, one overtime loss) and 70 games ahead (recorded 2026-11-03) |
| `schedule_nhl_ana_2026.json` | `.../hockey/nhl/teams/25/schedule?season=2026&seasontype=2`: 82 finals, 15 in overtime and 8 in a shootout, 43-33-6 (recorded 2026-11-03) |
| `schedule_mcbb_ala_2026_post.json` | `.../basketball/mens-college-basketball/teams/333/schedule?season=2026&seasontype=3`: three NCAA tournament games, "Midwest Region - Sweet 16" last (recorded 2026-11-03) |
| `schedule_wcbb_sc_2026_post.json` | `.../basketball/womens-college-basketball/teams/2579/schedule?season=2026&seasontype=3`: six NCAA tournament games, the title game lost last (recorded 2026-12-09) |
| `schedule_mchk_wis_2026_post.json` | `.../hockey/mens-college-hockey/teams/275/schedule?season=2026`, cut to the four NCAA tournament games: "Worcester Regional Final" won, then the final, "NCAA Men's Hockey National Championship", lost (recorded 2026-12-09) |
| `team_mchk_nd.json`, `schedule_mchk_nd.json` | `.../hockey/mens-college-hockey/teams/87` and `.../teams/87/schedule`, Notre Dame the morning it hosts Stonehill a second time: both spell the opponent "STONEHILL", where ESPN's team list has "STO". The schedule is cut to six games, the 3-0 win over Stonehill the night before and the five after it (recorded 2027-01-02) |
| `schedule_wcvb_mia_2026.json` | `.../volleyball/womens-college-volleyball/teams/2390/schedule`: 29 regular-season finals (18-11) and an NCAA first round win, season type 3; the second round loss on 12/4 isn't in it (recorded 2026-12-09) |
| `plays_nba_20261107.json` | `.../basketball/nba/summary?event=<id>` for three 11/7 finals (SA @ POR, HOU @ PHX, ORL @ GS), the play-by-play cut to what the panel's live read carries for each play: `[wallclock (Unix s), type.text, text (scoring plays only), scoreValue, team.id, homeScore, awayScore]`, and each team's id, abbreviation and color. 17 dunks and 9 alley-oops; the big plays test replays it at 10 s reads (recorded 2026-11-08) |
| `golf_competitors.json` | `.../golf/<tour>/scoreboard`, one golfer or two from each of five events, cut to `id`, `athlete.displayName`, `athlete.flag.href`, `score`, and per round `period`, `displayValue` and each hole's `period` and `value`; each event keeps its `id`, `name` and `competitions[0].status`. The 2026 RSM Classic final (Marco Penge, round 1 from the 10th tee), the World Wide Technology Championship in round 2 (Ben James from the 10th tee through 9, Beau Hossler even through 13), the 2026 Masters final (Xander Schauffele from the 1st tee all week; Bryson DeChambeau missed the cut, so round 3 is `"-"` with no holes and there is no round 4), the LPGA CME Group Tour Championship final (Jeeno Thitikul: to-par per round, no holes) and the DP World Australian Open before round 1 (Peter Lonard: no `displayValue`). The last event, id 0, holds two edited copies of Penge, one with `linescores: []` and one with no flag; no recorded golfer had either (the RSM recorded 2026-11-23, the Masters fetched 2026-12-03 from `scoreboard?dates=20260412`, the others by 2026-12-02) |
| `golf_competitor_rsm_raw.json` | one entry of `competitors` from `.../golf/pga/scoreboard` at the 2026 RSM Classic final: Michael Thorbjornsen, the biggest of the 147 golfers (7,705 B as ESPN sent him, statistics and all, before the trim). `test_golf_scores` and the `golf_competitor` heap case read it through the golfer filter (recorded 2026-11-23) |
| `golf_competitor_rsm_greyserman_raw.json` | one entry of `competitors` from the same RSM final recording: Max Greyserman, whose round 1 on the Plantation course has an eagle 3 on its par 5 18th (`scoreType` "-2"). `test_golf_moments` reads it through the golfer filter to fire an eagle from ESPN's own hole par on a course the read's pars don't fit (recorded 2026-11-23) |
| `golf_rsm_field.json` | `.../golf/pga/scoreboard` at the 2026 RSM Classic final, the whole field of 147 golfers cut to `id`, `athlete.displayName` and each round's `period` and `displayValue`, for places after each round (recorded 2026-11-23) |

The other six `schedule_*` files recorded on 2026-10-31 (not `schedule_mlb_col_missed.json`), and the four recorded on 2026-11-03, keep only the fields a schedule parse reads
(every event, each cut to its date, season type, week, status, notes,
broadcast and both sides' id, abbreviation, side, winner and score; the
2026-11-03 ones also keep the status's period, for hockey's overtime losses).

Event ids the tests rely on are listed at the top of `test_parse.cpp`.

`pictures/` holds the picture card's test files (`test_picture.cpp`,
`fuzz_picture.cpp`, the device page tests), made with Pillow 11.1 on
2026-10-29: `noise.gif` (64x32, two interlaced frames of 256-color noise,
so the LZW code size reaches 12 bits), `box_d2.gif` and `box_d3.gif` (a red
box stepping 20 px right over four 128x64 frames cropped to what changed,
disposal 2 and 3), `still.gif` (a yellow box on a transparent 40x30),
`wide.gif` (129x64), `blue.png` (64x32) and `tall.png` (64x65).
`clip_upright.webm` (90x160), `clip_turned.mp4` (160x90 with a quarter
turn, as a phone films upright) and `clip_square.webm` (96x96) are 1 s of
ffmpeg's `testsrc2`, made on 2026-12-29 and 2026-12-30.
`gaps.webm` (red at 0 s, green at 2 s, blue at 5 s) and `gap-after-two.webm`
(red at 0 s, green at 1.16 s, blue at 1.24 s, green at 3.5 s) have one frame
for each color, as a phone's screen recording does while nothing moves.
`still.webm` (red at 0 s, green at 1 s, blue at 7.5 s and 8.4 s), made with
ffmpeg on 2027-01-01, stands still for 6.5 s, longer than the page waits on a
play that has stalled.

A bowl team's reads, college football 2026-12-13 to 12-18: Alabama (333, SEC,
`groups=8`) against Cincinnati (Big 12) in the Gasparilla Bowl, 12/18 at
2:30 PM Eastern. `test_bowl_team` reads all six:

| File | Source |
| --- | --- |
| `team_ncaa_ala_bowl.json` | `.../college-football/teams/333` at 2:03 PM Eastern on 12/18: the bowl is `nextEvent`, at a neutral site |
| `team_ncaa_ala_bowl_live.json` | The same at 2:33 PM, 3 minutes after the listed kickoff: no `nextEvent`, and the record still 9-3 |
| `scoreboard_ncaa_bowl_live.json` | `.../college-football/scoreboard?groups=8&dates=20261218` at 5:33 PM Eastern: the bowl live, 34-17 in the 4th |
| `scoreboard_ncaa_bowl_final.json` | The same at 6:18 PM: Final, 37-27, the records 10-3 and 6-7 |
| `schedule_ncaa_ala_2026_post.json` | `.../college-football/teams/333/schedule` at 6:18 PM on 12/18. Since 12/13 the URL answers with the postseason (`type` 3) alone: the bowl, final |
| `scoreboard_ncaa_sec_bowls.json` | The 12/18 scoreboard URL above, recorded 2026-12-13. For a day and a half ESPN answered it with all 12 SEC bowl and playoff games, 12/18 to 1/2 |

Game summaries (`.../summary?event=<id>`, the document the Game leaders card
reads at halftime and the final), recorded 2026-10-28. Each is trimmed to its
`header`, `leaders` and `boxscore`; the plays, drives, videos and news that
make up most of the 400 KB to 1.2 MB document are gone.

| File | Source |
| --- | --- |
| `summary_nfl_final.json` | 401873009 DAL @ PHI, Final (10/26): passing, rushing and receiving leaders both sides |
| `summary_ncaa_final.json` | 401858274 PITT @ MIA, Final (10/24), college football's leaders |
| `summary_nba_final.json` | 401909877 BKN @ BOS, Final/OT (10/27): points, assists and rebounds |
| `summary_nba_half.json` | 401909887 HOU @ MIL at halftime |
| `summary_nba_no_leaders.json` | 401909889 DEN @ NO at halftime, with the `leaders` block removed by hand |
| `summary_nhl_final.json` | 401892585 CBJ @ PHI, Final/OT (10/27): goals, assists and points |
| `summary_nhl_end2.json` | 401892596 PHI @ WSH at the end of the 2nd |
| `summary_mlb_final.json` | 401908045 MIL @ TB, Final/12 (10/27): no `leaders`; `boxscore.players` with the batting and pitching groups |

MLB, recorded 2026-10-07 (postseason) from the single-event endpoint
`.../baseball/mlb/scoreboard/<event id>` that per-event leagues poll:

| File | Source |
| --- | --- |
| `event_mlb_top.json` | 401908016 LAD @ ATL, Top 7th, 2-1 count, two out, runner on second |
| `event_mlb_bottom.json` | 401908016, Bot 6th, 1-1 count, one out, runner on second |
| `event_mlb_end.json` | 401908016, End 5th (stale count left in the situation) |
| `event_mlb_final.json` | 401907992 CLE @ CHW, Final 9-3, series line |
| `event_mlb_pre.json` | 401908005 MIL @ SD, pre-game with probable pitchers and odds |
| `event_mlb_final_12.json` | 401908045 MIL @ TB, Final/12 (recorded 2026-11-06) |
| `event_mlb_suspended_final.json` | 401696561 ATL @ CIN, the 2025 Speedway Classic: suspended by rain in the 1st inning and finished the next day, so the document reads Final with `wasSuspended` on the competition (recorded 2026-11-06) |
| `event_mlb_hr_before.json`, `event_mlb_hr.json` | 401907987 TB @ NYY, the polls either side of a two-run home run (Top 6th) |
| `team_mlb_atl.json` | `.../baseball/mlb/teams/15` (next event is the game in progress) |

A document carrying a live rain-delay or suspended status cannot be
recorded after the fact: ESPN re-serves a finished game as Final (the
Speedway Classic in the table above is the proof), and a scan of every 2026 day
scoreboard on 2026-11-06 found no event still carrying a delayed or
suspended status. Capturing one still needs a `curl` while a game is
sitting in the delay.

Soccer, from the single-event endpoint `.../soccer/<league>/scoreboard/<event id>`.
Brazilian Serie A (`bra.1`, the same document shape as MLS and the Premier
League) recorded live 2026-10-08; the rest recorded 2026-10-08 from past and
upcoming games:

| File | Source |
| --- | --- |
| `event_soccer_first_half.json` | 401841249 SAO @ CRU, 25', 0-0, a yellow card each |
| `event_soccer_halftime.json` | 401841257 VAS @ BOT, HT, VAS 1-0 |
| `event_soccer_second_half.json` | 401841253 MIR @ BRA, 90', 1-1, MIR red card at 28' |
| `event_soccer_stoppage.json` | 401841255 COR @ INT, 90'+2', INT 2-1, status name `STATUS_IN_PROGRESS` |
| `event_soccer_full_time.json` | 401841255, FT, INT win 2-1 |
| `event_epl_pre.json` | `soccer/eng.1` 401879268 LEE @ ARS, pre-game with the three-way moneyline |
| `event_mls_pre.json` | `soccer/usa.1` 761847 DC @ MIA, pre-game |
| `event_epl_final.json` | 401878779 ARS @ SUN, FT 0-2, SUN red card, ARS penalty at 90'+7' |
| `event_mls_final.json` | 761829 SD @ MIA, FT 2-2 (a draw) |
| `event_soccer_pens.json` | `soccer/uefa.champions` 401862897 ARS @ PSG, 2026 final, 1-1, PSG win 4-3 on penalties |
| `event_soccer_aet.json` | `soccer/fifa.world` 760500 CPV @ ARG, AET 3-2, own goal at 111' |
| `team_epl_ars.json` | `.../soccer/eng.1/teams/359` |
| `team_mls_mia.json` | `.../soccer/usa.1/teams/20232` |
| `event_laliga_pre.json` | `soccer/esp.1` 401882809 ALA @ SEV, pre-game (recorded 2026-11-06) |
| `event_bundesliga_pre.json` | `soccer/ger.1` 401884739 BMG @ HSV, pre-game (recorded 2026-11-06) |
| `event_seriea_pre.json` | `soccer/ita.1` 401874815 UDI @ VEN, pre-game (recorded 2026-11-06) |
| `event_ligue1_pre.json` | `soccer/fra.1` 401876405 STR @ TOU, pre-game (recorded 2026-11-06) |
| `event_ligamx_pre.json` | `soccer/mex.1` 401876910 JUA @ ASL, pre-game (recorded 2026-11-06) |
| `event_laliga_final.json` | `soccer/esp.1` 401882761 LEV @ GET, FT 1-0, a penalty at 90'+1' (12/20, recorded 2026-12-24) |
| `event_bundesliga_final.json` | `soccer/ger.1` 401884698 SGE @ B04, FT 4-1, SGE a red card (12/19, recorded 2026-12-24) |
| `event_seriea_final.json` | `soccer/ita.1` 401874836 BOL @ FIO, FT 1-3, FIO a red card (12/20, recorded 2026-12-24) |
| `event_ligue1_final.json` | `soccer/fra.1` 401876372 LILL @ LOR, FT 2-0, LILL a red card (12/13, recorded 2026-12-24) |
| `event_ligamx_final.json` | `soccer/mex.1` 401877051 LEO @ SAN, FT 1-2, an own goal and a red card (11/21, recorded 2026-12-24) |
| `event_ligamx_live.json` | `soccer/mex.1` 401840944 TIJ @ CAZ, 52', 1-1, cut from the web.archive.org copy of `.../soccer/mex.1/scoreboard` taken 2026-04-19 00:17 UTC, while it was played |
| `event_laliga_live.json` | `soccer/esp.1` 748396 SEV @ BET, 84', 2-1, cut from the web.archive.org copy of `.../soccer/esp.1/scoreboard` taken 2026-03-01 19:18 UTC, while it was played |
| `event_seriea_live.json` | `soccer/ita.1` 737067 PAR @ TOR, 36', 1-1, cut from the web.archive.org copy of `.../soccer/ita.1/scoreboard` taken 2026-03-13 20:23 UTC, while it was played |
| `event_bundesliga_live.json` | `soccer/ger.1` 746930 RBL @ HSV, 45'+3', 1-1, cut from the web.archive.org copy of `.../soccer/ger.1/scoreboard` taken 2026-03-01 19:18 UTC, while it was played |
| `event_ligue1_live.json` | `soccer/fra.1` 746656 REN @ BRE, 90'+1', 3-4, cut from the web.archive.org copy of `.../soccer/fra.1/scoreboard` taken 2026-04-04 18:55 UTC, while it was played |
| `event_ligamx_leg1.json` | `soccer/mex.1` 401938871 GDL @ CAZ, the first leg of the 2026 Apertura final, FT 2-1 (12/10, recorded 2026-12-24) |
| `event_ligamx_leg2_pens.json` | `soccer/mex.1` 401938872 CAZ @ GDL, the second leg: GDL 2-1 after extra time, 3-3 over both, CAZ win 5-4 on penalties. ESPN gives the total in `aggregateScore` (12/13, recorded 2026-12-24) |
| `event_ligamx_leg2_level.json` | `soccer/mex.1` 401931987 MTY @ GDL, a semifinal's second leg, FT 1-1 and 1-1 over both. GDL, the better seed, went on; ESPN names no winner (12/6, recorded 2026-12-24) |
| `event_ligamx_leg1_live.json` | `soccer/mex.1` 401870486 GDL @ UANL, a quarterfinal's first leg, 72', 3-1, cut from the web.archive.org copy of `.../soccer/mex.1/scoreboard` taken 2026-05-03 02:43 UTC |
| `event_ucl_leg2_live.json` | `soccer/uefa.champions` 401862896 ATM @ ARS, a semifinal's second leg, 53', 1-0 and 2-1 over both, cut from the web.archive.org copy of `.../soccer/uefa.champions/scoreboard?dates=20260505-20260519` taken 2026-05-05 20:11 UTC |
| `schedule_ligamx_caz_2026.json` | `.../soccer/mex.1/teams/218/schedule?season=2026`, after the Apertura: 17 games (10-2-5) and three rounds of two legs, the final won on penalties; the links ESPN puts with each score left out (recorded 2026-12-24) |
| `schedule_ligamx_gdl_2026.json` | `.../soccer/mex.1/teams/219/schedule?season=2026`, the same from the side that lost the final (recorded 2026-12-24) |
| `schedule_ligamx_caz_2025.json` | `.../soccer/mex.1/teams/218/schedule?season=2025`: a whole season, the Apertura and then the Clausura, each with its own playoffs (recorded 2026-12-24) |
| `event_ucl_pre.json`, `event_uel_pre.json` | `soccer/uefa.champions` 401915278 SLP @ FCP, 1/19/2027, and `soccer/uefa.europa` 401915475 OLM @ CEL, 1/21/2027 (recorded 2026-12-24) |
| `event_ucl_final.json` | `soccer/uefa.champions` 401915369 FCP @ LIV, FT 1-2, the league phase (12/9, recorded 2026-12-24) |
| `event_uel_final.json` | `soccer/uefa.europa` 401915498 CEL @ OMON, FT 2-3, the league phase (12/10, recorded 2026-12-24) |
| `event_ucl_live.json` | `soccer/uefa.champions` 401862578 ARS @ B04, a round of 16 first leg, 21', 0-0, cut from the web.archive.org copy of `.../soccer/uefa.champions/scoreboard` taken 2026-03-11 18:06 UTC |
| `day_uel_live.json`, `event_uel_live.json` | the web.archive.org copy of `.../soccer/uefa.europa/scoreboard` taken 2025-09-24 19:47 UTC, seven games on and two over, and one of them, 757805 NFO @ BET, 45', 2-1 |
| `event_ucl_leg2_final.json` | `soccer/uefa.champions` 401862895 PSG @ MUN, a semifinal's second leg, FT 1-1 and 6-5 to PSG over both (5/6/2026, recorded 2026-12-24) |
| `event_uel_leg2_final.json` | `soccer/uefa.europa` 401858779 CEL @ VFB, a playoff's second leg: CEL win 0-1 and go out 4-2 (2/26/2026, recorded 2026-12-24) |
| `event_ucl_cup_final.json` | `soccer/uefa.champions` 401862897 ARS @ PSG, the 2026 final, 1-1 and 4-3 on penalties (5/30/2026, recorded 2026-12-24) |
| `day_ucl_20261209.json` | `.../soccer/uefa.champions/scoreboard?dates=20261209`, nine finals of one night, seven with the same kickoff (recorded 2026-12-24) |
| `team_ucl_fcp.json`, `team_uel_cel.json` | `.../soccer/uefa.champions/teams/437` and `.../soccer/uefa.europa/teams/256` (recorded 2026-12-24) |
| `schedule_ucl_psg_2025.json` | `.../soccer/uefa.champions/teams/160/schedule?season=2025`: the league phase (4-2-2) and five rounds, the final won on penalties; the links ESPN puts with each score left out (recorded 2026-12-24) |
| `schedule_uel_cel_2025.json` | `.../soccer/uefa.europa/teams/256/schedule?season=2025`: the league phase (3-2-3) and a playoff lost over two legs; the links left out (recorded 2026-12-24) |
| `event_eflc_pre.json` | `soccer/eng.2` 401880073 SOU @ CHA, 12/26 (recorded 2026-12-24) |
| `event_eflc_final.json` | `soccer/eng.2` 401880081 BLK @ SOU, FT 3-2, a penalty and a red card (12/19, recorded 2026-12-24) |
| `event_eflc_live.json` | `soccer/eng.2` 401872576 MID @ HUL, the 2026 promotion final, 73', 0-0, cut from the web.archive.org copy of `.../soccer/eng.2/scoreboard` taken 2026-05-23 16:04 UTC, while it was played |
| `event_eflc_leg2.json` | `soccer/eng.2` 401871355 HUL @ MIL, a promotion semifinal's second leg, 0-2 and 0-2 over both (5/11/2026, recorded 2026-12-24) |
| `event_wsl_pre.json` | `soccer/eng.w.1` 401902837 BHA @ ARS, 1/10/2027 (recorded 2026-12-24) |
| `event_wsl_final.json` | `soccer/eng.w.1` 401902839 EVE @ MNC, FT 5-1 (12/20, recorded 2026-12-24) |
| `schedule_eflc_hul_2025.json` | `.../soccer/eng.2/teams/306/schedule?season=2025`: 46 games (21-10-15), the promotion semifinal over two legs and the final; the links ESPN puts with each score left out (recorded 2026-12-24) |
| `team_eflc_sou.json`, `team_wsl_ars.json` | `.../soccer/eng.2/teams/376` and `.../soccer/eng.w.1/teams/19973` (recorded 2026-12-24) |
| `team_laliga_rma.json` | `.../soccer/esp.1/teams/86` (recorded 2026-11-06) |
| `team_bundesliga_mun.json` | `.../soccer/ger.1/teams/132` (recorded 2026-11-06) |
| `team_seriea_mil.json` | `.../soccer/ita.1/teams/103` (recorded 2026-11-06) |
| `team_ligue1_psg.json` | `.../soccer/fra.1/teams/160` (recorded 2026-11-06) |
| `team_ligamx_ame.json` | `.../soccer/mex.1/teams/227` (recorded 2026-11-06) |
| `team_ucl_ars.json` | `.../soccer/uefa.champions/teams/359`: the same club's next Champions League game |
| `team_uel_ars.json` | `.../soccer/uefa.europa/teams/359`: a club not in the competition gets HTTP 200 with no `nextEvent` |
| `schedule_mls_mia.json` | `.../soccer/usa.1/teams/20232/schedule?fixture=true`, trimmed to the first 2 events (without `fixture=true` the endpoint lists past results) |
NBA (preseason) and WNBA (semifinals), recorded 2026-10-07 from
`.../basketball/{nba,wnba}/scoreboard/<event id>`:

| File | Source |
| --- | --- |
| `event_nba_live.json` | 401914123 MIN @ IND, 8:27 3rd, 74-73 |
| `event_nba_final.json` | 401914123, Final 123-112 |
| `event_nba_clock.json` | 401908620 MIL @ OKC, 12.3 1st (tenths, no minutes) |
| `event_nba_end.json` | 401908620, End of 1st |
| `event_nba_pre.json` | 401914129 GS @ POR, pre-game with odds |
| `event_nba_pre_leaders.json` | 401909853 MIA @ CHA, regular-season pre-game with each side's points, rebounds and assists per game leaders (recorded 2026-10-24) |
| `event_wnba_live.json` | 401918297 NY @ ATL, 4.5 2nd, ATL leads series 1-0 |
| `event_wnba_half.json` | 401918297, Halftime |
| `event_wnba_ot.json` | 401918297, 20.8 OT |
| `event_wnba_final.json` | 401918297, Final/OT 101-98 (series line not yet updated) |
| `team_nba_ind.json` | `.../basketball/nba/teams/11` (next event is the game in progress) |
| `team_wnba_ny.json` | `.../basketball/wnba/teams/9` (next event is the game in progress) |

The G League, recorded 2026-12-24 from `.../basketball/nba-development/`, with
no game live that day:

| File | Source |
| --- | --- |
| `event_gleague_pre.json` | `scoreboard/401914719`, MCC @ NOB on 12/27, whose logo has an address of its own (`/guid/`) |
| `event_gleague_ot_final.json` | `scoreboard/401914690` RCITY @ SAN, Final/OT 123-119 (12/12): tied at 115, so the first to 122 won; Rip City has no color |
| `event_gleague_finals.json` | `scoreboard/401867657` GBO @ STO, "G League Finals - Game 2" (4/10/26), series 2-0 |
| `day_gleague_20261213.json` | `scoreboard?dates=20261213`, seven finals, two "Final/OT" |
| `team_gleague_val.json` | `teams/129713`, Valley, no color; its next game is 12/27 at MXC |
| `schedule_gleague_gbo_2026_post.json` | `teams/9/schedule?season=2026&seasontype=3`: Greensboro's five playoff wins, "East 1st Round" to "G League Finals - Game 2" |
| `summary_gleague_ot.json` | `summary?event=401914690`, its leaders and box score |

The UFL, recorded 2026-12-24 from `.../football/ufl/`, between seasons: ESPN's
2026 documents hold scores and no plays, drives or leaders, and no game under
way has been recorded yet:

| File | Source |
| --- | --- |
| `event_ufl_ot.json` | `scoreboard/401857550` DAL @ BHAM, 17-21 (5/9/26), Final/OT: tied at 17, two good tries to none |
| `event_ufl_bowl.json` | `scoreboard/401857566` DC @ LOU, "United Bowl" (6/13/26), 20-27 on a neutral field |
| `day_ufl_20260509.json` | `scoreboard?dates=20260509`, two finals |
| `team_ufl_bham.json` | `teams/126073`, Birmingham, 4-6 with no next game |
| `schedule_ufl_bham.json` | `teams/126073/schedule`, its ten 2026 games |
| `summary_ufl_ot.json` | `summary?event=401857550`, with no leaders in it |

Men's college volleyball, recorded 2026-12-24 from
`.../volleyball/mens-college-volleyball/`, before its season: no match under
way has been recorded yet:

| File | Source |
| --- | --- |
| `event_mcvb_pre.json` | `scoreboard/401938179` RWC @ PSU, the season's first match (1/6/27); Roberts Wesleyan has no logo and no color |
| `event_mcvb_final5.json` | `scoreboard/401833864` UCI @ LBSU, Final 3-2 (4/17/26) |
| `event_mcvb_title.json` | `scoreboard/401870476` UCI vs HAW, "NC Men's Volleyball Tournament - Final", 1-3 (5/11/26) |
| `day_mcvb_20260424.json` | `scoreboard?dates=20260424`, five finals and an event with nothing in it (`{}`) |
| `team_mcvb_uci.json` | `teams/300`, UC Irvine; its next match is 1/7/27 against NJIT |
| `schedule_mcvb_uci.json` | `teams/300/schedule`, 27 matches to come |
| `schedule_mcvb_uci_2026.json` | `teams/300/schedule?season=2026`, 21-9 with four NCAA tournament matches, all season type 2 |

Men's college basketball, recorded 2026-10-07 between seasons from
`.../basketball/mens-college-basketball/scoreboard/<event id>`. ESPN serves a
past game only in its final state, so there is no live college fixture:

| File | Source |
| --- | --- |
| `event_mcbb_final.json` | 401856600 CONN @ MICH, 2026 national championship, Final 69-63 |
| `event_mcbb_ot.json` | 401851437 PENN @ YALE, Ivy League final, Final/OT 88-84 |
| `event_mcbb_pre.json` | 401925733 OAK @ MICH, 2026-27 opener, pre-game |
| `team_mcbb_mich.json` | `.../basketball/mens-college-basketball/teams/130` (next event is the opener) |

Women's college basketball, recorded 2026-11-06 with the season just
started, from `.../basketball/womens-college-basketball`. The women's game
plays quarters: the event documents' `format.regulation.periods` is 4
(the men's say 2), and the final's line scores have four entries a side.
Like the men's, the ungrouped scoreboard lists only the ranked teams'
games (2 of the day's 45), so the day document was recorded with the
Division I group:

| File | Source |
| --- | --- |
| `team_wcbb_uconn.json` | `.../basketball/womens-college-basketball/teams/41` (next event is Iowa at UConn on 2026-11-08) |
| `event_wcbb_pre.json` | `.../scoreboard/401919954`, Stonehill at Notre Dame, scheduled for that night |
| `event_wcbb_final.json` | `.../scoreboard/401827322`, Texas Tech at Cincinnati, Final 71-60 on 2026-01-10 |
| `day_wcbb_20261106.json` | `.../scoreboard?groups=50&limit=300&dates=20261106`, all 45 Division I games: 42 scheduled, one live, one at halftime, one at the end of a period |
NHL, recorded 2026-10-07 and 2026-10-08 UTC from the single-event endpoint
`.../hockey/nhl/scoreboard/<event id>`:

| File | Source |
| --- | --- |
| `event_nhl_live.json` | 401892455 COL @ WPG, 3:21 left in the 1st, 0-0, a delay of game penalty as the last play |
| `event_nhl_end.json` | 401891830 PIT @ WSH, End of 1st (status END_PERIOD, the intermission), 2-1 WSH |
| `event_nhl_late_intermission.json` | 401892697 MIN @ TOR, 2026-11-12, late in the second intermission: status IN_PROGRESS, period 3, displayClock "20:00", shortDetail "20:00 - 3rd", the last play still "End of 2nd Period" (type "Period End") before the puck drops, 2-2 |
| `event_nhl_faceoff.json` | 401892698 COL @ OTT, 2026-11-12, the first read after the puck dropped for the 3rd: 19:41, the faceoff as the last play (the read before was "20:00 - 3rd" with "End of 2nd Period"), 2-1 OTT |
| `event_nhl_final.json` | 401891830 PIT @ WSH, Final 5-3 WSH |
| `event_nhl_pre.json` | 401892456 EDM @ ANA, pre-game with odds and O/U |
| `event_nhl_final_so.json` | 401803369 PIT @ CAR, 2026-03-10, Final/SO 5-4 CAR (recorded after the fact) |
| `event_nhl_final_2ot.json` | 401869781 OTT @ CAR, 2026 playoffs, Final/2OT 3-2 CAR, series line (recorded after the fact) |
| `event_nhl_goal.json` | 401892674 FLA @ BOS, 2026-11-08, 3:55 left in the 1st, 3-0 BOS, a goal as the last play (Geekie, with athletesInvolved; no period or clock on the play) |
| `event_nhl_hattrick_final.json` | 401892640 DAL @ WSH, 2026-11-03, Final 6-5 DAL, Robertson's hat trick: the game's goal leaders list every scorer with the player's id and count (recorded 2026-11-08, after the fact). test_celeb_hockey.cpp puts it back in the 3rd period with his count at 1 to 4 for the reads around his third goal |
| `team_nhl_edm.json` | `.../hockey/nhl/teams/6` (next event is the EDM @ ANA game above) |

`football_golden.txt` is written by the host tests (`GOLDEN_WRITE=1`) and
pins football's output; see `golden_football.cpp`.

Next-game look-ahead, recorded 2026-10-08 ~14:50Z:

| File | Source |
| --- | --- |
| `team_nhl_pit_post.json` | `.../hockey/nhl/teams/16`, still naming the 10/7 final the next morning |
| `day_nhl_20261009.json` | `.../hockey/nhl/scoreboard?dates=20261009` (PIT @ CBJ among four games) |
| `day_mlb_20261009.json` | `.../baseball/mlb/scoreboard?dates=20261009` (an off day: no games) |

Recorded 2026-10-12 during LAD @ MIL (postseason, Bot 3rd), when ESPN's team
endpoint had already moved on to the next game:

| File | Source |
| --- | --- |
| `team_mlb_mil_live.json` | `.../baseball/mlb/teams/8`, nextEvent is 401908032 MIL @ LAD on 10/14 |
| `day_mlb_20261012.json` | `.../baseball/mlb/scoreboard?dates=20261012`, 401908031 LAD @ MIL in progress, CLE @ TB pre |

Soccer does the same. Recorded 2026-10-12 during CRU @ BRA in Brazil's Serie A
(25', no MLS or Premier League game was on). The team's fixture list
(`.../schedule?fixture=true`) still listed the game on now first:

| File | Source |
| --- | --- |
| `team_bra_cru_live.json` | `.../soccer/bra.1/teams/2022`, nextEvent is 401841276 CRU @ GRE on 10/18 |
| `day_bra_20261012.json` | `.../soccer/bra.1/scoreboard?dates=20261012`, 401841260 CRU @ BRA in progress, CAP @ CHA and BOT @ CFC full time |

College football does the same. Recorded 2026-10-17 at 12:40 PM Central
during FLA @ TEX (halftime):

| File | Source |
| --- | --- |
| `team_ncaa_tex_live.json` | `.../football/college-football/teams/251`, nextEvent is 401856732 MISS @ TEX on 10/24, group 8 (SEC) |
| `day_ncaa_20261017.json` | `.../college-football/scoreboard?groups=8&dates=20261017`, 401856724 FLA @ TEX and MSST @ LSU in progress, five SEC games to come |
| `day_mcbb_20261106.json` | `.../mens-college-basketball/scoreboard?groups=7&dates=20261106` (recorded 2026-11-03), ten Big Ten games to come, every one non-conference: 401920685 CONN vs MICH among them |

The NFL does not. Recorded 2026-10-22 at 10:32 PM Central, NE @ CHI final,
and two minutes later ECU @ MEM (college) in overtime:

| File | Source |
| --- | --- |
| `team_nfl_chi_post.json` | `.../football/nfl/teams/3`, nextEvent is still 401873010 NE @ CHI, Final 30-24 |
| `team_ncaa_mem_live.json` | `.../football/college-football/teams/235`, nextEvent is 401862814 ARMY @ MEM on 10/31 while 401862807 ECU @ MEM is in overtime |

College football games with no kickoff time yet, recorded 2026-10-14. ESPN
lists them at midnight Eastern with `timeValid: false` and a `shortDetail` of
"TBD" (Iowa, team 2294, is off on 10/17, so its next game is one of them):

| File | Source |
| --- | --- |
| `team_ncaa_iowa_tbd.json` | `.../football/college-football/teams/2294`, nextEvent is 401858497 IOWA @ MINN on 10/24, time TBD |
| `scoreboard_ncaa_tbd.json` | `.../college-football/scoreboard?groups=5&dates=20261024`, three TBD games and three with times (the day before, 20261023, has none) |
| `event_ncaa_tbd.json` | `.../college-football/scoreboard/401858497`, the TBD game on its own |
| `schedule_ncaa_iowa_tbd.json` | `.../college-football/teams/2294/schedule`, trimmed to events 6 to 12: the 10/9 final, five TBD games, then 11/27 at 12:00 PM EST |

Recorded 2026-10-15 at 9:41 AM Central (NBA preseason), for the rotation's
later-today cards:

| File | Source |
| --- | --- |
| `day_nba_20261015.json` | `.../basketball/nba/scoreboard?dates=20261015`, two games to come: TOR @ NY (no TV listed) and OKC @ HOU (NBA TV) |

A past day for each league the live games scan and the team-day read had
no day for, recorded 2026-12-08 with `?dates=` (`test_league_days`). Every
game in them is a final:

| File | Source |
| --- | --- |
| `day_wnba_20260830.json` | `.../basketball/wnba/scoreboard?dates=20260830`, four finals: 401857186 MIN @ ATL 81-89 first, 401857189 CON @ DAL 71-97 last |
| `day_mls_20261028.json` | `.../soccer/usa.1/scoreboard?dates=20261028`, fourteen finals at "FT", four of them draws (PHI @ NSH 0-0), by kickoff, with games at the same time not in event id order (761917 COL @ SJ before 761916 HOU @ SEA) |
| `day_epl_20261031.json` | `.../soccer/eng.1/scoreboard?dates=20261031`, eight finals, two draws, BHA winning 1-0 at MNC, and Sunderland's color in capitals (`EB172B`) |
| `day_nwsl_20261108.json` | `.../soccer/usa.nwsl/scoreboard?dates=20261108`, the two playoff semifinals: SEA @ GFC 0-1 and POR @ WAS 1-4, with no records and both of the second game's colors `000000` |
| `day_mchk_20261205.json` | `.../hockey/mens-college-hockey/scoreboard?dates=20261205`, 27 finals, six "Final/OT" (#1 WISC 5-4 at #2 MICH among them), 14 with a ranked side, no team colors except Augustana's `"NULL"` |
| `event_pwhl_pre.json` | DET at OTT (401935397) out of `.../hockey/pwhl/scoreboard?dates=20261223`, recorded 2026-12-23 at 16:47 UTC, seven hours before it started. The PWHL's games have no plays, shots or leaders, no team colors, and records with overtime wins and losses ("0-2-1-2") |
| `event_pwhl_live_2nd.json` | The same game live at 12:29 of the 2nd, 0-2. The day's scoreboard was saved once a minute, and these are its row for the game |
| `event_pwhl_live_end2.json` | The same at "End of 2nd", 1-2: the goal was counted a minute after the period ended |
| `event_pwhl_live_end3.json` | The same at "End of 3rd", 3-3: two goals counted in one read |
| `event_pwhl_live_ot.json` | The same at 1:40 of overtime, 3-3 |
| `event_pwhl_live_level.json` | The same at 02:51 UTC, over in overtime: "Final/OT", `completed`, still 3-3 with no winner. ESPN counted the goal within the next quarter hour |
| `event_pwhl_live_final.json` | The same at 03:06 UTC, settled: OTT 4-3. The records still leave the game out |
| `event_pwhl_final_so.json` | BOS 2, TOR 1 on 2026-12-12 (401935370), out of `.../hockey/pwhl/scoreboard?dates=20261212`: "Final/SO", the shootout's extra goal in the score |
| `event_pwhl_final_3ot.json` | MIN 0, MTL 1 on 2026-05-05 (401935214), out of `.../hockey/pwhl/scoreboard?dates=20260505`: a playoff game (season type 3) won in a third overtime, period 6 |
| `day_pwhl_20261223_level.json` | `.../hockey/pwhl/scoreboard?dates=20261223` recorded at 02:51 UTC: DET at OTT "Final/OT" 3-3, BOS at SEA not started |
| `day_pwhl_20261223.json` | The same day recorded at 05:59 UTC: both games final, records brought up to date |
| `team_pwhl_ott.json` | `.../hockey/pwhl/teams/135280` recorded 2026-12-24: the next game, and a record that counts regulation wins and losses only ("0-2") |
| `schedule_pwhl_ott_2026.json` | `.../hockey/pwhl/teams/135280/schedule?season=2026`, season types 2 and 3: 30 games, 9-8-1-12, then the playoffs to the final Ottawa lost |
| `event_wchk_pre.json` | BST at BC on 2026-12-31 (401903853), out of `.../hockey/womens-college-hockey/scoreboard?dates=20261231` a week before: no team colors, like the PWHL |
| `event_wchk_so.json` | BU 4, UNH 4 on 2026-10-09 (401903982), out of `.../hockey/womens-college-hockey/scoreboard?dates=20261009`: "Final/SO" at period 5: a conference shootout, which leaves the score and the result level |
| `event_wchk_conf2ot.json` | BU 1, NE 2 on 2026-02-28 (401862335), out of `.../hockey/womens-college-hockey/scoreboard?dates=20260228`: "Final/2OT": a conference quarterfinal, still season type 2, so period 5 is an overtime |
| `event_wchk_title.json` | The 2026 title game (401862338), out of `.../hockey/womens-college-hockey/scoreboard?dates=20260322`: WIS 3, OSU 2, season type 3 |
| `event_wchk_noscore.json` | UNNY at RPI on 2026-01-24 (401814041), out of `.../hockey/womens-college-hockey/scoreboard?dates=20260124`: closed without a score: "Final", 0-0, period 0 |
| `day_wchk_20261009.json` | `.../hockey/womens-college-hockey/scoreboard?dates=20261009`: 16 finals, a "Final/SO" among them |
| `team_wchk_msu.json` | `.../hockey/womens-college-hockey/teams/24059` recorded 2026-12-24: Minnesota State, whose women have their own ESPN id |
| `schedule_wchk_wis_2026_post.json` | `.../hockey/womens-college-hockey/teams/275/schedule?season=2026&seasontype=3`, cut to the three NCAA tournament games, the title won |
| `schedule_wchk_rpi_2026.json` | `.../hockey/womens-college-hockey/teams/2528/schedule?season=2026`: 35 games, two of them closed without a score |

College baseball and college softball (`test_college_diamond.cpp`), recorded
2026-12-24 from `.../baseball/college-baseball` and
`.../baseball/college-softball`, neither in season. The four marked *set
back* are a recorded final put back to one of the plays of its own recorded
play list, in the shape MLB's games have while they are on. ESPN's own
document for a college game in progress hasn't been recorded yet.

| File | Source |
| --- | --- |
| `event_cbase_final.json` | 401874453, OU 13 at UNC 2, the last game of the 2026 Men's College World Series, "OU wins series 2-1" |
| `event_cbase_extra14.json` | 401847285, UGA 9 at MISS 7, "Final/14", the second game of a doubleheader |
| `event_cbase_regional.json` | 401873840, ALA 9 at OKST 7, "Final/11", its note "NCAA Baseball Championship - Tuscaloosa Regional - Alabama advances to Super Regional" |
| `event_cbase_tenrun.json` | 401847894, UNC 13, DUKE 0, "Final/7" on the ten-run rule: DUKE has seven innings and UNC six |
| `event_cbase_tie.json` | 401848140, ECU 3 at UNC 3, "Final/5", called and left a tie, no innings listed |
| `event_cbase_noletters.json` | 401854255, Kentucky State (no `abbreviation`, no color, a logo by number) at EKU, "Final/7", no innings listed |
| `event_cbase_smallschool.json` | 401856340, Chaminade (no `abbreviation`, no color) at HAW, "Final/7" |
| `event_cbase_pre.json` | 401948108, M-OH at ECU on 2027-02-19, the first game of a doubleheader |
| `event_cbase_pre_tbd.json` | 401950822, DSU at TNTC on 2027-02-20, "TBD" with `timeValid` false |
| `event_cbase_hr_before.json`, `event_cbase_hr.json` | 401874453 *set back* to the pitch before K. Branch's three-run home run in the top of the 8th, and to the home run |
| `day_cbase_20260531.json` | `/scoreboard?dates=20260531`, trimmed to three regional finals, two after ten innings and one after eleven |
| `day_cbase_20270219.json` | `/scoreboard?dates=20270219`, trimmed to three games to come: M-OH at ECU twice, and CLEM and TEX in the "Shriners Children's College Showdown" |
| `team_cbase_tex.json` | `/teams/126`, its next game 401939632 |
| `event_csoft_final.json` | 401873593, TEX 4 at TTU 1, the last game of the 2026 Women's College World Series, "TEX wins series 2-0" |
| `event_csoft_final10.json`, `summary_csoft_final10.json` | 401873585, NEB 5, ARK 3, "Final/10", and its game summary |
| `event_csoft_final5.json` | 401873582, TTU 8, MSST 0, "Final/5" on the eight-run rule |
| `event_csoft_tie.json` | 401846192, UTAH 2 at UCF 2, "Final/9", left a tie, no innings listed |
| `event_csoft_pre.json` | 401948373, TXST and ALA on 2027-02-11, softball's opening day |
| `event_csoft_walkoff_before.json`, `event_csoft_walkoff.json` | 401873585 *set back* to the pitch before A. Kuszak's two-run home run in the bottom of the 10th, and to the home run |
| `day_csoft_20260528.json` | `/scoreboard?dates=20260528`, the four games of the Women's College World Series' first day |
| `team_csoft_tex.json` | `/teams/538`, its next game 401948397 |

Golf leaderboards (`test_golf_leaderboard.cpp`), recorded 2026-12-03 from
`site.web.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=<tour>&event=<id>`.
Each whole document is about 275 KB, so these keep events[0]'s id, name,
tournament (with the cut), status and courses, and
competitions[0]'s id, status and a few golfers. Each golfer keeps id,
sortOrder, status, score, linescores and athlete.displayName and flag; the
other golfers, links, league, broadcasts, leaders, statistics and headshots
are dropped. Nothing in what is kept was edited.

| File | Source |
| --- | --- |
| `golf_lb_rsm.json` | `league=pga&event=401850981`, the RSM Classic after the final: Seaside (host, par 70) and Plantation (par 72), cut -2 with 66 through. Golfers: Marco Penge (in the playoff, round 5, start hole 0), Denny McCarthy (round 4 from the 10th tee), Nick Hardy (from the 1st), Zach Bauchou (missed the cut, no thru) and Cameron Champ (withdrew in round 1: STATUS_CUT with "WD") |
| `golf_lb_masters.json` | `league=pga&event=401811941`, the 2026 Masters after the final: Augusta National, par 72, cut +4 with 50 through. Golfers: Xander Schauffele (finished) and Bryson DeChambeau (missed the cut) |
| `golf_lb_aus.json` | `league=eur&event=401921632`, the Australian Open before round 1: Kingston Heath, whose 15th ESPN lists as a par 3 of 492 yards, cut round 2 not made yet. Golfer: James Marchesani, off the 10th tee at 8:55 PM UTC |
| `golf_lb_hero_live.json` | `league=pga&event=401850982`, the Hero World Challenge during round 1, recorded live at 2:01 PM CT on 2026-12-03: Albany GC (par 72), no cut; Xander Schauffele through 12 and Tiger Woods through 13 (`in`), Akshay Bhatia done for the day (`post`, thru 18) |

Recorded 2026-12-02, the 2026 RSM Classic final, for `test_golf_moments.cpp`:

| File | Source |
| --- | --- |
| `golf_rsm_2026.json` | `.../golf/pga/scoreboard` and `.../golf/leaderboard`, reduced to the Seaside course's par and yards per hole, the cut, every golfer's rounds to par (`field`, 147) and hole by hole strokes for the top 40 (`golfers`, holes in hole order) |

Not from ESPN: `set_cases.json` is a table of `POST /gameday/set` requests and
the settings they leave in `/gameday/state`. `test_set.cpp` runs it through
`set_request.h`, and `tests/web/mock_device.py --selftest` through the device
page's mock, so the two answer the same way. Add a case there when a set key
or its limits change.

Not from ESPN either: `api/` is the panel's own HTTP API as the companion
app sees it. `state.json` is a `GET /gameday/state` document with every key
the firmware can send, so it has some together that a real panel never sends
at once (favorites rows next to the team's upcoming games, a reason for an
empty board next to a live game).
`wifi.json` is `GET /gameday/wifi`, `set_params.json` every `POST
/gameday/set` parameter and `actions.json` every `POST /gameday/action` verb
(`demo` and `demo_stop` only in demo builds). `settings.json` is `GET
/gameday/settings`, the backup, and `crash.json` is `GET /gameday/crash`, the
crash report `scripts/crash_report.py` and the help desk read.

The key lists say which keys exist; two more files say what they hold.
`types.json` gives the JSON type of every key in `state.json`, `wifi.json`,
`settings.json` and `crash.json` (`bool`, `int`, `number`, `string`, `object`,
`array`, or a list like `["int", "null"]`), with `favs[]` for an array's
elements. `set_forms.json` gives every `POST /gameday/set` parameter's form,
like `HH:MM` or `league:id`, with values the firmware takes (`ok`) and
refuses (`bad`). `test_api.cpp` fails when a fixture's value doesn't have
its type, when the firmware's health and wifi objects don't, and when
`parse_set` disagrees with an `ok` or `bad` value. `python3
scripts/api_types.py check <panel>` compares a live panel with `types.json`,
and `python3 scripts/api_types.py seed` rebuilds it from the fixtures.

`test_api.cpp` fails when the firmware and these files disagree, and the
companion app's tests read them, so a firmware change to the API updates
them in the same PR. `GET /gameday/heap` (a bench reading) and
`/gameday/demo` (demo builds only) are not part of the API the apps use and
have no fixture.

Golf, from the tours' scoreboard documents (`.../golf/<tour>/scoreboard`),
recorded 2026-11-06 at about 16:55 UTC while all three events were in
their second round, and a final read back with `?dates=20261101`:

| File | Source |
| --- | --- |
| `scoreboard_pga_20261106.json` | `.../golf/pga/scoreboard`, World Wide Technology Championship, round 2 in progress: Ben James leads at -11, through 9 of round 2 (the PGA document carries hole-by-hole linescores) |
| `scoreboard_lpga_20261106.json` | `.../golf/lpga/scoreboard`, TOTO Japan Classic, round 2 complete for the day: Nasa Hataoka leads at -12 (no hole-by-hole linescores in this document) |
| `scoreboard_eur_20261106.json` | `.../golf/eur/scoreboard`, Abu Dhabi Aldar Championship, round 2 complete for the day: Tyrrell Hatton leads at -12 |
| `scoreboard_pga_final_20261101.json` | `.../golf/pga/scoreboard?dates=20261101`, VidantaWorld Mexico Open, Final: Andrew Novak won at -25; 52 of the 120 competitors have only two rounds (the cut) |
| `scoreboard_pga_20261121_suspended.json` | `.../golf/pga/scoreboard`, The RSM Classic recorded 2026-11-21 as weather stopped round 3: the event is still `in` while the competition reads "Round 3 - Suspended", state `post`; the full 592 KB document, the size the heap budget's `poll_golf` case measures |
| `scoreboard_pga_team_20260426.json` | `.../golf/pga/scoreboard?dates=20260426`, the Zurich Classic of New Orleans final: a team event whose competitors are pairs (`type` "team", "Smalley/Springer" at -30) with no athlete; trimmed to the first 12 pairs, statistics removed |
| `scoreboard_pga_20261123_r4_done.json` | `.../golf/pga/scoreboard`, The RSM Classic recorded 2026-11-23 at 13:10 CT: "Round 4 - Play Complete" with four golfers tied at -16, the event still `in`; every golfer kept, trimmed to the keys the card reads (so are the rest below) |
| `scoreboard_pga_20261123_playoff.json` | The same document at 13:15: "Playoff - In Progress", which ESPN calls period 5; the four in it have a period 5 line with no score |
| `scoreboard_pga_20261123_final.json` | The same at 13:45, Final: Marco Penge won the playoff and is listed first, still at -16 like the three he beat |
| `scoreboard_pga_20261124_next.json` | `.../golf/pga/scoreboard` recorded 2026-11-24: the next event, Hero World Challenge, `pre` with no `competitors` key |
| `scoreboard_pga_20260614_final.json` | `.../golf/pga/scoreboard?dates=20260614`, RBC Canadian Open, Final: Brooks Koepka withdrew in round 4 and is listed next to last at -6, his round 4 line "-" |
| `scoreboard_lpga_20260830_final.json` | `.../golf/lpga/scoreboard?dates=20260830`, FM Championship, Final: the 77 who missed the cut have lines for rounds 1, 2 and 4 |
| `scoreboard_eur_20261125_pre.json` | `.../golf/eur/scoreboard` recorded 2026-11-25, before the BMW Australian PGA Championship: `pre` with 156 golfers, all at "E" |
| `scoreboard_eur_20260906_final.json` | `.../golf/eur/scoreboard?dates=20260906`, Omega European Masters, Final after a playoff (round 5): the 84 who missed the cut have empty lines for rounds 3 and 4 |
| `scoreboard_lpga_20260531_final.json` | `.../golf/lpga/scoreboard?dates=20260531`, ShopRite LPGA Classic, a 54-hole Final: the 64 who missed the cut have lines for rounds 1 and 2 |
| `scoreboard_pga_20260924_presidents_cup.json` | `.../golf/pga/scoreboard?dates=20260924`, the Presidents Cup, Final: two sides (`type` "team", USA 17 and INTL 13) and 30 matches, the first kept |

## The problem report

`report/report-waveshare.json` is `GET /gameday/report` (components/gameday/report_page.cpp)
recorded on 2026-12-06 from a Waveshare test panel, two 64x64 panels, a few
seconds after an update, before the log object carried `level`. The device
page tests (tests/web/report.spec.js) read it through mock_device.py and
check the form shows it and sends it as it is.

`networks/` holds the starting inputs for `fuzz_networks.cpp`, the saved
Wi-Fi list's fuzz target, written by hand on 2026-12-08. The first byte
picks the start: even starts from an empty list, odd reads the next 496
bytes as the list in flash. Steps follow, each an op byte, a name and a
password (`fuzz_networks.cpp`, `step()`, has the encoding). `steps.in` fills
the list past five with joins and adds, switches, boots with a new password
in ESPHome's slot, forgets the network it is on and reboots through a
damaged byte. `flash.in` starts from a two-network list in flash. An input
the fuzzer stops on goes here too, as a regression case, named after what
it found.

`pirate_grand_junction.json` is a Pirate Weather reply for Grand Junction,
Colorado, at 7:19 AM on 2023-09-12, recorded by the
[Huginn](https://github.com/huginn/huginn) project
(`spec/data_fixtures/weather.json`, MIT license) and cut here to the fields
`pirate.h` reads, numbers unchanged.

`tomorrow_florida.json` is one Tomorrow.io reply with the weather now, the
hours and the days, put together from three replies recorded on 2022-04-16
by the [pytomorrowio](https://github.com/raman325/pytomorrowio) project
(`tests/fixtures/timelines_*.json`, MIT license), cut to the fields
`tomorrow_io.h` reads. The place isn't recorded; the times are in US Eastern.
The numbers are as recorded; the sunrises and sunsets were added by hand.
