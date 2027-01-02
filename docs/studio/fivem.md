# Studio: a model becomes a FiveM resource

**State on 2026-12-28: `katana studio fivem make` writes the whole resource for vehicles, props, interiors ([fivem-interior.md](fivem-interior.md)), open-world maps, people and clothes ([fivem-ped.md](fivem-ped.md)), game files included, in C and with no external program
(`src/studio/fivem/`, module `studio_fivem`). No file made here has been loaded in the game: there is no GTA V on this machine. No language model has used the tool.
The layout was compared field by field with one public vehicle made by others (two `.yft`, one `.ytd`), read locally and not kept here.**

```
StudioFivem(file="truck.glb", name="wedge", out="resources/wedge")
katana studio fivem make <model.glb> -o <folder> --name N [--kind vehicle|prop|interior|map|ped|clothes] [--at x,y,z,heading] [--label "..."] [--mass kg] [--class VC_OFF_ROAD] [--audio raiden] [--petrol] [--color N | --paint #rrggbb [--matte]] [--rim #rrggbb] [--liveries N]
katana studio fivem make <city.glb> -o <folder> --name N --kind map --at x,y,z[,heading] [--block 128] [--tris 150000] [--objects 200] [--tex 1024] [--far 1500]
katana studio fivem check <model.glb | resource folder | .yft .ydr .ydd .ytd .ymt .ybn>
katana studio fivem open <.yft | .ydr | .ydd | folder of an interior, map, ped or clothes> -o <file.glb>
```

## In one call, and into the server

`StudioVehicle`, `StudioWorld`, `StudioFinish` and `StudioCharacter` take `fivem=true` and end with the resource; for a model that already exists: `katana studio ship <model.glb> [--kind prop|vehicle|interior|map|ped|clothes] [--name N] [--at x,y,z,heading] [--sex m|f]` (clothes also `--slot`, `--only`, `--bone`, `--fit`).
Without `--kind` the file says what it is: wheels, a skinned body with legs, rooms, or a scene made as a city, hillside, farm or landscape; anything else is an object. `StudioCharacter` chooses with `kind`: `ped` (default), `clothes` or `both` (two resources, the second called `N_wear`).
All use `src/studio/ship.c`: `make`, `check`, then the server.

Say once where the server is, with a line in `~/.katana/katana.cfg` (or the variable `KATANA_FIVEM_RESOURCES`, which wins). The file of the work folder is not read for this.

```
fivem-resources=/srv/fivem/resources
```

- The resource goes to `resources/[katana]/<name>`. With `ensure [katana]` in `server.cfg` the next ones need no new line. `server.cfg` is read, never written.
- Each resource carries a mark with a sum of its files in `fxmanifest.lua`. A new version replaces only a folder with the mark and the sum intact. A resource with the same name made by others, or edited after it was made, stays, and the new one is `<name>_2`.
- A building or a map without `at` goes to a place chosen here (the desert airstrip; the sea to the northwest), not yet seen in the game.
- `/<name>` in the chat puts the player in the vehicle, for any player. On an open server delete that part of `names.lua`.

## What goes in

| File | Use |
|---|---|
| `<m>.glb` | the near model, with the bones of the game as nodes without mesh (`chassis`, `wheel_lf`, `door_dside_f`...), front at -Z, metres |
| `<m>_lod1.glb` to `_lod4.glb` | copies for distance. For a vehicle, `_lod1` is the main file and `<m>.glb` becomes `_hi.yft`. When `<m>` ends in `_live` or `-live`, the copies named without that ending are found too. For a person they are the far levels of the `.ydd`, each one only when it is lighter than what comes before it; without them the levels are made from the near mesh, with rougher hands and face, and a warning says so |
| `<m>_col.glb` | collision: convex solids hanging on the bones. Needed for a vehicle; without it a prop uses its lightest copy |
| `<m>_sign_1.png` | livery drawn over the paint, where it is not transparent |

Materials may carry `extras.katana`: `gta` (shader of the game), `layer` (`PRIMARY`, `SECONDARY`, `WHEEL`...), `light_id` (1 to 18), `gta_collision` (`CAR_METAL`...).
Without them the shader comes from the name and the kind of the material. A material without `layer` does not take the paint color of the game.

## What comes out

| File | Contents |
|---|---|
| `stream/N.yft` | up to four distance levels, skeleton with limits for doors, hood and trunk, one physical group per bone with collision, glass that breaks (without drawn cracks) |
| `stream/N_hi.yft` | the near model with the same skeleton and physics |
| `stream/N.ydr` (prop) | up to four levels and the collision inside, any shape, with a tree of boxes |
| `stream/N.ytd` | textures in DXT1, or DXT5 when transparent, with all smaller sizes; sides made powers of two, at most 4096 |
| `fxmanifest.lua`, `data/*.meta`, `names.lua` | vehicle |
| `fxmanifest.lua`, `props.lua` (prop) | the archetype registered by script (`RegisterArchetypes`), so there is no `.ytyp`; `/N` in the chat puts one in front of the player |

## Large objects (`fit.c`)

A house exported as an object passes the 16 MB a server advises per file. Four things are done on their own, and only when needed:

- **Textures**: the ones with more points per metre than the others are halved first, until the file with its pages is under 16 MB. Relief and shine keep half the points of the color.
- **Mesh**: when the `.ydr` is above 16 MB, triangles that barely change the shape are joined. Seams, sharp edges and borders between materials stay. The surface moves 2 mm at most (less on a small object); the output says how much.
- **Collision**: the boxes that `StudioWorld` wrote in the file are used when there are any, else the lightest copy of the model. More than 250 solids (the limit of one object) are joined into few, with the material kept per face.

- **Parts**: what is still too large is divided into several models at the same point, `N`, `N_p2`, `N_p3`..., with nothing lost. `/N` puts them together; who places the object with another script must attach the others to the first, as `props.lua` does. The collision is in the first.

An object more than 150 m across gets the advice to use `--kind map`.

## Open-world map (`--kind map`)

A large `.glb` (a district, a street, a farm; StudioWorld `city` or `farm`, or an imported town with separate nodes) becomes a map resource. `--at` is where the origin of the `.glb` goes in the world;
pick a free place, away from the city of the game.

| Part | How |
|---|---|
| Blocks | a grid of `--block` metres; a block above `--tris` splits in four, down to about 32 to 64 m. Triangles go to the block of their centre; edges longer than 32 m are halved first, so no crack appears |
| Repeated objects | a mesh placed 3 times or more, only turned and scaled, is one model in `stream/N_p*.ydr` placed many times. Over `--objects` in a block, the lightest ones are merged into the block mesh |
| Distance | each block has a near `.ymap` and a far one (`N_bXXX_lod`): a mesh joined on a grid to about 1/20 of the triangle budget, with 64 px textures. Near objects are its children; objects under 6 m just fade out. There is no SLOD level |
| Textures | shared `N_t*.ytd`, each filled up to 16 MB counted with the pages of the file, one `N_lod.ytd` for the far level; largest side `--tex`. A drawable uses one dictionary |
| Collision | `N_bXXX.ybn` per block, in world coordinates: `extras.world.colliders` and nodes marked `solid` when there are colliders; else every mesh except glass, water and leaves |
| Index | `N_bXXX.ytyp`, `N_p.ytyp`, `_manifest.ymf`, `fxmanifest.lua`, `map.lua` (`/N` in the chat goes there) |

`check <folder>` reads everything back: maps and their parents, models and boxes, texture dictionaries and their size, collision, manifest. `make` also compares the surface and the corners of the near level
with the `.glb`. Only the game can confirm: the link between the near and far maps (`parentIndex`, `childLodDist`, `contentFlags`, map `flags`), that a new `.ybn` streams from its own bounds
(and the `physicsDictionaries` of the map), the draw distances and the popping between levels. Not made: car paths, pedestrian navigation (`.ynd`, `.ynv`), occlusion, water, lights of the streets at night.

## Code

| File | Part |
|---|---|
| `rsc.c` | the container: pages, pointers, compression; bounded reading |
| `tex.c` | block compression, smaller sizes, texture dictionary |
| `src.c`, `shade.c` | geometry, bones and materials of the `.glb`; table of shaders and their parameters |
| `drw.c`, `bnd.c`, `frag.c` | drawable and skeleton; collision; the whole `.yft` and `.ydr` |
| `read.c` | reader and checker, and the way back to `.glb` |
| `district.c` | open-world map: blocks, far level, shared dictionaries, check |
| `map.c`, `mlo.c` | `.ytyp`, `.ymap` and `.ymf`, written and read; a building cut into rooms, portals, doors and collision |
| `bones.c`, `skin.c`, `ymt.c`, `ped.c` | the person of the game: bones, models with skin, list of parts, `.ydd`, clothes |
| `check.c`, `meta.c`, `cmd.c`, `tool.c` | model limits; texts; command; tool |

The layout of the files was learned from public documentation and open projects; the code is our own and nothing of the game is in the repository.

## What the check looks at

`make` opens what it wrote and follows it again from the first byte, without trusting the writer; `check` does the same with any resource or loose game file.

- Defect: `chassis` or a wheel missing, car backwards, sides swapped, wrong scale, more than 128 bones, collision missing on the chassis or a wheel, metas about different names, file of another
  edition or damaged, pointer outside the file, block split between two pages, index past the last point, point outside the box or tied to no bone, two bones with the same number, rest position that does not match its inverse,
  collision face or tree out of range, drawing order not listed in the level (the glass would not show), physical part without bone or group, no wheel mesh, dictionary out of order, triangle count different from the one written.
- Warning: solid that is not convex, texture asked for and not in the `.ytd`, bone number different from the one the game computes, texture loss below 28 dB, heavy triangle counts, no copies for
  distance, functions without a node, file above 16 MB in memory (advice, not a limit of the format).

## What only the game can confirm

- That the game accepts the files at all: reading them back and comparing them with one real vehicle proves that they agree, not that nothing else is needed.
- Shaders seen in the real vehicle, whose parameters, order, registers and vertex format were made equal: `vehicle_paint1`, `mesh`, `tire`, `shuts`, `interior2`, `badges`, `decal`, `licenseplate`,
  `lightsemissive`, `dash_emissive`, `dash_emissive_opaque`, `vehglass`, `vehglass_inner`. Registers of the others are extrapolated from the same rule: `vehicle_paint2`, `paint3`, `paint4` (the one used under a
  livery), `generic`, `basic`, `cutout`, `interior`, `emissive_opaque`, and all the shaders of props.
- Paint layers other than primary (1), secondary (2) and none (5). The class numbers at the start of each block: the real files carry other values there, so they seem not to matter.
- Doors: limits on the bone and no articulated body, as in the real vehicle. How they swing, latch and fall off has to be seen. A trunk lid hinged below its panel opens downwards, one hinged above opens upwards.
- Strength of the parts, how the body dents, how glass breaks (the record of each window is a neutral one, as in the real vehicle).
- `handling.meta`, camera offsets, `wheelScale` (0.68 times the wheel radius) and distances: starting values.
- The shine: it is derived from roughness and metal by a rule of ours.

## Other kinds

People, clothes, armour and things held in the hand: [fivem-ped.md](fivem-ped.md). Buildings: [fivem-interior.md](fivem-interior.md). A weapon that shoots is not made (`--kind weapon` says why).
Loose `.ybn` files are read; one is written only for an interior or a map.
