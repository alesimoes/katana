# Studio: places of another age, medieval first (`src/body/world_era_*.c`, `src/studio/era/`)

The module `studio_era` and its tool `StudioEra`. One request makes an invented place of another age as one GLB in metres, furnished inside, with exact collision. The age is the parameter `era`; `medieval` is the only one that exists.

```json
{"kind":"realm","era":"medieval","size":[240,0,240],"seed":7,"previews":3}
```

```sh
katana studio part realm out.glb '{"era":"medieval","seed":7,"previews":3}'     # out-1.png, out-2.png, out-3.png
katana studio city shot out.glb view.png  X Y Z  X Y Z [sun azimuth] [paths per pixel]   # from where, to where
```

## Kinds

| Kind | What it is | `size` |
|---|---|---|
| `realm` | castle, moat, village, church, mill, wheat, river with a stone bridge, woods | 200 to 420 m, default 240 |
| `castle` | the castle alone, on its ground | 112 to 300 m, default 130 |
| `village` | the village alone | 140 to 400 m, default 170 x 180 |
| `cottage`, `townhouse`, `tavern`, `smithy`, `great_hall`, `keep` | one building, furnished | optional, the measure of the plan |
| `church`, `windmill` | one building, furnished | `church`: z is the whole length; `windmill`: fixed |

Other keys: `river`, `relief` (metres), `vegetation` (0 to 1), `seed`, `max_tris`, `models`, `textures`, `previews` (0 to 6), `plants` (a folder where the generated plants are kept between runs), `plain` (no textures).

## What is in a realm

- **Castle.** Curtain wall 6.8 m high and 2.2 m thick with a walk behind the battlements, reached by a stone stair; four round corner towers with a guard chamber; gatehouse with two drums, arched passage, portcullis (raised), open leaves, winch room; drawbridge (lowered) with chains over a water moat; great hall with dais, throne, long tables, open hearth, stained lancet windows; keep with a store below and the lord's chamber above; stable, wood store, well.
- **Village.** A dirt road from the drawbridge to a cobbled market square (well, market cross, six stalls, carts), then over a stone arch bridge. Houses face the road: stone, daub and timber frame, thatch, shingle, clay tile and slate. Tavern with rooms upstairs, open-fronted smithy with forge and anvil, church with bell tower, nave, chancel and churchyard, windmill, kitchen gardens with wattle fences, wheat fields.
- **Light.** Torches, candles, hearths and braziers are flames with a point light each (`KHR_lights_punctual`).

Every building can be entered. The seed changes the terrain, the river side, the road, the order, size and materials of the houses, the fields and the woods; the same seed gives the same bytes.

## Checks

The scene passes the same checks as the other places ([world.md](world.md)): nothing floats or overlaps, doors and steps have human measures, and a person 2 m tall and 0.40 m wide walks from outside to every room, from the drawbridge to the courtyard, the great hall, the keep and the wall walk. A layout that fails is drawn again from the same seed, up to 12 times.

## Named points

`extras.world.spots` of the root node gives points a mission can use as targets: `castle gate drawbridge courtyard wall_walk great_hall throne keep lord_chamber market well tavern smithy church altar churchyard mill bridge`.

## In a game project

`GameProject(op="new", era="medieval", title="...", language="pt")` asks nothing: it makes a realm from the name of the folder, a plain hero, an innkeeper, two bandits, a sword and a first mission (tavern, smithy, drawbridge, great hall, tavern), builds the Godot game and plays it. `GameThing(type="place", kind="tavern", name="...")` adds one building; the kinds above are valid there. See [director.md](director.md).

## Look

- Surfaces are PBR sets made by the materials module: `rubble_wall ashlar daub thatch clay_tiles shingles slate_tiles flagstones oak_beam straw`, added with this module and usable in `StudioMaterial`. The user's photos replace them by group in `textures`: `castle_wall dressed_stone daub beam old_planks old_oak thatch clay_roof shingles slate_roof flagstone street earth_floor straw ironwork canvas wicker hide copperware`, besides the groups of `StudioWorld`.
- Era pieces carry their own texture coordinates in metres, so courses follow a wall that is turned and grain follows the beam.
- Trees and shrubs are the plants of `studio_city`; grass tufts and wheat are patches made once and repeated by reference. A file in `models` (`tree pine shrub rock tuft wheat`) replaces them.
- `studio city shot` and the previews also draw the flames and the 16 lamps that matter most to the view, raise the exposure indoors, and clean the grain of an indoor picture (the light is smoothed, the textures are not).

## Adding another age

An age is one row of `g_era[]` in `world_era_core.c`: folk, wall, block, timber, floor and street materials, daub colours, poor and rich roofs, wall height and thickness, storey height, roof pitch. Add its name to `ER_AGES`, and to the `era` list of `src/studio/era/tool.c` and of `GameProject` (`src/studio/director/tool.c`, `run.c`). Walls, towers, roofs and arches (`world_era_core.c`) do not depend on the age. An age whose buildings or layout differ also needs its bodies (`world_era_house.c`), objects (`world_era_prop.c`) and layout (`world_era_realm.c`).

## Limits

- Weapons, animation, period clothes and armour are not here. Horses are made by another tool ([horse.md](horse.md)) and are not placed in the village.
- The drawbridge, the portcullis and the mill sails are still; doors are made as in `StudioWorld`.
- No animals, crops other than wheat, or boats.
- The planner of `GameProject` reads the ground in 0.5 m cells and wants 1.5 m free, so it does not go through the doors of a realm: a mission target inside the great hall is moved to its door, with a warning. The player of the game does walk in.

## Tests

`sh tools/worldtest/build.sh && tools/worldtest/worldtest` makes every kind with several seeds, compares bytes, checks the named points and the refusals. `sh tools/directortest/run.sh` plays the one-request project against a fake maker. `tools/tooltest/studio_tools.sh` calls the tool in the binary. `sh tools/eratest/build.sh` builds the tool alone, textures and pictures included, without the rest of katana.
