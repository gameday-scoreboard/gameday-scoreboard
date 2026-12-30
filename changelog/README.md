# Changelog lines for the next release

One small file per pull request, so two pull requests never edit the same
one. Name it after the branch, with a dash for a slash (`power-cut-boot.md`),
in this folder itself. The name takes letters, digits, dots, dashes and
underscores; put a dash for anything else. Each line is one change an owner will notice:

```
- new: 🎵 Playlists: group your favorites and play just that group
- fix: ⛈️ A heavy thunderstorm says **Storms** on the **Weather** page
```

- `new` goes under **New**, `fix` under **Fixes**, and `heads-up` under
  **Heads up**: something an owner has to do or notice.
- One short line per change, starting with an emoji that fits it, written
  for the person who owns the panel. Name a setting or screen by its label on
  the device page or in the docs. The detail goes on the docs page.
- A change no owner would see gets no file. The pull request's description
  says why: `No changelog line: <why>`.
- Look at the other files first. A change to a feature that already has a
  line updates that line, in its file, and so does a fix to something that
  hasn't shipped.

A release opens with a plain summary of its biggest news, one sentence or
two, each with its full stop. It is the update summary on the device page. When your change belongs in
it, or the check says there is none yet, add it to your file:

```
- summary: Playlists are new: group your favorites and play just that group.
```

The files' summaries go one after the other, by file name, in 240 characters
together. If yours doesn't fit, shorten it or take out one that is smaller
news. A release that fixes something broken for owners has a summary that
starts with `Important:`, which goes first (the top of CHANGELOG.md says what
that word does).

Some lines from before this folder may still be under `## Unreleased` in
CHANGELOG.md. To change one of those, take it out there and put the new
wording in your file. The summary there counts in the 240 characters: shorten
it in place, or move it to your file.

`python3 scripts/changelog_check.py --show` prints the next release's notes so
far. `scripts/promote.py` moves the lines into CHANGELOG.md under the new
version when a release is prepared, and deletes the files.
