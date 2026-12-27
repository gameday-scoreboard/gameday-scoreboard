# Race track outlines

`circuits.json` holds one outline for each track on the NASCAR Cup Series and
IndyCar Series calendars in 2026 and 2027, keyed by a short name. A track both
race on is in it once. Each outline is in metres
east and north of the track's `origin_lonlat`, in lap order from the
start/finish line, the way the cars run. `rotation_deg` turns it for the
panel, with the front stretch along the bottom. `road_course` is true for a
road or street course. `start_finish_from` says where the start/finish point
came from, and `outline_from` lists the OpenStreetMap ways the lap was built
from.

ESPN's feeds give a race's name and no track, so `words` are what to look for
in the name and `races` are the names each track must be found by, each by
series (`nascar`, `indycar`). IndyCar's words are looked for in the short name
the page writes ("INDY GP"), not ESPN's. A series' tracks are tried in the
file's order: "Clash at Bowman Gray" has to come before `CLASH`, which is
Daytona. `barcelona` holds no outline of its own: `f1_circuit` is the F1
circuit it is (`scripts/data/f1`).

`scripts/build_race_tracks.py` packs them into
`components/gameday/race_tracks.h`, in the shape the F1 circuits have (a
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
| `st_petersburg` | Streets of St. Petersburg | 8668325 | 480523720, 512696306 | NAIP |
| `arlington` | Streets of Arlington |  | course map, 419328325, 419328319, 419328329, 419328321, 419328344, 419328337, course map, 419317048, 419317036, 419317039, 419317037, course map, 419328340, 419328322, 419328347, 419328320, 96716308, 559414207, 1065802057, 419338808, 96716307, 419739273, 419739281, 927216143, course map, 927216144, 419328416, 419328443, 969978106, 419328379, 419328387, 419328381, 419328411, course map, 966490501, 163148962 | course map |
| `barber` | Barber Motorsports Park |  | 237456804 | NAIP |
| `long_beach` | Streets of Long Beach | 18052024 | 144928364, 382627475, 382627473, 607819368, 397980026, 397980021, 397980014, 27248456, 1315971771, 1054964326, 27248467, 1054964329, 551063704, 397977607, 125415817, 397977606, 397980025, 397980024, 397980017, 967780507, 607819369, 375502671, 398028511, 398028513, 398028512, 398028505, 398028509, 398031760, 398031751, 398031769, 398031755, 13352560, 398031742, 351202547, 398031747, 561149109, 561149111, 561149112, 561149114, 398031764, 398031781, 398031774, 1315971767, 561149115, 1315971769, 983179937, 659566229, 1315971772 | OpenStreetMap |
| `indianapolis_road` | Indianapolis Motor Speedway (road course) | 20573734 | 1213055866, 1213055864, 297115178, 588780307, 992135043, 588780271 | OpenStreetMap |
| `detroit` | Streets of Detroit | 17665938 | 107561927, 68304728, 507295710, 8734150, 270520094, 44667419, 119410886, 219846872, 90546623, 637351951, 672409594, 68309429, 742989462, 188307569, 552920202, 118727224, 8732681, 118727178, 119410892, 59511849, 8752315, 120432126, 8734148, 475334648, 8740420, 107606556, 107606558, 1446468573, 1446468572, 1324281406, 782534926, 782534927 | OpenStreetMap |
| `road_america` | Road America | 6432758 | 122090289, 122090268, 122090299, 122090258, 122090260, 122090240, 122090275, 122090272, 122090284, 122090298, 110527567, 122090265, 122090279, 122090248, 122090267, 122090239, 122090291, 122090276, 122090286, 122090295, 122090252, 122090243, 122090251, 122090282, 122090297, 122090270, 122090263 | OpenStreetMap |
| `mid_ohio` | Mid-Ohio Sports Car Course |  | 1315957513, 1315957512, 1315957511, 444205375, 1315957515, 1315957514 | NAIP |
| `portland` | Portland International Raceway |  | 5529392, 1315957510, 1315957509 | OpenStreetMap |
| `markham` | Streets of Markham |  | 1548558439 | course map |
| `washington` | Streets of Washington |  | 927598885, 1012419187, 6062971, 927598887, 927598886, 910190955, 50513886, 297273916, 1466662583, 297285722, 494175930, 397324965, 297368443, 397324966, 397321709, 45838768, 589551092, 397321705, 45838765, 468450579, 397321697, 6055608, 6057751, 468495087, 345632497, 1320813861, 520331082, 696737832, 435137396, 1364823819, 297212174, 50519367, 297268567, 6055099 | course map |
| `milwaukee` | Milwaukee Mile |  | 107508989 | NAIP |
| `laguna_seca` | WeatherTech Raceway Laguna Seca | 21195763 | 10464852, 1315957508, 1315957507, 1315957502, 1315957506, 1315957503, 1315957504, 1315957505 | OpenStreetMap |

- **Road and street courses** use the layout the Cup cars race: the short
  National Course at Circuit of the Americas, the short course with the bus
  stop chicane at Watkins Glen, and the Chute, not the Carousel, at Sonoma.
- **Charlotte** is the oval, not the road course.
- **Arlington** runs over car parks where OpenStreetMap has no way, so two
  stretches are read off IndyCar's published course map, laid to the streets by
  seven crossings (off by 2 to 9 metres): the pit straight from turn 14 with
  the piece of AT&T Way to turn 3 (572 metres) and the horseshoe from turn 4 to
  turn 8 (641 metres). Three wide street corners come from the same map (turn
  9, 108 metres; turn 10, 101; turn 12, 95), and 104 metres of Randol Mill Road
  are a straight line. The lap comes out 2.6% longer than the published 4.39
  km. It is approximate.
- **Barcelona** is F1's layout. IndyCar publishes 2.894 miles and 14 turns for
  2027 and may still change it.
- **Detroit** is the downtown course used since 2023, not Belle Isle. One 6
  metre gap between two ways is a straight line.
- **Indianapolis** is there twice: the oval, and the road course IndyCar ran in
  May 2026, clockwise.
- **Long Beach** comes out 2.9% longer than the published 3.17 km, most likely
  because the street centre lines run out into corners the cars cut across.
- **Markham** follows the one OpenStreetMap way drawn for the 2026 course.
- **Mid-Ohio** goes round the outside at the Keyhole, without the chicane.
- **Portland** uses the Festival Curves chicane.
- **Washington** is chained from the streets on IndyCar's course map for August
  2026. The street centre lines meet at sharp corners, so its seven turns are
  rounded from 18 metres before to 18 metres after, which leaves the lap 1.4%
  short of the published 2.67 km. It is approximate.
- **Turned for the panel:** where the front straight can't lie level along the
  bottom without drawing the course small, `rotation_deg` keeps the course
  within 5% of the largest it can be in 97 by 46 pixels, with the straight as
  near level as that allows (St. Petersburg, Arlington, Long Beach, Mid-Ohio,
  Markham, Washington and Laguna Seca). Barber's front straight is in the
  middle of the course, so it is level but not along the bottom.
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
- **Start/finish points marked `published-course-map`:** half way along the
  front straight, where the published course map shows it (San Diego), and at
  the mark on IndyCar's course map (Arlington, Markham and Washington). They
  are approximate.
- **Race names:** ESPN's racing API.
