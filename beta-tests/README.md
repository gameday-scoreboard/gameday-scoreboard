# What to test on the beta

One small file per pull request, so two pull requests never edit the same
one. Name it after the branch, with a dash for a slash (`power-cut-boot.md`),
in this folder itself. Each line says one
thing to do on the beta and what should happen:

```
- try: Unplug the panel during a game and plug it back in. It comes back on the same game.
- bench: Free memory holds steady through a night of live games.
```

- `try` is for anyone on the beta. Write it for the person who owns the
  panel: plain words, names as the device page says them, nothing that needs
  a computer or a second board.
- `bench` stays with the maintainers: memory, a fault that has to be forced,
  a board or a size few people have.

Start from the pull request's `Not tested:` line: what you couldn't cover is
usually what the beta should.

When a run on a test panel can do the line by itself, name the run in
brackets:

```
- try [power-cut]: Unplug the panel during a game and plug it back in. It comes back on the same game.
```

The runs are `live-game`, `power-cut`, `restart`, `wifi-outage`, `espn-down`,
`update`, `pictures`, `effects`, `pages`, `playlists` and `memory`. A line with no run is
done by hand.

`python3 scripts/beta_tests.py` lists every line that is in `dev` and not in
`main`. `scripts/promote.py` puts that list in the promotion PR, and the
release prep deletes the files that have already shipped.
