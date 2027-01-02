# License and attribution

Game Day Scoreboard firmware
Copyright (c) 2026 Brandon Harvey

## Why the license changed

Game Day Scoreboard started under the MIT license, which lets anyone take
the code with almost no conditions. From the commit that added this file,
new code is under the GNU General Public License, version 3 (GPLv3), with
the additional terms below. Anyone who builds on Game Day Scoreboard from
here on has to keep the author's name on it, mark what they changed, and
share their source under the same license.

## What is under which license

- **Earlier code stays MIT.** This project's own source from before this
  file was added keeps the MIT license it was published under. Its text is
  in [LICENSE-MIT](LICENSE-MIT). That never covered other projects' code,
  or the compiled firmware (see the last entry in this list).
- **New code is GPLv3.** Everything added or changed from this commit on is
  under [LICENSE](LICENSE), GPLv3 only, with the additional terms below.
- **`components/improv_ble` was always GPLv3.** It is ESPHome's
  `improv_ble` with Game Day Scoreboard changes. ESPHome publishes its C++
  under GPLv3 and its Python under MIT, and that folder keeps those terms.
- **The panel's pixel fonts are Spleen.** `firmware/fonts/spleen-5x8.bdf`
  and the glyphs in `components/gameday/pixel_font.h` (Spleen 5x8 and 6x12)
  are from [Spleen](https://github.com/fcambus/spleen) 2.1.0, Copyright (c)
  2018-2024 Frederic Cambus, under the BSD 2-Clause license.
- **The install site's fonts are OFL.** `docs/site/media/fonts/` holds
  [Barlow Condensed](https://github.com/jpt/barlow), Copyright 2017 The
  Barlow Project Authors, and [Inter](https://github.com/rsms/inter),
  Copyright 2020 The Inter Project Authors, both under the
  [SIL Open Font License 1.1](https://openfontlicense.org/). The license
  text is in that folder, one file per font.
- **Golf course map data is ODbL.** The hole shapes in
  `scripts/data/golf/` and `components/gameday/golf_holes.h` come from
  OpenStreetMap, (c) OpenStreetMap contributors, and are under the
  [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1.0/),
  not GPLv3. See [openstreetmap.org/copyright](https://www.openstreetmap.org/copyright).
- **Area map data is ODbL.** The maps that `scripts/build_area_map.py`
  makes, and the one in `tests/fixtures/area_map/`, come from
  OpenStreetMap, (c) OpenStreetMap contributors, and are under the
  [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1.0/),
  not GPLv3. Their runways are from [OurAirports](https://ourairports.com/data/),
  which is in the public domain.
- **F1 circuit data is ODbL.** The circuit outlines in
  `scripts/data/f1/circuits.json` and `components/gameday/f1_circuits.h`
  come from OpenStreetMap, (c) OpenStreetMap contributors, and are under
  the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1.0/),
  not GPLv3. The start/finish point at the circuits marked
  `bacinger-f1-circuits` in that file is from
  [bacinger/f1-circuits](https://github.com/bacinger/f1-circuits),
  Copyright (c) 2019-2025 Tomislav Bacinger, under the MIT license (its text is
  in `scripts/data/f1/README.md`). Spa-Francorchamps' start/finish line
  position is read from Service public de Wallonie Orthophotos 2023, under
  CC BY 4.0.
- **NASCAR and IndyCar track data is ODbL.** The track outlines in
  `scripts/data/race_tracks/circuits.json` and
  `components/gameday/race_tracks.h` come from OpenStreetMap, (c)
  OpenStreetMap contributors, and are under the
  [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1.0/),
  not GPLv3. Most start/finish line positions are read from the public
  domain aerial photos of the USGS National Map (`scripts/data/race_tracks/README.md`
  lists them).
- **The light effects come from WLED.** The firmware is built with
  [esphome-wled-fx](https://github.com/bharvey88/esphome-wled-fx), a
  modified version of effect code from [WLED](https://github.com/wled/WLED)
  and [WLED-MM](https://github.com/MoonModules/WLED-MM). WLED is Copyright
  (c) 2016-present Christian Schwinne and individual WLED contributors,
  under the [EUPL v1.2](https://github.com/wled/WLED/blob/main/LICENSE) or
  later. esphome-wled-fx is distributed under GPLv3 or later, which the
  EUPL's Article 5 allows for a work that also contains GPLv3 code. Parts
  of it are from [FastLED](https://github.com/FastLED/FastLED), Copyright
  (c) 2013 FastLED, under the MIT license. Its source, its license texts
  and the credit for each effect are in that repository. The version used
  is set in `firmware/pages/effects.yaml`.
- **The PNG decoder is pngle.** `components/gameday/pngle` is a copy of
  [pngle](https://github.com/kikuchan/pngle) 1.1.0, Copyright (c) 2019
  kikuchan, under the MIT license, with two fixes (its `README.md` says
  which). It includes miniz by Rich Geldreich, which is in the public domain.
- **The firmware as built is GPLv3.** It is built on ESPHome, whose C++
  runtime is GPLv3, so a compiled Game Day Scoreboard firmware is a GPLv3
  work as a whole. That includes the releases made before this file was
  added.

## Additional terms (GPLv3 section 7)

These apply to the GPLv3 code in this repository.

1. **Author attribution (section 7(b)).** Every copy of this code, changed
   or not, must keep the notice "Copyright (c) 2026 Brandon Harvey" and this
   file. Any file that contains code or text taken from this repository, in
   whole or in part, must carry that notice, including a file in another
   project. A version that shows legal notices to its users, like the
   device page's license line, must keep that notice among them.
2. **Changed versions (section 7(c)).** A changed version must be marked as
   changed from the original, and must not be presented as the original
   Game Day Scoreboard firmware or as the work of its author.
3. **Name and logo (section 7(e)).** This license grants no right to use the
   Game Day Scoreboard name or logo, except to say truthfully where the code
   came from.
