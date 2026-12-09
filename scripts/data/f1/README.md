# F1 circuit outlines

`circuits.json` holds one outline for each circuit on the F1 calendar,
keyed by ESPN's circuit id (the `circuit` of an event in ESPN's racing
API, which the panel reads with the weekend). Each outline is in metres
east and north of the circuit's `origin_lonlat`, in lap order from the
start/finish line, the way the cars run. `rotation_deg` turns it for the
panel so it fills the track map's box. `start_finish_from` says where the
start/finish point came from, and `outline_from` lists the OpenStreetMap
relation and ways the lap was built from, so any outline can be rebuilt
from OpenStreetMap alone.

`scripts/build_f1_circuits.py` packs them into
`components/gameday/f1_circuits.h`, the track map's own shape (a loop in a
256 by 256 box with the start/finish line at point 0). Rerun it after
changing the file; `--check` tells you if the header is stale. CI runs the
check, and `make -C tests` runs `test_f1_circuits`.

## Adding or fixing a circuit

Fix a wrong outline by editing OpenStreetMap and reading the circuit
again, so the database we offer holds the fix. A new circuit needs its
ESPN id, its OpenStreetMap ways in lap order and its direction; add an
entry here, run the script and `make -C tests`, then add its id to the
lists at the top of `tests/test_f1_circuits.cpp` (its direction comes from
this file, never from the code).

## License

- **Outlines:** map data from [OpenStreetMap](https://www.openstreetmap.org/copyright),
  (c) OpenStreetMap contributors, available under the
  [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
  Read through OpenStreetMap's API on 2026-12-08. `circuits.json` and the
  packed header are a derivative database, offered under the same license.
  Anything drawn from them carries the credit "Map data (c) OpenStreetMap
  contributors" where an owner can see it (the F1 docs page and the
  README's Credits).
- **Start/finish points marked `openstreetmap`:** OpenStreetMap finish,
  start-finish or start nodes on the lap, under the ODbL as above.
- **Start/finish point marked `wallonia-orthophotos-2023` (Spa-Francorchamps):**
  the position of the checkered stripe across the track, read from Service
  public de Wallonie Orthophotos 2023 Ete
  ([catalogue](https://geoportail.wallonie.be/catalogue/ad55c2ce-62ad-4c3c-b3cf-8fbc270a6b6e.html)),
  under CC BY 4.0. Only the position is used; no image is included.
- **Start/finish points marked `bacinger-f1-circuits`:** the first point of
  the circuit in [bacinger/f1-circuits](https://github.com/bacinger/f1-circuits),
  moved onto the OpenStreetMap outline, under the MIT license:

  > Copyright (c) 2019-2025 Tomislav Bacinger
  >
  > Permission is hereby granted, free of charge, to any person obtaining a copy
  > of this software and associated documentation files (the "Software"), to deal
  > in the Software without restriction, including without limitation the rights
  > to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  > copies of the Software, and to permit persons to whom the Software is
  > furnished to do so, subject to the following conditions:
  >
  > The above copyright notice and this permission notice shall be included in all
  > copies or substantial portions of the Software.
  >
  > THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  > IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  > FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  > AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  > LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  > OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  > SOFTWARE.
- **Circuit ids and names:** ESPN's racing API, as the rest of the F1 page.
