# Golf course shapes

Each JSON file here is one course: its 18 holes (number, par, name and the
center line from tee to green) and the course's greens, tees, bunkers,
water and streams, in 0..1 of the course's box with y pointing down.
`aspect` is how many times wider than tall that box is.
`scripts/build_golf_holes.py` packs them into
`components/gameday/golf_holes.h`; rerun it after adding or changing a
file, and `--check` tells you if the header is stale.

## License

The shapes are map data from [OpenStreetMap](https://www.openstreetmap.org/copyright),
(c) OpenStreetMap contributors, available under the
[Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
They were read through the Overpass API and reduced to the panel's scale.

Anything drawn from them carries the credit "Map data (c) OpenStreetMap
contributors" where an owner can see it. These files and the packed header
are a derivative database under the same license.

| File | Course | Read |
| --- | --- | --- |
| `aronimink_osm.json` | Aronimink | 2026-12-03 |
| `augusta_osm.json` | Augusta National | 2026-12-02 |
| `royal_birkdale_osm.json` | Royal Birkdale | 2026-12-03 |
| `shinnecock_hills_osm.json` | Shinnecock Hills | 2026-12-03 |
| `tpc_sawgrass_osm.json` | TPC Sawgrass, Stadium course | 2026-12-03 |
