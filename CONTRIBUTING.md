# Contributing

Thanks for helping with Game Day Scoreboard. Bug reports from people
running it are the most useful thing you can send.

## Where help is wanted

The firmware is open source so anyone with an ESP32-S3 and a HUB75 panel
can run it, and so the people running it can make it better. You don't
need to know ESPHome to help. These are the places where help goes
furthest right now:

- Watch a game on it and tell us what it got wrong. Live scoring is
  where the bugs are: overtime, a rain delay, a postponed game, a score
  ESPN takes back a play later. An issue with the league, the time and a
  photo of the panel is enough to go on.
- Record the ESPN response for a game we have no test for. The host tests
  run against real ESPN documents in `tests/fixtures`. Its README lists
  the ones we have and how each was recorded: `curl` with the User-Agent
  ESPN accepts, while the game is in the state you want. A rain delay, a
  suspended baseball game, an NFL game in overtime or a college
  basketball game in progress, saved as a fixture with a test for what
  the panel should show, stays covered from then on. This one needs only
  curl, g++ and some C++.
- Get it running on a board we haven't tested. A pin map in `firmware/controllers/` and a line on
  the [Boards page](docs/wiki/src/content/docs/diy/boards.md) make a good first pull
  request. Say which panel you used and how long it ran.
- The device page is plain HTML and JavaScript in `firmware/web`, with
  browser tests in `tests/web`. Fixes for small phones, keyboard use and
  screen readers are welcome.
- If a step in the README or on the site tripped you up, a fix to the
  wording helps the next person as much as a code change.

A new league, a new screen or anything else that changes what the panel
shows: open an issue first so we can agree on it before you build it.

## Reporting a bug or asking for a feature

[Open an issue](https://github.com/gameday-scoreboard/gameday-scoreboard/issues/new/choose)
and pick the bug or feature form. For a bug, the firmware version (the
Firmware row on the panel's page), the controller and the panel layout
save a round of questions. A photo or short video of the panel helps
more than anything.

Issues are public. Leave out Wi-Fi passwords and anything else private.
Found a security problem? Report it privately instead: [SECURITY.md](SECURITY.md)
says how, and what counts as one.

Bought a scoreboard and need help with it? The
[docs](https://docs.gameday-scoreboard.com/) cover setup, every setting
and the common fixes, and the
[support page](https://install.gameday-scoreboard.com/support/) has the support
email, which answers faster than an issue.

## Changing the code

1. Fork the repo and branch from `dev`. Name the branch after the change,
   like `espn-gzip`.
2. Make the change and test it (below).
3. Commit and write the pull request's description to a file. Fetch this
   repo's latest `dev` (once: `git remote add upstream
   https://github.com/gameday-scoreboard/gameday-scoreboard.git`, then
   `git fetch --tags upstream dev`) and run
   `python3 scripts/pr_check.py --base upstream/dev --body-file <file>`. It
   checks the branch, the C++ memory rules, docs, changelog and description
   by the same rules as CI, on the merge with the `dev` you fetched.
4. Open a pull request against `dev`. `beta` and `main` only take
   promotion PRs from the maintainers, and CI fails anything else.

For anything bigger than a fix, open an issue first so we can agree on
the shape before you spend the time.

Keep each pull request to one change, under about 400 changed lines
where you can (generated files and recorded fixtures don't count), and
send a bigger feature as a series. New code goes in with the first thing
that uses it, so every pull request can be run and judged by itself.

### Branches and ESPHome versions

Work lands in `dev`, moves to `beta` (the test channel that panels with
Follow beta on install from), and then to `main`, which customers run.
`dev` and `beta` may build on an ESPHome beta. `main`, and so every release tag and
the update feed, builds only on a final ESPHome release. CI checks it: the
pin is `ESPHOME_VERSION` at the top of `.github/workflows/build.yml`, and
the Branch rules job fails a PR into `main` or a release tag when that pin
isn't a final release like `2026.10.0`.

```mermaid
flowchart LR
    dev["dev<br/>changes merge here<br/>ESPHome beta allowed"]
    beta["beta<br/>test panels, test channel<br/>ESPHome beta allowed"]
    main["main<br/>customers<br/>final ESPHome only"]
    tag["Release tag, automatic<br/>zip and site manifests"]
    dev -- "promotion PR, CI green" --> beta
    beta -- "ship it, pin must be final" --> main
    main --> tag
```

When `dev` is on a beta pin, the final ships first: the pin moves on
`dev`, `dev` is promoted to `beta`, test panels run it for a night, and
then `beta` is promoted to `main`. What customers get is what the beta
channel ran.

An ESPHome pin bump merges into `dev` only after a bench on test panels:
an update over the air from the current release to the new build and
back, a night on two panels with no restarts and steady memory, and a
live game on screen. A new monthly ESPHome release waits for its first
patch release.

ESPHome passes the raw ESP-IDF options under `sdkconfig_options` (in
`gameday-common.yaml` and the controller files) to ESP-IDF unchecked, so a
renamed or dropped option would still build. Each board's build in CI runs
`scripts/sdkconfig_check.py` after the compile, the bump PR's included: it
fails, naming the option, when the generated sdkconfig is missing one we
set, has another value, or keeps it only under a deprecated name. Run it
after a local build with
`python3 scripts/sdkconfig_check.py firmware/gameday.yaml firmware/.esphome/build/gameday-moonhub75`.

ESPHome builds the page a panel serves at `/`, and it can put its own there
instead of ours with a green build. CI also runs
`scripts/device_page_check.py` on each image: it fails when the image has no
page that loads our `/0.js`, or when that page loads anything from another
host.

A fix we want that is only in an ESPHome beta, in order:

1. Copy the component into `components/` and stay on the final release.
   The Bluetooth setup component is carried this way today.
2. Wait for the final, or ask upstream for a backport to a patch release.
   An ESPHome beta runs about two weeks.
3. The maintainer's `esphome-beta-ok` label on the promotion PR, for a
   fix customers can't wait for. Add it, then re-run the Branch rules job;
   the release tag on that PR's merge passes too.

### Setup

- [ESPHome](https://esphome.io/) 2026.12.3, the version CI builds with. It needs
  Python 3.12 or newer.
- g++ for the host tests.
- Node and Python 3 for the device page tests.

### Build and test

```
esphome compile firmware/gameday-waveshare.yaml
esphome compile firmware/gameday.yaml
make -C tests
```

Use `compile`, not `config`: `config` doesn't catch C++ errors.

The device page has browser tests against a mock panel. In `tests/web`,
run `npm ci` and `npx playwright install chromium` once, then `npm test`.

If you edit `firmware/web/app.js`, `panels.js` or `app.css`, run
`python3 scripts/build_web.py` (`python` on Windows) and commit the regenerated `bundle.js` and
`bundle-demo.js`. CI fails the PR if either is stale.

If you change what the panel does, run it on a panel for a while
(during a game if the change touches live scoring) and say in the PR
what you tested on: controller, layout, how long, what it showed.

Say what you didn't test, too. A PR into `dev` that changes `firmware/`,
`components/` or `tests/` needs a line in its description that starts
with `Not tested:` and names what wasn't covered: a board, a layout, a
league, hardware. The PR template has the line; CI fails the PR while
it's empty. If everything was covered, say what covered it:
`Not tested: nothing, <what covered it>`.

Then say what to try on the beta. A PR into `dev` that changes `firmware/`
or `components/` adds one small file, `beta-tests/<branch>.md`, with a line
for each thing worth trying and what should happen
([the format](beta-tests/README.md)). If the beta can't show the change,
write `No beta test: <why>` in the description instead.

### Docs

The docs at [docs.gameday-scoreboard.com](https://docs.gameday-scoreboard.com/)
are built from `docs/wiki` (Astro + Starlight). GitHub Pages publishes
this repo's `main`, plus a few early docs fixes, so they always describe what customers run. If your change alters what
the panel shows, a setting, a button hold or anything else an owner or
DIY builder would notice, update or add the page for it under
`docs/wiki/src/content/docs/` in the same pull request. CI fails a PR
into `dev` that changes `firmware/` or `components/` without a docs
change. When nothing visible changed, add a line to the PR
description saying why: `No owner-visible change, no docs: <why>`.
A maintainer checks that claim in review. Write the page for the
behavior as it is on `dev`, with no "Coming in the next release" note:
the page goes live with the release that brings it. `docs/wiki/README.md` has the
page conventions, and `npm install` then `npm run dev` in `docs/wiki`
previews the site.

### Style

- Match the code around your change.
- Commit messages are one plain sentence about what changed for the
  person watching the panel, like "Name each panel's hotspot after its
  suffix".
- If owners will notice your change, add one small file for it,
  `changelog/<branch>.md` ([the format](changelog/README.md)): one short
  line for the person who owns the panel, starting with its group
  (`heads-up`, `new` or `fix`) and an emoji, like
  "- new: 🎵 Playlists: group your favorites and play just that group". The
  detail belongs on the docs page. If your change belongs to a feature
  that already has a line, update that line instead. The release also has
  a short summary: add a `- summary: ...` line when your change is among its
  biggest news, or when CI says there is none yet. When owners won't notice
  your change, say so in the PR description: `No changelog line: <why>`.
  Don't add lines to CHANGELOG.md or change the version number; the
  maintainers move the lines there when a release goes out.

### Things we won't merge

- Passwords or keys on OTA, the ESPHome API or the device page in the
  default build. The panel trusts the home network on purpose; the README
  section "On your network" explains the trade. Build from YAML if you
  want them on your own panel.
- League or team logos committed to the repo. The panel fetches logos
  from ESPN at runtime.

## License

By contributing you agree that your work is released under this repo's
[GPLv3 license](LICENSE), with the additional terms in
[NOTICE.md](NOTICE.md).
