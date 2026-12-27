# NASCAR fixtures

ESPN's public documents for the NASCAR Cup (`racing/nascar-premier`), cut to
the fields `racing_board.h` and `racing.h` read, for `test_nascar.cpp`.

- `races_*.json`: the site scoreboard
  (`site.api.espn.com/apis/site/v2/sports/racing/nascar-premier/scoreboard`)
  asked for by date, read on 2026-12-23, the statuses' names a day later.
  - `races_off_season.json`: `dates=20261107-20270215`, the 2026 finale and
    the Clash.
  - `races_daytona_week.json`: `dates=20261222-20270401`, the Clash and the
    two Daytona qualifiers on one night.
  - `races_daytona_day.json`: `dates=20270221-20270610`, the Daytona 500 and
    two races whose time ESPN hasn't set.
  - `races_daytona_2026.json`: `dates=20260215-20260316`, four finished
    races, 45 cars entered in the first. The fourth read on 2026-12-24.
- `order_daytona_2026.json`, `order_miami_2026.json`: the competition document
  on the core API
  (`sports.core.api.espn.com/v2/sports/racing/leagues/nascar-premier/events/<id>/competitions/<id>`),
  read after each race. Four of Daytona's 45 have no place and no grid slot.
- `points_2026.json`: the standings
  (`site.api.espn.com/apis/v2/sports/racing/nascar-premier/standings`), read
  on 2026-12-23.
- `talladega_race_tape.jsonl.z`: the race at Talladega on 2026-10-25 as a
  recorder saw it change, about every 20 s: `{"t": seconds from 10:01:18 UTC,
  "k": "races" | "order" | "status", "d": the document}`. The recorder stopped
  reading the core API at the finish, so the last `order` and `status` are the
  site scoreboard's final order and state in those documents' shape.
