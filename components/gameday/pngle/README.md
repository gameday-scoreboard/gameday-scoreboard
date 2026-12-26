# pngle

A copy of [kikuchan/pngle](https://github.com/kikuchan/pngle) 1.1.0, the PNG
decoder, under its own MIT license ([LICENSE](LICENSE)). `__init__.py` one
folder up builds the firmware with it in place of the copy ESPHome downloads.

Two changes from 1.1.0, both in `src/pngle.c` and both for the background
color chunk. `tests/test_png.cpp` checks them.

- It is read one value at a time (1 or 3) instead of one byte at a time (up
  to 6), which wrote past a four-value array.
- A file with it before the header chunk (`IHDR`) is refused. The bit depth
  isn't known yet there, and working out the color divided by zero.

Once a pngle release has both fixes and ESPHome uses it, delete this folder,
`_own_pngle()` in `__init__.py`, and the entry in `NOTICE.md`; point the test
at the new copy or drop it.
