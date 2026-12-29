# Studio: a real place from map files (`src/body/city_*.c`, `src/studio/city/`)

The module `studio_city` and its tool `StudioCity`. It reads an OpenStreetMap extract and a relief file that you already have and makes one GLB of the place, in metres:
real streets, crossings, sidewalks, bridges, water, squares, vegetation, and each building on its real outline. `StudioWorld` ([world.md](world.md)) invents a place; this one follows a map.

**What the map says always wins; what it leaves out is a rule, and the answer counts both.** An extract has no photos: colours, windows and doors are assumed unless a tag gives them, so
the result has the plan, the heights and the names of the place, not the look of each house.

```json
{"kind":"citymap","map":"maps/centre.osm","relief":"maps/S23W044.hgt","center":[-22.9035,-43.1780],"size":[400,0,300]}
```

`katana studio part citymap out.glb '<json>'` does the same from the terminal.

## Where the files come from

Nothing is downloaded by the studio. Cut the area yourself:

- **Map**: `.osm` (XML, also gzip) from the export page of openstreetmap.org, or `.osm.pbf` cut with `osmium extract -b west,south,east,north`. At most 900 MB, and the scene must fit in 3 GB of memory, so cut a small area.
- **Relief**: `.hgt` (SRTM, 1 or 3 arc seconds, name like `S23W044.hgt`), or GeoTIFF (Copernicus DEM GLO-30 and others): 16 or 32 bit integers or 32 bit floats; not packed, LZW or deflate; latitude and longitude, WGS 84 UTM or SIRGAS 2000 UTM. A list joins up to 16 files.

## Keys

| Key | Meaning |
|---|---|
| `map` | the extract (required) |
| `relief` | file or list of files; without it the ground is flat |
| `center` | `[latitude, longitude]`; default the middle of the extract |
| `size` | `[x, 0, z]`, 40 to 2000 m; default the size of the extract, up to 600 m |
| `fill` | add what maps usually leave out (default true, see below) |
| `interiors` | how many rectangular buildings near the center get rooms, stairs and furniture (default 0) |
| `vegetation` | 0 to 1 (0.7) |
| `drive` | `right` or `left`; default from the position, by rough boxes of countries |
| `models`, `textures`, `plain`, `px` | as in `StudioWorld`; parked cars appear only when `models` has a `car` |
| `max_tris`, `seed` | limit of triangles (4,000,000), and the seed of what is assumed |

## Rules

- **Position**: a transverse Mercator centred on the place. +X is east, -Z is north. The height of the lowest point is 0, and `extras.map.origin.elevation` says which altitude that is.
- **Street width**: `width`; else `lanes` x 3.05 m plus parking; else a table by class. Sidewalks: `sidewalk` tags; else by class, narrowed when buildings leave no room.
- **Street height**: follows the relief, smoothed, with a maximum grade by class. A bridge goes over water and over the streets of a lower `layer`; the clear height is in the answer. Tunnels are left out.
- **Building height**, in this order: `height`; `building:levels` x the storey height of its kind (house 2.9 m, apartments 3.0, shop 3.3, office 3.5, industry 6); the median storeys of three or more buildings of the same kind within 130 m that have data; a table by kind and area. `extras.map.buildings[].height_from` says which one was used. `building:part` replaces the outline.
- **Roof**: `roof:shape` (flat, gabled, hipped, pyramidal, skillion, round, gambrel, mansard, saltbox, dome), with `roof:height`, `roof:angle` or `roof:levels`; else by kind. An L-shaped house gets one roof per wing. An outline that is not rectangular turns hipped, round, gambrel, mansard and saltbox into gabled.
- **Facade**: real openings in the outline, with the finishes of `world_facade.c` wall by wall. The front faces the street of `addr:street`, or the nearest. A wall that touches a neighbour is blind up to its height. `building:colour` and `building:material` are used.
- **Street details from the map**: lamps, poles and power lines, trees and tree rows, benches, bins, bus stops, hydrants, traffic lights, stop signs, crossings, walls, fences, hedges, gates, bollards, steps, rails.
- **Added by `fill`**: a pole with a lamp and wires every 31 m or so on streets with sidewalks and no mapped pole near, wires to the houses, corner plates with the real street names, front walls with gates for houses set back from the street, trees on wide sidewalks and in yards. `false` leaves them out.

With a limit of triangles, detail is taken away far from the center first: facades, then window frames, then plants.

## Credit (required)

OpenStreetMap data is under the ODbL: **show "© OpenStreetMap contributors"** wherever the place is seen (credits screen of a game, caption of an image). The GLB carries it in `asset.copyright` and
`extras.map.attribution`, with the credit of the relief when the source is recognised from the file name (SRTM, Copernicus). `extras.map` also keeps every street line and building with its OSM id. A picture made from the GLB does not carry the credit by itself.

## Checks

The generator refuses a scene with values out of range, and reports in the answer: buildings that overlap a street, ground above a floor, bridge spans too low. `tools/citytest/sample.py <folder>` writes an invented place
(no real data) as XML, PBF, HGT and GeoTIFF; `sh tools/citytest/build.sh && tools/citytest/citytest <folder>` compares the formats, repeats requests and tries bad input.

## Limits

- Never tried on a real extract: only on the invented place above. Real maps have broken outlines, missing tags and unusual cases that may show faults.
- Height data of 30 m or 90 m per pixel does not have street-level shape, and surface models (Copernicus, SRTM) include roofs and tree tops: dense centres and woods come out higher than the ground.
- Street junctions are the union of the street widths: no turn lanes, islands or curb radii from the map. Traffic lights and signs are placed by rule around the mapped point.
- Collision: poles, walls, gates and other pieces are in `extras.world.colliders`; ground, bridges, walls and roofs of buildings are meshes marked `"solid":true`, to be collided triangle by triangle. `katana studio walk` was not run on such a place.
- Trees, cars, lamps and benches are plain test shapes unless `models` gives realistic files.
- The whole place is one GLB split in 128 m tiles by material, with no streaming and no levels of detail between files.
