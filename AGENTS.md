# Notes for coding agents

ESPHome firmware for a standalone sports scoreboard on an ESP32-S3
driving HUB75 LED panels: the NFL, college football, MLB, the NBA, the
WNBA, men's and women's college basketball, women's college volleyball,
the NHL, men's college hockey, MLS, the Premier League and the NWSL, plus
golf leaderboards (PGA Tour, LPGA, DP World Tour), Formula 1 weekends and
UFC fight cards. It follows games from ESPN's public API by itself and
serves its own settings page. CONTRIBUTING.md has the same ground for
people; this file is the short version.

## Layout

- `firmware/gameday-waveshare.yaml` (the Waveshare ESP32-S3-RGB-Matrix,
  the board ready-made scoreboards ship on) and `firmware/gameday.yaml`
  (MoonHub75 pinout, for DIY boards) are the two release builds. Each
  only names itself and picks a pin map from `firmware/controllers/`;
  everything else is in `firmware/gameday-common.yaml`.
  The installer offers both builds, Waveshare first, and setup on the
  device page asks a panel built at home which panels it drives; the Waveshare build ran on a board for the first time on 2026-11-25.
  `firmware/gameday-waveshare-demo.yaml` and `firmware/gameday-demo.yaml`
  add the scripted demo
  (`firmware/pages/demo.yaml`) for test builds; they are never released.
- `components/gameday`: ESPN fetching, parsing and game logic (C++).
- `components/panel_layout`: the panel layout, one to four 64x64 modules, applied at
  boot from a saved preference.
- `components/saved_networks`: the up-to-five Wi-Fi networks the panel
  remembers (ESPHome keeps one), handed to the Wi-Fi component at boot.
- `firmware/pages`: the LVGL pages drawn on the panel.
- `firmware/web`: the device page. `bundle.js` is generated from `app.js`,
  `panels.js` (finds the other panels on the network, for the page to list)
  and `app.css`.
- `docs/site`: the installer and support site. Every page needs its own
  title, description, canonical link and share tags;
  `python3 scripts/site_seo.py check docs/site` lists what's missing.
  `docs/site/diy` is the page for DIY owners (boards, panels, wiring);
  keep it in step with `firmware/controllers/` and the README's Hardware
  section. The Site workflow publishes `main`'s pages, or `docs-current`'s
  while it has all of `main` (docs/wiki/README.md, Publishing).
- `docs/wiki`: the documentation site (Astro + Starlight). The
  gameday-scoreboard/docs repo publishes this repo's `main`, or
  `docs-current` (`main` plus early docs fixes), to
  docs.gameday-scoreboard.com on GitHub Pages. Pages are markdown under
  `docs/wiki/src/content/docs/`; `docs/wiki/README.md` has the
  conventions.
- `scripts`: generators (`build_web.py`, `build_teams.py`,
  `build_team_colors.py`, `build_timezones.py`, `build_home_teams.py`),
  release notes and
  factory tools.
- `tests`: host tests for the parser and game logic, and Playwright tests
  for the device page in `tests/web`.

## Build and test

- ESPHome 2026.12.3, the version CI pins (`ESPHOME_VERSION` in
  `.github/workflows/build.yml`). Use `esphome compile
  firmware/gameday-waveshare.yaml` (and gameday.yaml) to check a change;
  `esphome config` misses C++ errors.
- Host tests: `make -C tests` (needs g++). CI also builds
  `make -C tests replay` and runs the `--selftest` of the scripts listed
  under "Script selftests" in `build.yml`, and of
  `tests/web/mock_device.py`, which checks the device page's mock against
  `tests/fixtures/set_cases.json`, the same table the host tests run
  through `components/gameday/set_request.h`.
- `make -C tests sanitize` builds and runs every host test under the address,
  undefined behavior and leak sanitizers, as CI's "Parser tests, memory
  checked" job does. It empties `tests/build` first.
- The companion apps keep copies of `tests/fixtures/api/`. `make -C tests`
  fails when the firmware's `/gameday/*` API differs from it (`test_api`),
  and when `firmware/web/app.js` uses an ESPHome entity or select option
  that `entities.json` lacks, or the file lists one the page or firmware
  dropped (`scripts/entity_fixture.py`; its `panel <ip>` mode checks a live
  panel). A change there is an API change for the apps.
- `tests/fixtures/api/settings_list.json` lists every setting, screen and
  action in one place, with the day each reached dev. After changing the
  fixtures, run `python3 scripts/settings_list.py write`. `make -C tests`
  fails until the file matches them and the device page uses each entry
  (or `device_page_skips` gives the reason it doesn't). The phone apps' CI
  reads dev's copy and fails once an entry is a few days old there and the
  app's copy of the fixtures still lacks it.
- A struct saved with `make_preference<T>` or `nvs_set_blob` keeps its size:
  on ESP32 a blob of another length fails to load, so every setting in it
  resets at the update. Use its spare bytes, or save the new fields under a
  new preference key. Each has a `static_assert(sizeof(T) == <number>)`
  beside it; `python3 scripts/saved_size_lint.py .` (CI runs it) fails for
  one without.
- A panel that restarted from a crash, a watchdog or a brownout keeps the
  report in flash (`components/crash_report`, `GET /gameday/crash`).
  `python3 scripts/crash_report.py <panel>` prints it and decodes the
  backtrace with the release's ELF.
- Fuzzing: `make -j3 -C tests fuzz` runs mutated ESPN documents and set
  requests through the parsers under the address and undefined behavior
  sanitizers for 60 seconds a target, three targets at a time, as CI
  does on every PR into `dev` that changes more than docs, and on every
  other run;
  `make -C tests fuzz-long` runs 30 minutes a target. clang with libFuzzer
  makes it coverage guided; other compilers get a random mutator. A crash
  leaves its input in `tests/build/crash-*`; pass that file to
  `tests/build/fuzz_espn` (or `fuzz_set`) to replay it, and add a host test
  with the fix.
- Size budget: CI's "Size budget" job checks each build's flash (the OTA
  image), static internal RAM and ELF sections, and the memory each ESPN
  read takes on the host (`make -C tests heap`, `tests/heap_budget.cpp`),
  against `firmware/budget.json` (its `about` text has the rules). Flash
  fails over 90% of the build's OTA slot, and needs the repo owner's
  approval when one PR adds more than 32 KB. Once the release is past its
  flash allowance, a PR needs approval for the flash it adds itself, and
  that approval still holds after `dev` grows (the 32 KB rule takes the
  exact figure). Static internal RAM and heap are held against dev's own
  last build, the way flash is: a PR that adds more than 1 KB of static
  RAM to a build, or of heap to a read, needs the owner's approval, so RAM
  a change saves stays saved with no number to lower. The `static_ram` and
  `heap` numbers in budget.json are ceilings: going over fails, raising
  one (with the reason in `about`) needs the owner's approval, and they
  are lowered only when a release is cut. If `dev` itself is over one, a
  PR that adds nothing to that figure still passes; the next PR that adds
  to it fails, and so does the promotion. JSON documents fail over `json_ceiling`, or over the
  read's own `json` cap where budget.json gives one, and when one grows
  more than `max_growth.json` against dev's last build. The job summary has the
  tables, room left in the OTA slot and the section diff; the
  `budget-report` artifact has the same figures as JSON. To see what
  moved the bytes, read "Where the bytes went" at the end of that summary:
  on a pull request into dev it lists, for waveshare, each component whose
  flash or RAM changed against the same dev run, and the 20 symbols that
  changed most. It is ESPHome's `analyze-memory` analysis, run by
  `scripts/memory_report.py` on the finished build (the `memory-waveshare`
  artifact has every symbol), and it never fails the job. Locally:
  after a compile, run `python scripts/memory_report.py extract
  firmware/.esphome/build/gameday-waveshare a.json` with the ESPHome
  venv's python, the same on the other build, then
  `python3 scripts/memory_report.py diff a.json b.json`.
  `python3 scripts/size_budget.py seed <sizes folder>` prints ceilings with
  10% headroom (at least 1 KB); `release-baseline <sizes folder> <tag>
  --current <dev sizes folder>` resets the release block when a release is
  cut and, from the figures of dev's newest complete Build run in the
  second folder, lowers each RAM ceiling to dev's use plus 1 KB; CI checks that the new
  tag is a later release tag and that the baseline matches what its Build
  run measured.
- Release rehearsal: `python3 scripts/rehearse_release.py` runs the steps of
  `build.yml`'s publish job, `site.yml` and `discord.yml`'s release post with
  nothing published. CI's "Release rehearsal" job does it on each PR's own
  firmware. A new action or `gh` command in those steps is added to the
  script's stand-ins too, or the rehearsal fails.
- Device page tests: in `tests/web`, `npm ci` and
  `npx playwright install chromium` once, then `npm test`. The mock
  answers every request at once; `"serial": true` in a test's reset body
  has it answer one at a time on 7 sockets, as a panel does, for a change
  to what the page asks for and when (`mock_device.py` explains it).
- After editing `firmware/web/app.js`, `panels.js` or `app.css`, run
  `python scripts/build_web.py` and commit `bundle.js` and `bundle-demo.js`.
  CI fails if either is stale.
- `components/gameday/teams.h`, `team_colors.h` and `timezones_parsed.h`
  are generated by `build_teams.py`, `build_team_colors.py` and
  `build_timezones.py`. Rerun the script rather than editing them by hand.
- `firmware/web/home_teams.json`, the metro areas and each state's
  colleges that setup offers as home teams, is generated by
  `build_home_teams.py` from the hand-written `scripts/home_metros.txt`.
  After `build_teams.py` changes a pro league, put any new team in a metro
  there; after it adds a college, run `build_home_teams.py --fetch` to read
  the school's state from ESPN. Then `build_web.py`. CI's `--check` fails
  until both are done. The phone apps copy the file and
  `tests/fixtures/home_cases.json`, the lookup cases every copy runs.
- `components/gameday/league_switches.h` says which leagues a build has. A
  new league merges switched off: its row in `leagues.h`, its teams, its
  metros and its row in `app.js` are all in the source, and an owner build
  has none of it. Leave it out of `kNoTeamLeagues` (`set_request.h`), the
  leagues a panel with nothing picked scans. Its own code goes inside
  `#if LEAGUE_X()` in C++ and `// #if X` to `// #endif` in `app.js`, its own
  tests inside `#if LEAGUE_X()`. CI builds and tests with every league on as
  well, on each pull request. To do the same here, run
  `python scripts/switch_leagues.py all` and put the files it changed back
  before you commit. `python scripts/switch_leagues.py on laliga` turns one
  on for owners: commit what it changes, and add the league's teams to
  `home_cases.json`.

## Memory in C++

A panel runs for months between restarts, and its internal RAM is shared
with Wi-Fi, TLS, LVGL and the ESPHome API. Each allocation and free of a
different size fragments that heap: the free total can look fine while
the largest free block shrinks until a TLS or Wi-Fi buffer no longer
fits, and the panel stops reading scores or restarts. The device page
shows both figures on one line, the free memory and its "largest piece";
in Home Assistant they are "Free Heap (internal)" and "Largest Free Block
(internal)". These rules follow ESPHome's own (the `embedded-memory`
skill under `.agents/skills` in esphome/esphome), adapted to this
firmware. They apply to code a PR adds or changes. Moving existing code
over is its own PR, never a side effect of another change.

- **Where memory comes from.** Plain `new`, `malloc`, `std::string` and
  `std::vector` take internal RAM in this build. PSRAM is for anything
  big or long lived: `espn::psram_alloc`, `PsramAllocator`, `PsVector`
  (`components/gameday/psram.h`), `PsString` (gameday.h), ESPHome's
  `RAMAllocator` (PSRAM first by default) and `json::SpiRamAllocator`
  for JSON documents (`json_allocator()` in `espn_parse_impl.h`). A
  `std::string` member of a struct kept in PSRAM still puts any text
  longer than 15 characters in internal RAM.
- **ESPN reads** allocate on every read by design: the JSON document and
  the lists of games are in PSRAM, and `make -C tests heap` caps the
  internal RAM one read takes (the Size budget's host heap figures) and
  the number of blocks it asks for (`kMaxAllocs` in
  `tests/heap_budget.cpp`). A new parser field that is a `std::string`
  counts against both.
- **No heap allocation after setup in code that runs over and over:**
  `loop()`, LVGL lambdas and draw code, intervals and timers, web
  request handlers. Format text into a `char` buffer with `snprintf`,
  not with `std::string` concatenation or `std::to_string`, and keep a
  buffer that is reused as a member sized once.
- **Sizes known at build time** use `std::array`, or ESPHome's
  `StaticVector<T, N>` for a `push_back` interface. A size known once at
  startup uses `FixedVector<T>` with one `init(n)`. A byte buffer is a
  single allocation, not a `std::vector<uint8_t>` unless it has to grow:
  a `psram_alloc` pointer, or a `std::unique_ptr<uint8_t[]>` for a small
  one (plain `new[]` is internal RAM, so the 1 KB rule below applies).
- **No growing `std::vector` in internal RAM.** A list that grows at run
  time (teams, games, logos, messages) is a `PsVector` with a cap, and
  calls `reserve` once when the cap is known.
- **No `std::map`, `std::set`, `std::unordered_map` or `std::deque`.** A
  small table is an array of structs searched in a loop. A deque takes
  512 bytes for its first element.
- **Text that never changes** (labels, keys, a URL from the YAML) stays a
  `const char *` or ESPHome's `StringRef`, not a `std::string` copy.
- **Buffers over about 1 KB go to PSRAM.** Internal RAM only where the
  hardware or a driver needs it (DMA, an interrupt handler), with a
  comment saying which.
- **Task stacks** come out of internal RAM. Size a new task's stack from
  a measured high-water mark (`uxTaskGetStackHighWaterMark`) and put the
  measurement in a comment, not a round guess.
- **Never `new (std::nothrow)`.** Exceptions are off, so a failed
  allocation aborts either way. Use `psram_alloc`, or `RAMAllocator` and
  check for `nullptr` where the code can carry on without the memory.
- **Host-tested files** build without ESPHome: everything
  `tests/Makefile` compiles (`espn_parse.cpp`, `sport_*.cpp`,
  `logo_cache.cpp`, `saved_networks.cpp`) and the headers they and the
  tests include. `logo_cache.cpp` builds against the small stand-ins in
  `tests/logo_stubs/` and `saved_networks.cpp` against those in
  `tests/wifi_stubs/`, which have none of ESPHome's containers. These
  files use `std::array` and `psram.h`, which is the plain heap on the
  host. `StaticVector`, `FixedVector`, `StringRef` and `RAMAllocator` are
  for files only the firmware build compiles, such as `gameday.cpp`.
- **CI refuses the ones a script can see** (`scripts/memory_lint.py`, the
  `memory` rule of `scripts/pr_check.py`): `new (std::nothrow)`, a
  `std::map`, set, deque or list, `sprintf`, a string stream or regex, a
  `delay()` of 50 ms or more, and more `sscanf` calls than `dev` has, in
  `components/` and `firmware/`. There and in `tests/` it also refuses a
  raw NUL byte, which makes search tools skip the file as binary. A line
  that needs one says why at its end or in a comment above it:
  `// memory-ok: <why>`. Everything else here is for the author and the
  reviewer.
- **To check a PR,** read "Where the bytes went" in its Size budget
  summary: a new `_M_realloc_insert`, `_M_default_append`, `_Rb_tree`,
  `_Hashtable` or `deque` symbol there points at one of the patterns
  above.

## Tests and evidence

- Expected values in a test come from somewhere other than the code under
  test: a recorded ESPN document, the calendar, a value worked out by
  hand. A test that calls the function to get its own answer proves
  nothing.
- Cover the failures too: no answer, a cut-off or late answer, a missing
  field, an empty list, the largest and smallest values allowed.
- A fix to what a panel does is shown both ways: the same steps on a `dev`
  build, where the bug happens, and on the fix, where it doesn't. If the
  bug is rare, force it (drop Wi-Fi, a fake server that answers slowly, a
  build that injects the fault). If it can't be forced, the PR says why
  and what was checked instead.
- Show that the test ran: the requests went through, the panel was on the
  page under test, the log covers the whole run. A pass with nothing
  driving it isn't a pass.
- An accepted request isn't proof the panel did it. Read the state back or
  look at the screen. If a write may not have landed, check before sending
  it again.
- A test passes or fails the same on a busy machine as on an idle one: no
  check on how long something took, and no fixed sleep. Count the work
  done, or use a clock the test sets. A test that failed and then passed
  on a rerun is a bug in the test: fix it or open an issue, and say which
  in the PR. A rerun until it passes isn't a pass.
- A PR says what wasn't tested, on a `Not tested:` line in its
  description: a board, a layout, a league, hardware. CI's "Says what
  wasn't tested" job fails a PR into `dev` opened from Dec 5, 2026 that
  changes `firmware/`, `components/` or `tests/` without one.
- A PR that changes `firmware/` or `components/` also says what to test on
  the beta, in a new file `beta-tests/<branch>.md`: `- try: ...` for what
  anyone on the beta can do, in an owner's words, and `- bench: ...` for
  what only the maintainers' test panels can (`beta-tests/README.md`). Start
  from the `Not tested:` line. If the beta can't show the change, the
  description has a line `No beta test: <why>`. CI's "Says what to test on
  beta" job checks it on PRs opened from Dec 28, 2026.

## Shared data and workarounds

- Data that more than one task can reach (the main loop, the ESPN fetch
  task, the logo, webhook and web server tasks) has a comment where it is
  declared: which task writes it, which may read it, and what guards it.
- A workaround names the version it is for (ESPHome, ESP-IDF, a board
  revision), the failure it avoids, and where that was seen (an issue, a
  log, a measurement).

## Rules

- Branch from `dev` and open PRs against `dev`. `beta` and `main` only take
  promotion PRs, and CI enforces that.
- Name the branch after the change (`espn-gzip`, `power-cut-boot`). The
  name stays in the merge commit, so CI's Branch rules job refuses a head
  branch with a tracker's ticket in it, like `card-123-...`, or one a tool
  named, like `claude/...`.
- Before opening a PR, commit, write its description to a file outside the
  checkout, run `git fetch --tags origin dev` and then
  `python3 scripts/pr_check.py --body-file <file>`. It checks the merge with
  your copy of `origin/dev`, so an old copy can pass here and fail in CI;
  from a fork, run `git fetch --tags upstream dev` and add `--base upstream/dev`. CI's
  branch, memory, docs, changelog, Not tested and beta test jobs run the
  same rules, so a pass there is a pass in CI. A new rule about a PR goes
  in that script, not in a workflow.
- One PR, one change, small enough to read in a sitting: aim for under
  400 changed lines, not counting generated files and recorded fixtures.
  A bigger feature goes in as a series of PRs that each build and pass
  alone. A PR over that size says in its description why it couldn't be
  split.
- Code lands with the first thing that uses it. A parser, a helper, a
  setting or an API field goes in the PR with the page or feature that
  calls it. In a series it may go first only while the PR that calls it
  is open, and its description links that PR. Code nothing calls can't be
  run on a panel, and nobody can tell yet whether it has the right shape.
- A PR description keeps the template's headings. Its first paragraph
  says what an owner or builder will see change, in plain words, and
  makes sense read alone; file and function names come after it. It
  describes the diff as it is now, not what was tried and dropped along
  the way.
- A PR description says what changed, how it was tested, and who the change
  builds on: credit the data sources and projects it uses, with links. No links to
  private repos or trackers, no ticket numbers from them, and no AI
  attribution in PR text or comments. Maintainers keep reviews and
  progress notes privately.
- Commit messages are one plain sentence about the behavior that changed
  ("Name each panel's hotspot after its suffix"), not "fix bug" or a
  conventional-commit prefix.
- Never commit `secrets.yaml`, Wi-Fi details, session notes, plans or
  specs. This repo is public; CI rejects common notes files.
- The panel trusts the home network on purpose: OTA has no password, the
  ESPHome API has no key and the device page is open. Don't add
  passwords or keys to the default build. The README section "On your
  network" explains why.
- Team logos come from ESPN at runtime. Don't commit league or team logos.
- Showing (the page select) lists screens: Scoreboard, Clock, Effects, Smart
  board, Flights, Weather. A new sport or event is followed under Favorites
  or Live games and drawn by the Scoreboard, not added as a Showing option.
  CI holds a PR that adds one until the maintainers label it `showing-ok`.
- A PR that changes what an owner sees or does adds one line in a new file,
  `changelog/<branch>.md` (`changelog/README.md`): `- new: ...`, `- fix: ...`
  or `- heads-up: ...`, short, for the owner, starting with an emoji after
  the colon. The detail goes on the docs page. The release's plain summary,
  240 characters in all, comes from the files' `- summary: ...` lines: add
  one when the change is among the release's biggest news or when there is
  none yet, and take out one that is smaller news if it doesn't fit. A
  change to a feature that already has a line
  updates that line instead of adding another; a fix to something that
  hasn't shipped changes no line, or that feature's line. CI's "Changelog ready to
  release" job checks this on PRs into `dev`: a PR touching `firmware/`
  or `components/` adds or changes a line unless its description has `No
  owner-visible change, no docs: <why>` or `No changelog line: <why>`.
  Never add a line to CHANGELOG.md or edit the version number; the
  maintainers move the lines there and set the version when a release goes
  out. A line still under its `## Unreleased` is changed by moving it to
  your file (`changelog/README.md`).
- A change an owner or DIY builder can see or do comes with its docs
  page, updated or added under `docs/wiki/src/content/docs/` in the same
  PR. CI's "Docs updated" job fails a PR into `dev` that touches
  `firmware/` or `components/` without one, unless the PR description
  has a line `No owner-visible change, no docs: <why>` (the reviewer checks
  that claim). Describe the behavior as it is on `dev`, in the present
  tense, for the owner, with no internal names: the docs site publishes from `main`, so the page goes live with
  the release. No "Coming in the next release" notes (CI refuses them);
  a phone app feature that waits for an app update uses
  `:::note[Coming in the next app update]`. `npm run build` in
  `docs/wiki` must pass.
