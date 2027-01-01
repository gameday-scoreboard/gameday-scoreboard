# Game Day Scoreboard docs

This is the documentation site for Game Day Scoreboard, built with [Astro](https://astro.build) and [Starlight](https://starlight.astro.build). It covers setting up a panel, using it, fixing problems, and building one on your own board. It is published at [docs.gameday-scoreboard.com](https://docs.gameday-scoreboard.com).

## Run it locally

You need Node 24 or newer.

```
cd docs/wiki
npm install
npm run dev
```

`npm run dev` serves the site at http://localhost:4321 and reloads as you edit. `npm run build` makes the static site in `dist/` along with a search index, and `npm run preview` serves that build.

## Where pages live

Pages are Markdown or MDX files under `src/content/docs/`, one folder per sidebar group:

- `get-started/` for unboxing, install and first setup
- `using/` for everyday use and settings
- `help/` for troubleshooting
- `diy/` for running the firmware on your own board

Each folder has an `index.md` for its landing page. The sidebar builds itself from the folders, so a new file shows up without touching the config.

Every page starts with frontmatter:

```
---
title: Pick your team
description: One sentence that says what the page covers.
sidebar:
  order: 3
---
```

`title` is required and `description` should always be there. `sidebar.order` sets the position within its group, lowest first. For callouts use Starlight's asides, `:::note`, `:::tip` and `:::caution`, each closed with `:::`.

## Where a change's docs go

A change often belongs on more than one page. Change each page the list names for it:

- A device page row (a new setting, switch or button on the panel's own page): the page for its tab (`using/device-page.md` for Home, `using/device-page-teams.md`, `using/device-page-display.md` or `using/device-page-device.md`), and the page for its feature (`using/weather.md` for a Weather setting, and so on). Name the row in bold, as the page shows it.
- A screen shape or layout (a panel size, two rows, a bigger screen): `using/panel-sizes.md`, and `diy/panels.md` when a builder wires or hangs it differently.
- A new saved setting: the list of what a backup holds in `using/backup.md`.
- A change to what the phone app shows or does: `get-started/the-app.md` for Home and moving around, or the `get-started/app-*.md` page for that part of the app, plus the setup or pick-your-team steps it touches.
- A new message the panel shows on its screen: `help/panel-messages.md`.
- A new `/gameday/set` key: the page for the feature it sets, named as code, like `big`, and its row in the key tables on `using/local-api.md`.
- A new `/gameday/...` route or `/gameday/action` action: `using/local-api.md`.

`scripts/docs_coverage.py` checks two of these on every pull request into `dev`: each device page row is named in bold on some page, and each `/gameday/set` key in `tests/fixtures/api/set_params.json` is named as code on some page. One that has no docs on purpose (an older key, a bench-only control) goes in `scripts/docs_coverage_allow.json` with its reason. The check also fails on an entry a page now names, or a row or key that is gone, so the list only shrinks. `python3 scripts/docs_coverage.py --list` shows where each row and key is named.

Images go in `src/assets/` and are pulled in with a relative Markdown image link. Files in `public/` are served as they are.

## Links

`python3 scripts/docs_links.py`, from the top of the repo after `npm run build`, checks that every link between the docs, the install site and the panel's own page lands on a page and a heading that exist. The build alone passes with a broken one. It doesn't open links to other sites.

`linked-from-outside.txt` lists the docs addresses that the phone apps, the app site or printed papers send people to. Those can't be changed once they're out, so when a page moves, add a redirect for its old address in `astro.config.mjs`. Link to a new page from outside this repo? Add its address there.

## The changelog page

`src/content/docs/changelog.md` is generated from the `CHANGELOG.md` at the repo root by `scripts/changelog.mjs`, which runs before every build. Do not edit the generated file and do not commit it (it is gitignored). A new line goes in a file in `changelog/` (its README has the format), and the release prep moves it into `CHANGELOG.md`.

## Publishing

The site is published to docs.gameday-scoreboard.com by GitHub Pages in the [gameday-scoreboard/docs](https://github.com/gameday-scoreboard/docs) repo. Its Publish workflow checks this repo every 15 minutes and deploys the site when its pages have moved. It publishes `docs-current` while that branch has everything `main` has. Otherwise it publishes `main` with the `docs-current` fixes that `main` lacks on top, so what is live describes what customers run and an early fix stays live. Nothing is edited over there. Here, a pull request that touches `docs/wiki/`, a page in `docs/site/` or `CHANGELOG.md` builds the site and checks its links through the Docs workflow (`.github/workflows/docs.yml`).

A pull request into `dev` that changes `firmware/` or `components/` must also change a page under `src/content/docs/`, or say why not on a line of the PR description: `No owner-visible change, no docs: <why>`. The reviewer checks that claim. The Docs updated workflow (`.github/workflows/docs-check.yml`) enforces that.

### Docs fixes that can't wait for a release

Most docs changes go live with the next release. `docs-current` is `main` plus the few fixes owners need sooner: a page that's wrong, or an app feature that's already out. It carries fixes for this site (`docs/wiki/`) and for install.gameday-scoreboard.com (`docs/site/`). For maintainers:

1. Merge the fix into `dev` first, like any other change.
2. Check that every line is true for the released firmware, and copy the fix to `docs-current` with `git cherry-pick -x <commit on dev>`. The `-x` line tells the publisher whether a release has the fix.
3. Put it up right away. For this site, run Publish by hand in the docs repo. For install.gameday-scoreboard.com, run the Site workflow by hand on `main` in this repo: it takes `docs/site/` from `docs-current` and everything else from `main` and the latest release. Then look at the page: the workflow checks that the firmware is live, not the words.

Don't merge a page fix straight into `main`: it goes to `dev` and then onto `docs-current`, as above. When a page does reach `main` between releases (a legal page, a store link), `docs-current` is behind, and the two sites differ:

- This site keeps its early fixes. The publisher builds `main` and copies each `docs-current` fix that `main` lacks on top.
- install.gameday-scoreboard.com stays as it was until its next Site run: a push to `main` that touches `docs/site/`, a run by hand or a beta publish. That run goes back to `main`'s pages, without the early fixes to `docs/site/`, and fails and names them. A merge that only touches `docs/wiki/` starts no Site run, so nothing fails to say the branch is behind.

So bring the branch up to date the same day, as at the end of this section: start it again from `main` with each fix copied over again, then run Publish in the docs repo and the Site workflow on `main`.

A release needs nothing from this branch: `main` moves ahead and the publisher builds it. A fix the release has is left to the release. A fix to this site that the release lacks stays live, copied on top; a fix to install.gameday-scoreboard.com doesn't, and the next Site run fails and names it.

One case needs hands. A fix that no longer applies on top of `main`, because the release or the merge rewrote the same lines, can't be kept. The Publish run that finds it publishes the rest and fails, naming the fix, and every run after it fails too, every 15 minutes, until the branch is started again from `main` with that fix written for the page as it is now. The live site's `/version.txt` lists what it is without. A fix `main` made itself isn't named: the publisher looks for the same change on `main`, and for pages that come out the same as on `docs-current`.

Before the next early fix, start the branch again from `main` and copy over any fix the release missed. Build the branch first and push it once:

```sh
git fetch origin
git switch -C docs-current origin/main
git cherry-pick -x <commit on dev>   # once for each fix main lacks
git push --force-with-lease origin docs-current
```

If a pick stops on a conflict, write the fix for the page as it is now and run `git cherry-pick --continue` before the next pick or the push. The push goes out either way, and the publisher can't name a fix that never reached the branch.

Don't push plain `main` to the branch and copy the fixes afterwards: a Publish run in between puts the site up without them. Never merge `docs-current` into another branch.
