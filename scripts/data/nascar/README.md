# NASCAR track outlines

`circuits.json` holds one outline for each track on the NASCAR Cup Series
calendar in 2026 and 2027, keyed by a short name. Each outline is in metres
east and north of the track's `origin_lonlat`, in lap order from the
start/finish line, the way the cars run. `rotation_deg` turns it for the
panel, with the front stretch along the bottom. `road_course` is true for a
road or street course. `start_finish_from` says where the start/finish point
came from, and `outline_from` lists the OpenStreetMap ways the lap was built
from.

ESPN's NASCAR feed gives a race's name and no track, so `words` are what to
look for in the name and `races` are the names each track must be found by.
The tracks are tried in the file's order: "Clash at Bowman Gray" has to come
before `CLASH`, which is Daytona.

`scripts/build_nascar_tracks.py` packs them into
`components/gameday/nascar_tracks.h`, in the shape the F1 circuits have (a
loop in a 256 by 256 box with the start/finish line at point 0). Rerun it
after changing the file; `--check` tells you if the header is stale. A race
at a track that isn't here gets a plain oval.

## The tracks

The outlines follow OpenStreetMap's centre line of the racing surface, not
the pit road or an infield road course.

| Key | Track | Relation | Ways | Start/finish |
| --- | --- | --- | --- | --- |
| `bowman_gray` | Bowman Gray Stadium |  | 914237156 | NAIP |
| `daytona` | Daytona International Speedway | 5254137 | 11371365, 352067004, 352070311, 352070309, 352070316 | OpenStreetMap |
| `atlanta` | Atlanta Motor Speedway |  | 288853230 | NAIP |
| `cota` | Circuit of the Americas (National Course) | 20260686 | 118258939, 118258950, 118258954, 118258956, 514758200, 514820043, 514820041, 118258930, 1434351310, 514845765, 1571489346, 1571489343, 118258942, 118258947, 118258943, 118258961, 118258928, 514836010, 118258933, 118258937, 118258952, 514836011, 118256423, 118258957, 118258959 | OpenStreetMap |
| `phoenix` | Phoenix Raceway |  | 29333335 | NAIP |
| `las_vegas` | Las Vegas Motor Speedway | 21201768 | 1548033196, 1548033195, 27545411 | OpenStreetMap |
| `darlington` | Darlington Raceway |  | 104277971 | NAIP |
| `martinsville` | Martinsville Speedway |  | 448515178, 448515177, 402168721 | NAIP |
| `bristol` | Bristol Motor Speedway |  | 116606212 | NAIP |
| `kansas` | Kansas Speedway |  | 37552701 | NAIP |
| `talladega` | Talladega Superspeedway |  | 8835825, 426163860, 426163859, 532106116 | OpenStreetMap |
| `texas` | Texas Motor Speedway |  | 104503520, 261968503, 489172062, 261968505, 261968502, 489172989, 261968504 | NAIP |
| `watkins_glen` | Watkins Glen International (short course) | 4872326 | 293208075, 293208067, 20163576, 293208063, 293208062, 293208064, 293208074, 428026652, 293208056, 293208060, 293208070, 293208065 | NAIP |
| `north_wilkesboro` | North Wilkesboro Speedway |  | 18928710 | NAIP |
| `charlotte` | Charlotte Motor Speedway |  | 116034341, 402168709, 1052107104, 402168711, 396483278 | OpenStreetMap |
| `nashville` | Nashville Superspeedway | 20393904 | 185563917 | NAIP |
| `michigan` | Michigan International Speedway |  | 205025109 | OpenStreetMap |
| `pocono` | Pocono Raceway |  | 109767460 | NAIP |
| `san_diego` | Naval Base Coronado street course |  | 1530494783, 1174204066, 5943377, 436434830, 5968213, 1443387307, 436434803, 330872054, 330872055, 6007054, 330872053, 6044268, 1530494780, 1530494781, 1530494782 | course map |
| `sonoma` | Sonoma Raceway (NASCAR course) | 20390457 | 505453048, 834728156, 116036857, 834724050, 230287122, 1494191149, 913592144 | NAIP |
| `chicagoland` | Chicagoland Speedway |  | 33119599 | NAIP |
| `indianapolis` | Indianapolis Motor Speedway | 20573682 | 588780351, 588780349, 51308226, 588780333, 588780334, 588780335, 588780332, 588780343, 588780345, 588780347 | OpenStreetMap |
| `iowa` | Iowa Speedway |  | 119238784 | NAIP |
| `richmond` | Richmond Raceway |  | 452377300 | NAIP |
| `new_hampshire` | New Hampshire Motor Speedway | 10625001 | 60096117, 766389945, 766389944, 766389943, 766389942 | NAIP |
| `gateway` | World Wide Technology Raceway | 20448916 | 180008394, 1015873402, 1015873403 | NAIP |
| `homestead` | Homestead-Miami Speedway |  | 1146967011, 108159182, 1146967012, 1146967009, 1146967010 | OpenStreetMap |
| `dover` | Dover Motor Speedway |  | 350676133 | NAIP |

- **Road and street courses** use the layout the Cup cars race: the short
  National Course at Circuit of the Americas, the short course with the bus
  stop chicane at Watkins Glen, and the Chute, not the Carousel, at Sonoma.
- **Charlotte** is the oval, not the road course.
- **The All Star Race** has the same name wherever it is run. It maps to
  North Wilkesboro, where the 2027 race is.
- **San Diego** is a temporary course on a naval base. Where it crosses open
  pavement OpenStreetMap has no way, so three stretches (about 156, 317 and
  250 metres) are straight lines between the ways either side.

## Adding or fixing a track

Fix a wrong outline by editing OpenStreetMap and reading the track again, so
the database we offer holds the fix. A new track needs its OpenStreetMap ways
in lap order, its direction, and a word that is in its race's name; add an
entry here, run the script and `make -C tests`. The script stops if one of
the `races` finds another track.

## License

- **Outlines:** map data from [OpenStreetMap](https://www.openstreetmap.org/copyright),
  (c) OpenStreetMap contributors, available under the
  [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
  Read through OpenStreetMap's API on 2026-12-23. `circuits.json` and the
  packed header are a derivative database, offered under the same license.
  Anything drawn from them carries the credit "Map data (c) OpenStreetMap
  contributors" where an owner can see it.
- **Start/finish points marked `openstreetmap`:** OpenStreetMap start/finish
  nodes or ways, or the flag stand (Daytona), under the ODbL as above.
- **Start/finish points marked `usgs-naip`:** the position of the line across
  the track, read from National Agriculture Imagery Program aerial photos in
  the [USGS National Map](https://www.usgs.gov/programs/national-geospatial-program/national-map),
  which are in the public domain. Only the position is used; no image is
  included. At Bristol the photos show the track covered in dirt and no
  line, so the point is at what looks like the flag stand, half way along the
  straight.
- **Start/finish point marked `published-course-map` (San Diego):** set half
  way along the front straight, where the published course map shows it.
  It is approximate.
- **Race names:** ESPN's racing API.
