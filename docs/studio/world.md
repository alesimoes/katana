# Studio: urban and rural surroundings (`src/body/world_*.c`, `src/studio/world/`)

The module `studio_world` and its tool `StudioWorld`. Castles and medieval villages: [medieval.md](medieval.md). It makes one GLB of a place: terrain, streets, buildings with rooms, exact collision, all checked to human scale.

**Outdoors, the code lays the place out and the look comes from your files.** Terrain, streets and walls get photo textures or materials made by the module `studio_materials`. Trees, cars,
street lamps and whole buildings come from realistic `.glb` or `.gltf` files given in `models`. A kind with no file is a **plain test shape**, good for collision and for testing, not for a
finished game; the answer names every kind that is still plain. **Inside a building asked alone, the furniture is made here** (see below); a file in `models` still replaces any piece.

```json
{"kind":"city","size":[130,0,70],"storeys":4,
 "models":{"tree":["art/oak.glb","art/elm.glb"],"car":"art/van.glb","streetlamp":{"file":"art/lamp.glb","front":"x"}},
 "textures":{"asphalt":"art/asphalt","wall":{"file":"art/plaster","tile_m":3}}}
```

- **`models`**: kind of object, then a file, a list (they alternate), or `{"file","front"}` when the front of the model is not +Z. The whole mesh is kept, stored once and repeated by
  reference. A model is scaled to the space that the layout checked, keeping its proportions; a skeleton is written in its rest pose.
- **`textures`**: surface, then a folder with `diff`, `nor` and `rough` pictures. `tile_m` is the size of one repetition in metres (2 when not given, 5 on open ground). Without it the material is made here, at `px` pixels (1024).
- `"plain":true` writes the shapes with flat colours, for collision tests.

## Kinds

| `kind` | Default size (x, z) | What comes out |
|---|---|---|
| `city` | 130 x 70 m (40 to 400) | blocks, streets with lanes and crossings, sidewalks with curb ramps, lots with houses, shops and apartments, a small park when there are enough blocks, lamps, benches, bus stops, wires, trees, parked cars |
| `hillside` | 48 x 44 m (26 to 160) | dense, irregular self-built homes on a slope: terraces, alleys, public stairs, guard rails, flat roofs with water tanks |
| `farm` | 130 x 110 m (100 to 500) | terrain, river, dirt road, bridge, farmyard with house, barn, silo and water tank, fenced pasture, crops |
| `landscape` | 160 x 160 m (40 to 800) | eroded terrain with rivers, trees, shrubs and rocks |
| `house`, `shop`, `apartments`, `barn` | 9 x 10, 10 x 12, 16 x 16, 9 x 13 m | one building with rooms, doors, stairs and furniture |
| `tree`, `pine`, `palm`, `shrub`, `rock`, `streetlamp` | height in `size[1]` | one object |
| `bench`, `busstop`, `car` | fixed | one object |

Keys of `spec` (all optional): `storeys`, `relief` (metres), `river`, `furnished`, `interiors` (true or false), `vegetation` (0 to 1). A bad value in one of
these fails with the key and a value that works.

## One house or building alone (`house`, `shop`, `apartments`)

| Key | Values |
|---|---|
| `style` | `modern` (dark window boxes, wood slats by the door, concrete canopy, floor-to-ceiling windows with glass guards), `classic` (surrounds, shutters, quoins, cornice, porch with columns, tiled roof), `brick` (brick, stone lintels and sills, pilasters, steel awning), `plain` (the bare box of the cities). Without it, chosen by the seed |
| `roof` | `flat` or `pitched` (house) |
| `color` | `white`, `cream`, `ochre`, `rose`, `blue`, `green`, `grey`, `brick` |
| `rooms` | house and shop: `["living","kitchen","bathroom"]`, the first at the front, or one list per storey, each with its own walls: `living dining kitchen laundry bedroom closet bathroom office storage shop` |

The facade is added by `src/body/world_facade.c`: plinth, bands, window surrounds, mullions, entry steps and cover, downpipes, roof tiles one by one, gutters, chimney. Thin parts are
seen but do not collide. Each door is its own node, with raised panels and a handle. In the preview, `views` also takes a free camera
`{"eye":[x,y,z],"at":[x,y,z],"fov":70}` and `"cut": height` removes what is above, to see the rooms. The root of the `.glb` says, in `extras.world` (metres, Y up): `rooms` (type and floor of
each room, stairs left out), `spaces` (every space, stairs and elevator included: type, x0, x1, floor, ceiling, z0, z1) and `openings` (`door window void shopwindow entry lift`, and two opposite corners in the middle
of the wall). From them `katana studio fivem --kind interior` makes a FiveM interior: [`fivem-interior.md`](fivem-interior.md).

### Inside

- **Plan** (`world_plan.c`): each kind of room has a smallest and a largest depth (`g_wr_min`, `g_wr_max`). A slot deeper than that is split, and the rest becomes a room that goes with it:
  living gets dining, kitchen gets laundry, bedroom gets a closet or a second bathroom. So a large house has **more rooms than the list asked for**. Living and dining open to each other.
- **Furniture** (`world_items.c`, over the shapes of `world_shape.c`): 30 pieces modelled here with rounded edges, cushions, draped cloth, turned and bent parts: sofa, armchair, coffee table, TV unit,
  bookcase, bed, nightstand, wardrobe, dresser, dining table with chairs, sideboard, kitchen run with sink, range, hood and fridge, island, washer and dryer, basin, toilet, shower, bathtub, desk, clothes rack, shelves,
  lamps, plants, rugs. One palette per building. What is seen does not collide; each piece has a few invisible boxes that do.
- **Arrangement** (`world_rooms.c`): a rule per kind of room (sofa faces the TV, bed has its head on a wall and a nightstand each side, sink looks for the window). A place is accepted only if it keeps the
  front of every door free, covers no window, and a person can still walk between all doors and to the front of each piece.
- **Finish**: baseboards, crown moulding or a shadow cove (modern), wainscot in corridor and dining, floor and wall tiles one by one, accent wall, curtains, pictures, switches. Stairs have wood treads, white risers, balusters and a handrail.
- **Lights**: every lamp is a point light in the file (`KHR_lights_punctual`, candela, with a range), and its shade or bulb glows (`KHR_materials_emissive_strength`). Many engines limit how many
  lights are active at once; a two-storey house has dozens, so choose the near ones or bake them.

Cities, hillsides and farms use the same plans and arrangement with simple shapes and no finish.

**Triangles.** There is no limit unless the request gives one (`max_tris`), and it counts only the shapes made here, never your models. With a limit, the generator takes detail away
until it fits: round shapes first, then how many buildings have rooms, then furniture. The answer says how many buildings can be entered.

## Method

- **Terrain**: domain-warped gradient noise with ridges, droplet erosion, then collapse of slopes above the angle of repose.
- **Rivers**: depressions filled and flow routed by priority flood ([Barnes, Lehman, Mulla 2014](https://arxiv.org/abs/1511.04463)); width grows with the square
  root of the drained area, the exponent of Leopold and Maddock (USGS Professional Paper 252). The level never rises downstream, and the bed and banks are cut into the terrain.
- **Road**: cheapest path over the terrain with a cost for slope, then smoothed, limited in grade, cut into the ground, and bridged over water.
- **Buildings**: a floor plan with a corridor, rooms along it and stacked stairs; walls are built around their openings, so there is no boolean operation.
- **Hillside**: terraces that follow the contour, one row of homes per terrace, entered from the alley in front.

## Human scale

`src/body/world_scale.c` holds the table that both the generator and the check read.

| Measure | Used | Accepted | Source |
|---|---|---|---|
| Door, clear width x height | 0.82 x 2.10 m | from 0.80 x 2.10 | NBR 9050 ([guide of the state of Sao Paulo](https://saude.sp.gov.br/resources/centro-pioneiro-em-atencao-psicossocial-ajje/homepage/downloads/deficiencia-e-acessibilidade/guiapraticodeacessibilidade.pdf)); [ADA 404.2.3](https://www.access-board.gov/ada/) |
| Stair riser, tread | 0.175, 0.28 m | 0.16 to 0.18, 0.28 to 0.32 | NBR 9050; ADA 504.2 |
| Two risers plus a tread | 0.63 m | 0.63 to 0.65 | NBR 9050 |
| Stair width, shared and home | 1.20, 0.95 m | from 1.20, from 0.914 | NBR 9050; IRC R311.7.1 |
| Headroom | 2.10 m | from 2.03 | ADA 307.4 |
| Guard | 1.10 m | from 1.05 | [NBR 9077](https://www.mprj.mp.br/documents/20184/74453/nbr_9077_saidas_de_emergencia_em_edificios_2001.pdf) |
| Curb ramp | 1:12 | up to 1:12 | ADA 405.2; NBR 9050 |
| Sidewalk free strip, service strip | 1.70, 0.80 m | from 1.20, from 0.70 | [Sao Paulo sidewalk booklet, 2020](https://www.prefeitura.sp.gov.br/cidade/secretarias/upload/Cartilha%20de%20Cal%C3%A7adas%202020.PDF) |
| Traffic lane | 3.05 m | 2.70 to 3.60 | [NACTO](https://nacto.org/publication/urban-street-design-guide/street-design-elements/lane-width/) (10 ft; the range is a design choice) |
| Hillside alley | 1.60 m | 0.81 to 6.21 | ten street scenes in Rocinha, [arXiv 2105.03235](https://arxiv.org/abs/2105.03235), table A2 |
| Tread inside hillside homes | 0.26 m | from 0.254 | IRC R311.7.5.2 |
| Table, seat | 0.75, 0.45 m | 0.71 to 0.865, 0.43 to 0.485 | ADA 902.3, 903.5 |

Ceiling height, corridor of 1.20 m in homes and road grade (10%, up to 14%) are design values. NBR 9050 was read through the state guide, not in the standard itself.

## What is checked before the file is written

`world_check.c` reads the finished geometry, not the intentions of the generator. A scene or building that fails is drawn again from a derived seed, up to 12 times; after
that the request fails and says why. Single objects (tree, bench, car) are not checked.

- **Nothing floats**: every solid piece is connected by contact to the ground.
- **Nothing overlaps**: exact test between oriented boxes of different objects.
- **Doors and stairs**: size inside the table, floor on both sides, opening not blocked; equal risers and treads.
- **Rooms can be reached**: a person 0.40 m wide and 2.0 m tall walks from the street to every room of the buildings that have rooms, on a 0.2 m grid with doors open.
- **Outdoors**: free strip of the sidewalk clear, terrain not coming through floors, road on the ground and inside the grade, river wet, inside its banks and never uphill.

## Collision and surfaces

The root node has `extras.collision`, as the common format asks: the box of the whole scene. **That box is solid, so it is of no use for a place to walk in.** The exact shapes are in
`extras.world` on the same node, and a physics engine has to read them from there:

- `colliders`: `[shape, cx,cy,cz, hx,hy,hz, qx,qy,qz,qw, surface]`, centre, half sizes and quaternion in scene coordinates. `shape` is `box`, `cylinder`, `blob`, `gable`, `wedge` or `quarter`; the box always contains the shape.
- `surfaces`: friction by surface name (asphalt, grass, wood, water...). Starting values, not measurements.
- `rooms`: `[type, x0,x1, floor y, z0,z1]`; `spawn`: a free place to start.

Terrain, water and road are separate nodes, with `extras.solid` that says whether their mesh collides. Each door is a node with its origin on the hinge, `extras.open` (the
angle, in radians, that opens it) and a collision box of its own.

## Limits

- Everything here is invented. For a real place from map files, see [city.md](city.md).
- Cities are flat; only `hillside`, `farm` and `landscape` have relief. One request makes one type of surroundings.
- Texture coordinates follow the surface in metres, so a wall has no picture of its own (posters, stains) unless a building comes from `models`.
- Terrain blends grass, soil, rock and sand by layers with a soft edge; there is no blending by height of the material.
- Buildings are boxes with openings: no curved walls, balconies or pitched roofs outside houses. Doors swing; elevators are a shaft with a fixed door.
- The preview (`StudioRender`) refuses a scene of over 30 million vertices, and a repeated model counts every time: 16 trees of 3.9 million triangles do not fit. The `.glb` itself stores the model once. Use a lighter copy from `StudioModel(lods=...)` to see it.
- Plants made here are test shapes. Your models have no wind or season.
- The walk test covers rooms, not every terrace or roof, and assumes open doors.
- Not opened in any game engine, and no language model has asked for these kinds yet. Nothing was measured about speed.

## Test

```
sh tools/worldtest/build.sh && ./tools/worldtest/worldtest      # seeds, repetition, bad requests, planted defects
./tools/worldtest/worldtest city city.glb 3 130 0 130 120000    # one file: kind, output, seed, size, max_tris
python3 tools/worldtest/view.py city.glb city.png 40 28 90      # independent reader and picture; --cut 2.8 shows rooms
```

`WO_CHECK_ALL=1` prints every complaint of the check, for work on the generator.
