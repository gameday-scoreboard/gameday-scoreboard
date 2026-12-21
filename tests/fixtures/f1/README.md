# F1 fixtures

ESPN's public racing documents, recorded during the 2026 Qatar Grand Prix
weekend, for `test_racing.cpp`.

- `weekend_qatar_race.json`: the site scoreboard for `racing/f1`
  (`site.api.espn.com/apis/site/v2/sports/racing/f1/scoreboard`) at
  2026-11-29 16:41 UTC, with the race running.
- `weekend_miami_sprint.json`: the site scoreboard for the 2026 Miami
  sprint weekend (`?dates=20260501-20260503`), read on 2026-12-09 and
  trimmed with `scripts/espn_fixture_trim.py`. ESPN lists the sprint as
  `{"id": "6", "abbreviation": "SR"}` with no `text`.
- `order_qatar_pre.json`, `order_qatar_mid.json`: the race's competition
  document on the core API
  (`sports.core.api.espn.com/v2/sports/racing/leagues/f1/events/600057450/competitions/401839142`),
  before the start (no `order` yet) and mid-race.
- `status_qatar_in.json`, `status_qatar_final.json`: that competition's
  `/status`, on lap 29 and after the flag.
- `stat_qatar_gap.json`, `stat_qatar_leader.json`, `stat_qatar_lapped.json`:
  one driver's `/competitors/<id>/statistics` each: with a gap to the
  leader, the winner after the flag, and a car a lap down.
- `stat_abudhabi_race_post.json`, `stat_abudhabi_qual_post.json`,
  `stat_abudhabi_lapped_post.json`: one driver's statistics for the 2026
  Abu Dhabi Grand Prix (event 600057451), read on 2026-12-09 after the
  weekend and trimmed: second place in the race (Piastri, competition
  401839147) and in qualifying (Antonelli, 401839146), and 15th in the
  race, a lap down (Camara). Once a session is over ESPN gives the gap
  as `behindTime`, with no `gapToLeader`, and a lapped car `behindLaps`.
- `qatar_race_tape.jsonl.z`: the whole race, zlib-compressed, one JSON line
  per document as the recorder saw it change: `{"t": seconds from the first,
  "k": "order" | "status" | "stat", "id": athlete id for a stat, "d": the
  document}`. The order documents keep only `competitors` (id, order,
  startOrder, vehicle), the statistics only place, gapToLeader,
  lapsCompleted, behindLaps (ESPN's laps down for a lapped car, in 1,025
  of them) and pitsTaken, and each driver's statistics at most one
  every 30 s.

Values the tests expect were read from these files with Python's `json`
module: the podium (Antonelli, Russell, Piastri), the retirements
(Lindblad after 12 laps, Stroll after 26, Alonso after 36) and the lap
changes come from the recording, not from the code under test.
