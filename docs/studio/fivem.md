# Studio: a model becomes a FiveM resource

**State on 2026-12-28: built for vehicles (`src/studio/fivem/`, module `studio_fivem`), up to the step before the game files. No car made here has been
loaded in the game: the programs that write `.yft` and `.ytd` are not installed on this machine. No language model has used the tool.**

```
StudioFivem(file="truck.glb", name="wedge", out="resources/wedge")
katana studio fivem make <model.glb> -o <folder> --name N [--label "..."] [--mass kg] [--class VC_OFF_ROAD] [--audio raiden] [--petrol] [--color N] [--stream <folder>]
katana studio fivem check <model.glb | resource folder>
```

## The chain

| Step | Who | State |
|---|---|---|
| 1. model with the bones of the game | `plugins/blender/bl_vehicle.py` (kit) and `bl_truck.py` (one truck), or any `.glb` with the right names | run, pictures looked at |
| 2. check | `studio fivem check` | run |
| 3. manifest and metas | `studio fivem make` | run; the values were never tried in the game |
| 4. armature, weights, solids, textures | `plugins/fivem/export.py` | run without Sollumz; the left doors and the hood were opened in Blender by their bones and drawn |
| 5. `.yft.xml` or `.yft` | the same script with the Sollumz extension | written, not run |
| 6. `.yft`, `.ytd` on Linux | `plugins/fivem/tobinary` with CodeWalker.Core | written, not compiled |

What to download, with version, size and licence, is in [`plugins/fivem/README.md`](../../plugins/fivem/README.md). `make` without the game files ends with
code 3 and says `INCOMPLETE`; the car does not show in the game until `stream/` has them.

## What the check looks at

- Defect: `chassis` or a wheel missing, car turned backwards, sides swapped, wrong scale, more than 128 bones, texture with a side that is not a power of two
  or above 4096, no collision or nothing solid on the chassis or a wheel, meta files about different names, game file that is still XML, of another edition, or absent.
- Warning: more than 65535 vertices in a material (the exporter cuts it), heavy triangle counts, no copies for distance, functions without a node
  (doors, lights, seats), nodes the game does not know, game file above 16 MB in memory.

The triangle counts and the 16 MB are advice, not limits of the format. The game files are checked by header only (type version and size once open).

## Values to adjust in the game

`handling.meta` starts from the mass and length of the model and from typical values of an electric pickup; speed, grip, suspension and the
camera offsets need a drive. `wheelScale` is 0.68 times the wheel radius, a rule of thumb. Windows break without cracks drawn (no shattermap).

## Other kinds

`--kind prop`, `clothes` and `ped` answer `not available`. Missing:

| Kind | Missing |
|---|---|
| prop | the `.ydr` export (the same extension does it) and a `.ytyp` with the archetype; the nearest to done |
| clothes, armour | fitting to the skeleton and body of the game's ped (names of bones, weights, slot such as `jbib` or `task`), `.ydd` export, `.ymt` of the component |
| ped | the skeleton of the game's ped with our person moved onto it, `peds.meta`, `.ymt` of variations, `.yft` and `.ydd` export |
