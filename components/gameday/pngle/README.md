# pngle

A copy of [kikuchan/pngle](https://github.com/kikuchan/pngle) 1.1.0, the PNG
decoder, under its own MIT license ([LICENSE](LICENSE)). `__init__.py` one
folder up builds the firmware with it in place of the copy ESPHome downloads.

One change from 1.1.0, in `src/pngle.c`: the background color chunk is read
one value at a time (1 or 3) instead of one byte at a time (up to 6), which
wrote past a four-value array. `tests/test_png.cpp` checks it.

Once a pngle release has the fix and ESPHome uses it, delete this folder,
`_own_pngle()` in `__init__.py`, and the entry in `NOTICE.md`; point the test
at the new copy or drop it.
