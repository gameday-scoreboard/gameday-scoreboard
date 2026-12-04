# Golf course shapes

Each JSON file here is one course: its 18 holes (number, par, name and the
center line from tee to green) and the course's greens, tees, bunkers,
water and streams, in 0..1 of the course's box with y pointing down.
`aspect` is how many times wider than tall that box is.
`espn_course_id` is ESPN's id for the course, from the `courses` list of an
event's golf leaderboard, so the panel can find the shapes for the course
it is showing. `scripts/build_golf_holes.py` packs them into
`components/gameday/golf_holes.h`; rerun it after adding or changing a
file, and `--check` tells you if the header is stale. CI runs the check.

## Adding a course

`scripts/osm_golf_course.py` reads a course from OpenStreetMap:

1. `python3 scripts/osm_golf_course.py find "<name>" --near <lat>,<lon>`
   lists the courses near there and how many holes each has mapped. A course
   needs all 18 as `golf=hole` ways with a `ref`.
2. `python3 scripts/osm_golf_course.py fetch <way or relation>/<id> /tmp/course.json`
   saves the Overpass answer.
3. `python3 scripts/osm_golf_course.py reduce /tmp/course.json scripts/data/golf/<key>_osm.json --name "<name>" --espn-id <id>`
   writes the file. Where the club has two courses in one outline, add
   `--course-name "<text>"` to keep one course's holes.
4. `python3 scripts/build_golf_holes.py`, then `make -C tests`. A warning
   about a hole with no green or tee goes in the test's known gaps.

Fix a mistake by editing OpenStreetMap and reading the course again. A hand
edit, if one is ever needed, goes in the JSON here, so the database we
offer holds it.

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
| `bay_hill_osm.json` | Bay Hill | 2026-12-03 |
| `doral_blue_monster_osm.json` | Doral, Blue Monster | 2026-12-03 |
| `east_lake_osm.json` | East Lake | 2026-12-03 |
| `harbour_town_osm.json` | Harbour Town Golf Links | 2026-12-03 |
| `liberty_national_osm.json` | Liberty National | 2026-12-03 |
| `muirfield_village_osm.json` | Muirfield Village | 2026-12-03 |
| `pebble_beach_osm.json` | Pebble Beach Golf Links | 2026-12-03 |
| `pga_frisco_east_osm.json` | PGA Frisco, Fields Ranch East | 2026-12-03 |
| `quail_hollow_osm.json` | Quail Hollow Club | 2026-12-03 |
| `riviera_osm.json` | Riviera Country Club | 2026-12-03 |
| `royal_birkdale_osm.json` | Royal Birkdale | 2026-12-03 |
| `shinnecock_hills_osm.json` | Shinnecock Hills | 2026-12-03 |
| `st_andrews_old_osm.json` | St Andrews, Old Course | 2026-12-03 |
| `torrey_pines_south_osm.json` | Torrey Pines, South Course | 2026-12-03 |
| `tpc_river_highlands_osm.json` | TPC River Highlands | 2026-12-03 |
| `tpc_sawgrass_osm.json` | TPC Sawgrass, Stadium course | 2026-12-03 |
| `tpc_southwind_osm.json` | TPC Southwind | 2026-12-03 |
