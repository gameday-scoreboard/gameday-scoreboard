# UFC fixtures

ESPN's public UFC documents, for `test_ufc.cpp` and `heap_budget.cpp`.

The `card_*.json` files are ESPN's site scoreboard for `mma/ufc`
(`site.api.espn.com/apis/site/v2/sports/mma/ufc/scoreboard`). Each was cut
down for size by dropping keys the panel doesn't read (`links`,
`headshot`, `flag`, `logos`, `broadcasts`, `geoBroadcasts`, `venue`,
`leagues`, `season`, `day`, `notes`, `tickets`, `odds`, `situation`, `uid`,
`flags`); everything else is as ESPN sent it. `card_main_r3.json` keeps each
fighter's `flag.href`, which the panel reads.

Recorded on fight night, UFC Fight Night: Adesanya vs Kopylov (event
600062700, 14 bouts), 2026-12-05, times in UTC:

- `card_prefight.json` (15:14): bout 1 final with no finish time yet,
  bout 2 (Park vs Tulio) `STATUS_PRE_FIGHT`.
- `card_walkout.json` (15:16): bout 2 `STATUS_FIGHTERS_WALKING`.
- `card_live_r1.json` (15:22): bout 2 in round 1, 3:32 left.
- `card_break.json` (15:26): bout 2 `STATUS_END_OF_ROUND` after round 1.
- `card_end.json` (15:40): bout 2 `STATUS_END_OF_FIGHT`, before the result.
- `card_before_knockdown.json` (16:41) and `card_knockdown.json` (16:42):
  bout 5 (Rodrigues vs Letho Duclos) in round 1. The second is the first
  read with its knockdown, play 27421, in `details`. A play there has an id
  and a type and names no fighter.
- `card_main_r3.json` (21:28): the main event (Adesanya vs Kopylov, five
  rounds) in round 3, 2:17 left; the co-main final in round 4 at 3:48.
- `card_done.json` (21:46): every bout final.
- `card_r2_late.json` (15:05) and `card_r2_late_end.json` (15:06): bout 1
  (Bryczek vs Daniyalbekov) in round 2 at 0:06, then `STATUS_END_OF_ROUND`
  in round 2 with 0:02 still on the clock, a real end of the round ESPN
  sent late (the next read had round 3 at 4:12).

Recorded before UFC 335 (event 600061401, 13 bouts, Saturday 2026-12-12):

- `card_pre.json` (2026-12-08): every bout scheduled, the early prelims
  at 22:00 UTC and the main card at 02:00 UTC.

Recorded on UFC 335's night, 2026-12-12, times in UTC. ESPN sent "End R2"
for the whole of the first bout's round 2 (Conceição vs Rojas, 401936140),
with round 2's clock running; the bout's core status said the same:

- `card_335_end_r1.json` (22:20:25): `STATUS_END_OF_ROUND`, round 1, no
  clock.
- `card_335_r2_said_end.json` (22:23:45): `STATUS_END_OF_ROUND`, round 2,
  2:27.
- `card_335_r2_said_end_later.json` (22:24:25): the same at 1:47.
- `card_335_end_r2.json` (22:26:25): `STATUS_END_OF_ROUND`, round 2, no
  clock: round 2 over. The next read, at 22:27:45, had round 3 in progress
  at 4:46.

The main event (Oliveira vs Lopes, 401913649), ended by a KO in round 1 at
0:58, on 2026-12-13 UTC:

- `card_335_main_final_left.json` (04:55:05): `STATUS_FINAL`, round 1,
  "4:04", the clock left when the bout stopped.
- `card_335_main_final_official.json` (04:58:25): the same bout at "0:58",
  the official time.

Edited by hand, because no recording has them: ESPN drops a cancelled
bout from the card rather than marking it (no 2026 card had one), and
every recorded card had all its bouts and fighters.

- `card_missing_fighter.json`: `card_pre.json` with the first bout's blue
  corner removed.
- `card_canceled.json`: `card_live_r1.json` with bout 4's status type set
  to `STATUS_CANCELED`, state `post`.
- `card_no_bouts.json`: `card_pre.json` with an empty `competitions`.
- `card_no_events.json`: a scoreboard with no events.

The `bout_*.json` files are single bouts' competition documents on the
core API
(`sports.core.api.espn.com/v2/sports/mma/leagues/ufc/events/<event>/competitions/<bout>`),
as ESPN sent them:

- `bout_title_401831049.json`: UFC 323's co-main (Pantoja vs Royval),
  `matchNumber` 2, with `types` "UFC Flyweight Title".
- `bout_main_401938020.json`, `bout_comain_401933596.json`,
  `bout_prelim_401937586.json`: the 12/5 main event (`matchNumber` 1), the
  co-main (2) and the first prelim (14, "Prelims"), none a title fight.

The `status_*.json` files are single bouts' status documents on the core
API (the address above with `/status`), as ESPN sent them, one for each way
a bout ends. From the 12/5 card, read 2026-12-08: `ko` (401933596, punches),
`sub` (401933601, triangle choke), `unanimous` (401938020) and `split`
(401933598). That card had no other kind, so the rest are from past cards,
read 2026-12-09: `draw` (401867662, Padilla vs Mederos, 2026-04-11),
`no_contest` (401800640, Aspinall vs Gane, 2025-10-25), `majority`
(401830936, Klein vs Rebecki, 2025-10-25), `dq` (401640423, Severino vs
Lima, 2024-03-23) and `doctor` (401698646, Rongzhu vs Padilla, 2024-09-07).
From UFC 335 (2026-12-12): `335_ko_early` (401913649 at 04:54:45 UTC, "4:04",
"KO/TKO" with no description yet) and `335_ko` (the same at 04:58:25, "0:58",
"Punch"), and `cnc` (401936998, Cavalcanti vs Montague, at 23:55:45 UTC,
"could-not-continue" at "2:20", two minutes after it read "Submission" at
"2:52").

- `card_results.json`: those five past bouts as the site scoreboard has
  them, put together by hand under one made-up event.

The `fighter_*.json` files are UFC 335's main event fighters' documents on
the core API (`sports.core.api.espn.com/v2/sports/mma/athletes/<id>`),
recorded 2026-12-09, cut to the fields about the fighter's size and age:

- `fighter_2504169.json`: Charles Oliveira, 5' 10", reach 74", age 37.
- `fighter_4881999.json`: Diego Lopes, 5' 11", reach 72.5", age 31.

Values the tests expect were read from these files with Python's `json`
module (names, records, rounds, clocks, states, `matchNumber`, `types`),
not from the code under test.
