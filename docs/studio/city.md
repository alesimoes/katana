# Studio: a real place by its name (`src/body/city_*.c`, `src/studio/city/`)

The module `studio_city` and its tool `StudioCity`. One command turns the name of any place in the world into one GLB in metres: real streets, crossings, sidewalks, bridges, water, squares, trees and buildings,
with the names of shops and services on them, pictures of the result and the credits. `StudioWorld` ([world.md](world.md)) invents a place; this one follows a map.

```
katana studio city "<city, country>" --area "<neighbourhood>" --size 400,400 --previews 3 -o folder
katana studio city find "<city, country>"
katana studio city fetch "<neighbourhood, city, country>" -o folder --size 400,400 --photos
katana studio city make out.glb @request.json
katana studio city shot city.glb picture.png  x y z  x y z
```

**What the map says always wins; what it leaves out is a rule, and the answer counts both.** Most maps have no colours, windows or doors: the result has the plan, the names and, where mapped, the heights
of the place, not the look of each house.

## Steps

1. **Place** (Nominatim). Every part of the name must match the result, by name or by the code of the state or country. If several distant places fit equally well, nothing is chosen: the error lists them with state and country.
2. **Map** (Overpass, by the box around the center) and **relief** (Copernicus GLO-30, one-degree tiles; none at sea).
3. **Outlines**: Microsoft Global ML Building Footprints, for buildings the map does not have. The files are per region and can have 100 MB; one is kept in the cache and serves every place in the region.
4. **Heights**: Google Open Buildings 2.5D (2023), the height of what is built, measured from satellite images, for Latin America, Africa, South and Southeast Asia. A tile can pass 1 GB, so only the blocks of 512 m that touch the place are requested, by byte range (a few hundred KB). Other regions have none, and the step says so.
5. **Photos** with free licences near the center: Wikimedia Commons, Panoramax and KartaView need no key; Mapillary needs the user's own token in `MAPILLARY_TOKEN` or `~/.config/katana/mapillary.token` (never printed or written; the step says when it is missing). `photos` adds a folder of the user.
   A Commons picture is used only when its title or categories say it shows a street or a building, nothing in title, categories or description says people, events, interiors, art, churches, night and so on, and its date is 2005 or later. When in doubt it is left out: no photo is better than a wrong one. The answer says how many passed.
   Photos only give **colours**: the main light tones of the middle of the picture go to the building in front of the camera (only when position and heading are known) and, from four pictures up, to a palette for the others. No vision model looks at them.
6. **Model**, then `-places.json` (every named shop, service and square with its kind and position), `-credits.txt`, and the previews: the street views are chosen by the tool, at eye height, and path traced.

Requests carry only the place and a generic client name. Everything is kept in the cache (`cache` key, or `~/.cache/katana/city`), so a second call with the same place works offline, except the Mapillary list.
`curl` and `gzip` must be installed.

## `fetch`: only the data

`fetch` downloads and models nothing. The folder gets `map.osm`, the relief, `outlines.geojsonl`, `heights.tif`, `places.json` (named shops, services and buildings), `photos/` with `list.json` (author, licence, page, colours; only with `--photos`), `credits.txt` and `request.json`.
The answer lists each file with its size, then what was `missing:` and why. `katana studio city make out.glb @folder/request.json` models from that folder without the network. The same in the tool: `StudioCity(op="fetch", place=..., out="folder")` (photos included; `photos=false` leaves them out).

The skill `real-city` tells the local model when to use `fetch`, `make` and `shot`.

## `find` and `make`

`find` prints `{"name","country","center":[lat,lon],"size":[x,z],"areas":[{"name","center"}]}`, areas ordered by how well known they are. `make` prints one line per stage. On failure both print a line `error: ...` and return a code other than 0.
`make` takes every key below. The GLB has `extras.world.spawn`, `extras.world.colliders` and `extras.world.spots`, `{"name":[x,y,z]}`: squares, services, streets and shops, on the ground, where one can stand.

## Keys

| Key | Meaning |
|---|---|
| `place` | the name, parts separated by commas |
| `center`, `size` | `[latitude, longitude]`, and `[x, 0, z]` from 40 to 2000 m (default 300) |
| `cache`, `photos`, `previews` | folder of the downloads; folder of the user's photos; pictures to take, 0 to 6 |
| `outlines` | `false` leaves steps 3 and 4 out |
| `op` | tool only: `make` (default) or `fetch` |
| `map`, `relief` | instead of `place`: the user's own files; nothing is downloaded. `.osm` (also gzip) or `.osm.pbf`; `.hgt` or GeoTIFF (16 or 32 bit integers, 32 bit floats; not packed, LZW or deflate; latitude and longitude, WGS 84 UTM or SIRGAS 2000 UTM), one file or a list |
| `country` | two letters; default from the place, or from `addr:country` in the map |
| `footprints`, `palette`, `tints` | with `map`: a file with one GeoJSON polygon per line; facade colours; `[lat, lon, "#rrggbb", heading]` |
| `heights`, `old` | with `map`: a GeoTIFF with the height of the buildings above the ground, in metres (0: nothing built, negative: no data); `[lat, lon]` of known heritage |
| `fill`, `infill` | add what maps usually leave out; `infill` only for the assumed houses |
| `interiors` | how many rectangular buildings near the center get rooms, stairs and furniture (default 0) |
| `vegetation` | 0 to 1 (0.7) |
| `drive` | `right` or `left`; default from the country |
| `models`, `textures`, `plain`, `px` | as in `StudioWorld`; parked cars appear only when `models` has a `car` |
| `max_tris`, `seed` | limit of triangles (4,000,000), and the seed of what is assumed |

## Countries

`src/body/city_region.c` is a table: facade palettes and trims, the most old houses a quarter may have (0: the old look of the table does not exist there), share of modern and brick houses, flat and metal roofs, tile colour, window grilles, garages, balconies, awnings, overhead wires, storeys and lot size of
an assumed house; and two lists, driving on the left and yellow centre lines. A country without a row uses a neutral one. No place is named in the code.

## Old quarter or new quarter

The country only says what an old and a recent house look like there. Which one a street gets comes from the data within 150 m of it (`src/body/city_style.c`), each sign weighted by its distance:

- **old**: `start_date` before 1930, `heritage`, `historic` (memorials and works of art do not count), an old `building:architecture`, streets of setts or cobblestone, and heritage photographed there (Commons categories);
- **recent**: buildings of 4, 6 or 8 storeys and more, offices, `start_date` after 1945, modern architecture. Recent quarters also get more flat roofs, and in a clearly old or recent quarter the ground around the buildings is paved, not lawn.

Without any sign of old, nothing is old: a colonial-looking street needs evidence. A tag of the building itself wins over the quarter. `extras.map.buildings[].look` is `old`, `common` or `recent`.

## Rules

- **Position**: a transverse Mercator centred on the place. +X is east, -Z is north. The height of the lowest point is 0, and `extras.map.origin.elevation` says which altitude that is.
- **Street width**: `width`; else `lanes` x 3.05 m plus parking; else a table by class. Sidewalks: `sidewalk` tags; else by class, narrowed when buildings leave no room.
- **Street height**: follows the relief, smoothed, with a maximum grade by class. A bridge goes over water and over the streets of a lower `layer`; the clear height is in the answer. Tunnels are left out.
- **Building height**, in this order: `height`; `building:levels` x the storey height of its kind (house 2.9 m, apartments 3.0, shop 3.3, office 3.5, industry 6); the measured height (`heights`); the median storeys of three or more buildings of the same kind within 130 m that have data; a table by kind and area. `extras.map.buildings[].height_from` says which one was used. `building:part` replaces the outline.
- **Roof**: `roof:shape` (flat, gabled, hipped, pyramidal, skillion, round, gambrel, mansard, saltbox, dome), with `roof:height`, `roof:angle` or `roof:levels`; else by kind. An L-shaped house gets one roof per wing. An outline that is not rectangular turns hipped, round, gambrel, mansard and saltbox into gabled.
- **Facade**: real openings in the outline, with the finishes of `world_facade.c` wall by wall. The front faces the street of `addr:street`, or the nearest. A wall that touches a neighbour is blind up to its height. `building:colour` and `building:material` are used.
- **Street details from the map**: lamps, poles and power lines, trees and tree rows, benches, bins, bus stops, hydrants, traffic lights, stop signs, crossings, walls, fences, hedges, gates, bollards, steps, rails.
- **Assumed houses** (`infill`): a side of a street where less than half of the frontage is built gets terraced lots on the sidewalk line, clear of streets, water, squares and mapped buildings. Where there are measured heights, a lot is built only where something stands, with that height; a wide outline with a tower on it becomes a low base and a tower, and tall buildings that neither map nor outlines have are added. They are marked `assumed` in `extras.map.buildings`; those from step 3 are marked `outline`.
- **Added by `fill`**: a pole with a lamp and wires every 31 m or so on streets with sidewalks and no mapped pole near, wires to the houses, corner plates with the real street names, front walls with gates for houses set back from the street, trees on wide sidewalks and in yards. `false` leaves them out.

With a limit of triangles, detail is taken away far from the center first: facades, then window frames, then plants.

## Colours in the file

Each facade colour is a material of its own (`paint_white_00` ... up to 40 per surface) with the texture and `baseColorFactor`, so a program that ignores vertex colours still shows it. Small differences, tile by tile,
stay in `COLOR_0` as a factor close to 1. Leaves and ground use `COLOR_0` as well.

## Credit (required)

`-credits.txt` has all of them, including each photo that gave a colour. 
OpenStreetMap data is under the ODbL: **show "© OpenStreetMap contributors"** wherever the place is seen (credits screen of a game, caption of an image). The GLB carries it in `asset.copyright` and
`extras.map.attribution`, with the credit of the relief when the source is recognised from the file name (SRTM, Copernicus). `extras.map` also keeps every street line and building with its OSM id. A picture made from the GLB does not carry the credit by itself.

## Checks

The generator refuses a scene with values out of range, and reports in the answer: buildings that overlap a street, ground above a floor, bridge spans too low. `tools/citytest/sample.py <folder>` writes an invented place
(no real data) as XML, PBF, HGT and GeoTIFF; `sh tools/citytest/build.sh && tools/citytest/citytest <folder>` compares the formats, repeats requests and tries bad input.

## Limits

- Tried on 400 m of four cities (Santa Luzia, Belo Horizonte, Lisbon, São Paulo). Where the map has few buildings most of the houses are assumed or only an outline: a street looks like one of the region, not like that street.
- Measured heights blur over about 4 m and are from 2023: a narrow house takes part of the height of its neighbour, and a tower is a box of the right place, size and height, not its real design. Lisbon and the rest of Europe, North America, Japan and Australia have none.
- Outlines from above merge terraced houses; churches and monuments become plain volumes of their kind, not their real shape.
- The Mapillary path was never run with a token.
- Height data of 30 m or 90 m per pixel does not have street-level shape, and surface models (Copernicus, SRTM) include roofs and tree tops: dense centres and woods come out higher than the ground.
- Street junctions are the union of the street widths: no turn lanes, islands or curb radii from the map. Traffic lights and signs are placed by rule around the mapped point.
- Collision: poles, walls, gates and other pieces are in `extras.world.colliders`; ground, bridges, walls and roofs of buildings are meshes marked `"solid":true`, to be collided triangle by triangle. `katana studio walk` was not run on such a place.
- Plants are generated, stored once and repeated by reference. Cars, lamps and benches are plain test shapes unless `models` gives realistic files.
- The whole place is one GLB split in 128 m tiles by material, with no streaming and no levels of detail between files.
