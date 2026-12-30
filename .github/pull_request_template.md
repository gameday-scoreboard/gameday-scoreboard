<!-- PRs go into dev. beta and main only take promotion PRs. -->

## What and why

<!-- Start with what an owner or builder will see change, in plain words; file and function names after that. "Fixes #N" if it closes an issue. Over about 400 changed lines (not counting generated files and fixtures)? Say why it couldn't be split. Adds code nothing calls yet? Link the open PR that calls it. -->

## How it was tested

<!-- Keep the lines that apply, delete the rest. The "Not tested:" line stays:
CI fails a PR that changes firmware/, components/ or tests/ without an answer
on it (a board, a layout, a league, hardware). If everything was covered,
write "Not tested: nothing, <what covered it>". -->

- [ ] `make -C tests` passes
- [ ] Device page tests pass (`npm test` in tests/web)
- [ ] `esphome compile` for firmware/gameday-waveshare.yaml and firmware/gameday.yaml
- [ ] Ran on a panel: which controller and layout, how long, what it showed
- [ ] Bug fix on a panel: the same steps on a `dev` build showed the bug, and on this branch it's gone (or why it can't be forced)
- Not tested:

## Checklist

- [ ] Edited firmware/web/app.js or app.css? Ran `python scripts/build_web.py` and committed bundle.js and bundle-demo.js
- [ ] Changed what an owner or DIY builder sees or does? Updated the page under docs/wiki/src/content/docs/ (or, if nothing visible changed, a line in this description: `No owner-visible change, no docs: <why>`)
- [ ] Owners will notice it? A line in changelog/<branch>.md (changelog/README.md), or in the line for the same feature if there is one (or a line here: `No changelog line: <why>`)
- [ ] Changed the firmware? A file in beta-tests/ says what to try on the beta (beta-tests/README.md), or a line here: `No beta test: <why>`
- [ ] No secrets.yaml, Wi-Fi details, notes or plans in the diff
