# PFL fixtures

ESPN's public documents for PFL (`mma/pfl`), the same shape as the UFC's
(`../ufc/README.md`), for `test_pfl.cpp` and `heap_budget.cpp`. The cards are
cut to the fields `ufc.h` reads.

`card_*.json` is the site scoreboard
(`site.api.espn.com/apis/site/v2/sports/mma/pfl/scoreboard`), recorded during
PFL Lyon: Lapilus vs. McKee (event 600061422, 14 bouts), 2026-12-19, times in UTC:

- `card_no_weight.json` (17:58:05): bout 6 (Partida vs Pereira) in round 1, 3:00 left. ESPN sent no weight class
  for it.
- `card_walkout.json` (19:09:45): bout 9 (Adiguzel vs Cartwright) walking out.
- `card_clock_stands.json` (19:42:45): bout 10 (Edwards vs Bouafia) in round 1
  at 4:15. The next change, 400 seconds later, was the end of the fight.
- `card_done.json` (21:52:45): every bout final.

`status_*.json` is bout 9's status document on the core API
(`sports.core.api.espn.com/v2/sports/mma/leagues/pfl/events/600061422/competitions/401914116/status`):

- `status_ko.json` (19:25:05): `kotko`, "Ground and Pound", 2:06.
- `status_tko_injury_early.json` (19:34:05): corrected to `tko-injury`,
  "TKO (Injury)", with no description.
- `status_tko_injury.json` (19:35:45): `tko---injury`, "TKO - Injury", as it
  stayed.
