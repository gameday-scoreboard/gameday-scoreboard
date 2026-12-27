# IndyCar fixtures

ESPN's public documents for IndyCar (`racing/irl`), cut to the fields
`racing_board.h` and `racing.h` read, for `test_indycar.cpp`. All read on
2026-12-23, the statuses' names a day later.

- `races_*.json`: the site scoreboard
  (`site.api.espn.com/apis/site/v2/sports/racing/irl/scoreboard`) asked for
  by date with `limit=3`.
  - `races_off_season.json`: `dates=20260906-20270325`, the last race of 2026
    and the first two of 2027.
  - `races_milwaukee_2026.json`: `dates=20260829-20270317`, two races at
    Milwaukee on two days and the one after them.
  - `races_indy_500_2026.json`: `dates=20260523-20261210`, the Indianapolis
    500 and the two races after it.
  - `races_two_seasons.json`: all 36 races of 2026 and 2027, without their
    entries.
- `order_indy_500_2026.json`, `order_monterey_2026.json`: the competition
  document on the core API
  (`sports.core.api.espn.com/v2/sports/racing/leagues/irl/events/<id>/competitions/<id>`),
  read after the season. The first has both a 6 and an 06.
- `points_2026.json`: the standings
  (`site.api.espn.com/apis/v2/sports/racing/irl/standings`).
- `indy_500_tape.jsonl.z`: a stand-in for a recorded race, in the shape of
  NASCAR's: `{"t": seconds from 15:00 UTC, "k": "races" | "order" | "status",
  "d": the document}`. The entries, the grid at lap 1 and the finish are
  ESPN's for the 2026 Indianapolis 500. **The laps, the orders between and
  their times are made up**: no IndyCar race has been recorded yet, so how
  often ESPN moves the order in one isn't known.
