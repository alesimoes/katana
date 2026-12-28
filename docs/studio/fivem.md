# Studio: a model becomes a FiveM resource

**State on 2026-12-28: `katana studio fivem make` writes the whole resource for vehicles and props, game files included, in C and with no external program
(`src/studio/fivem/`, module `studio_fivem`). No file made here has been loaded in the game: there is no GTA V on this machine. No language model has used the tool.**

```
StudioFivem(file="truck.glb", name="wedge", out="resources/wedge")
katana studio fivem make <model.glb> -o <folder> --name N [--kind vehicle|prop] [--label "..."] [--mass kg] [--class VC_OFF_ROAD] [--audio raiden] [--petrol] [--color N] [--liveries N]
katana studio fivem check <model.glb | resource folder | .yft .ydr .ytd .ybn>
katana studio fivem open <.yft | .ydr> -o <file.glb>
```

## What goes in

| File | Use |
|---|---|
| `<m>.glb` | the near model, with the bones of the game as nodes without mesh (`chassis`, `wheel_lf`, `door_dside_f`...), front at -Z, metres |
| `<m>_lod1.glb` to `_lod4.glb` | copies for distance. For a vehicle, `_lod1` is the main file and `<m>.glb` becomes `_hi.yft` |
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

## Code

| File | Part |
|---|---|
| `rsc.c` | the container: pages, pointers, compression; bounded reading |
| `tex.c` | block compression, smaller sizes, texture dictionary |
| `src.c`, `shade.c` | geometry, bones and materials of the `.glb`; table of shaders and their parameters |
| `drw.c`, `bnd.c`, `frag.c` | drawable and skeleton; collision; the whole `.yft` and `.ydr` |
| `read.c` | reader and checker, and the way back to `.glb` |
| `check.c`, `meta.c`, `cmd.c`, `tool.c` | model limits; texts; command; tool |

The layout of the files was learned from public documentation and open projects; the code is our own and nothing of the game is in the repository.

## What the check looks at

`make` opens what it wrote and follows it again from the first byte, without trusting the writer; `check` does the same with any resource or loose game file.

- Defect: `chassis` or a wheel missing, car backwards, sides swapped, wrong scale, more than 128 bones, collision missing on the chassis or a wheel, metas about different names, file of another
  edition or damaged, pointer outside the file, index past the last point, point outside the box or tied to no bone, two bones with the same number, rest position that does not match its inverse,
  collision face or tree out of range, physical part without bone or group, no wheel mesh, dictionary out of order, triangle count different from the one written.
- Warning: solid that is not convex, texture asked for and not in the `.ytd`, bone number different from the one the game computes, texture loss below 28 dB, heavy triangle counts, no copies for
  distance, functions without a node, file above 16 MB in memory (advice, not a limit of the format).

## What only the game can confirm

- That the game accepts the files at all: reading them back proves that they agree with what is documented, not that the documentation is complete.
- The class numbers at the start of each block, the shader parameters, the paint layers other than primary and secondary, the names of the shared textures (dirt, plates).
- Doors: they have limits on the bone but no articulated body. How they swing, latch and fall off has to be seen.
- Strength of the parts, how the body dents, how glass breaks; wheel solids are discs.
- `handling.meta`, camera offsets, `wheelScale` (0.68 times the wheel radius) and distances: starting values.
- The shine: it is derived from roughness and metal by a rule of ours.

## Other kinds

`--kind clothes` and `ped` answer `not available`. Missing: fitting to the skeleton and body of the game's person (names of bones, weights, slot such as `jbib` or `task`), the `.ydd` writer (a
dictionary of the drawables that already exist here), the `.ymt` of the component and, for a ped, `peds.meta`. Loose `.ybn` files are read, not written.
