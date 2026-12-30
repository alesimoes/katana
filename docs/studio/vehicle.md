# Studio: vehicles modelled by the engine

**State on 2026-12-28: built (`src/studio/hard/`, `src/studio/vehicle/`, module `studio_vehicle`). Five body types were generated, their files read back and checked, and their pictures looked at.
On 2026-12-29 each body, with its full cabin and engine bay, became a FiveM resource from one Portuguese sentence, and the game files were read back and checked. No language model has used the tool, and nothing from here has been loaded in a game.**

```
StudioVehicle(request="carro preto com chamas", fivem=true)
katana studio vehicle "picape vermelha fosca com faixas brancas e rodas pretas" --fivem
katana studio vehicle <folder> ['{"body": "sedan", "color": "dark blue"}' | @request.json] [--fivem]
```

## One sentence to a car in the server

`request` is the sentence of the user, in English or Portuguese (`vehicle/order.c`). It fills only the keys that the JSON does not give, so any key below corrects it. In Portuguese a color belongs to the name before it
("rodas pretas"), in English to the name after it ("black wheels"). Words after "with"/"com" that mean nothing here are named in the answer; a body that does not exist (SUV, van, motorcycle) is an error.
`--plan` shows what was understood and makes nothing. The keys `body`, `color`, `decal` and `finish` also take the Portuguese words. In a conversation, a request to make a car brings the ready call with it (hook `request` of the module).

`fivem: true` (or "FiveM" in the sentence) goes on to the finished resource (`studio/ship.c`): it is made, opened and checked in `<out>/fivem/<name>`, with the textures at 2048 instead of 4096, the class, sound, mass and paint number of the
game that match the car, and a short answer with the `ensure` line and the chat command. Without `out`, the folder is `vehicles/<name>`; without `name`, the name comes from body, color and decal (`sedan_black_flames`).
Installing in the server is in [fivem.md](fivem.md).

No model file, no external program: the body is computed from measures. The designs are generic, with no brand, badge or lettering; the plate is blank. This is the exception to the rule that assets are made
elsewhere ([studio.md](../studio.md)), asked for by the owner on 2026-12-28.

## Request

Everything has a default. A value the generator cannot do is an error that says what can be used; an unknown key is ignored and named in the answer.

| Key | Values |
|---|---|
| `body` | `sedan`, `hatch`, `sport`, `pickup`, `wedge` (angular pickup of flat planes) |
| `color`, `color2`, `wheel_color`, `caliper_color`, `trim_color`, `interior_color` | a name (black, white, silver, gray, graphite, red, orange, yellow, green, blue, purple, pink, brown, beige, gold, bronze; dark red, dark green, dark blue) or `#rrggbb`. `color2` is the second color of `stripes` and `two_tone` |
| `finish`, `metallic` | `metallic`, `gloss`, `pearl`, `satin`, `matte`; `metallic` 0 to 1 overrides |
| `decal`, `decal_colors`, `decal_length` | `none`, `flames`, `stripes`, `two_tone`; 1 to 3 colors, root to tips; 0.3 to 0.95 of the length |
| `doors`, `spokes`, `tint`, `lights` | 2 or 4 (`sport` has 2, `wedge` has 4); 4 to 14; glass 0 clear to 1 dark; lamps lit in the materials |
| `length`, `width`, `height` | metres, up to 12% from the body's own. The body stretches; wheels grow with the height and stay round |
| `mass`, `seed`, `name` | kg, written in the file; shape of the flames; file name |
| `quality` | `game` (default, 207 to 228 thousand triangles by body; it was 168 to 189 thousand before the full interior) or `show` (354 thousand for the sedan) |
| `texture`, `lods` | 512 to 8192 (default 4096); 0 to 4 copies (default 4) |
| `pictures`, `picture_size`, `samples` | `front34`, `front34_r` (the other side), `rear34`, `side`, `front`, `rear`, `top`, `lamp`, `cabin`, and inside or opened: `driver`, `dash`, `seats`, `door`, `engine`, `trunk`, `open`, `open_rear` (default the first two, `[]` for none; up to 16); `[1280, 720]`; 96 paths per pixel |

## Files

| File | Contents |
|---|---|
| `<name>.glb` | the near model |
| `<name>_lod1.glb` to `_lod4.glb` | about 60, 22, 8 and 3 thousand triangles. From `_lod2` on, no steering wheel and brakes; from `_lod3` on, no cabin and the glass is opaque and dark |
| `<name>_col.glb` | convex solids on the same bones |
| `<name>_<view>.png` | pictures of the near model, by the path tracer of [techniques.md](techniques.md) |

These are the names and the layout that `katana studio fivem make` reads.

## Axes and bones

In the files: metres, +Y up, **front at -Z, right side at +X**, origin on the ground at mid-length. Inside the generator the front is +Z and the left side +X; the half turn happens when writing. For a Z-up game with
the front at +Y: `(x, y, z)` becomes `(x, -z, y)`.

A **bone is a node without a mesh**; its geometry is a child node named `<bone>_mesh`. All files of a vehicle have the same bones in the same places. Rotations are identity.

| Bone | Pivot |
|---|---|
| `chassis` | root, at the origin. `extras.katana`: `kind`, `level`, `mass`, `body`, `wheel_radius`, `wheel_width`, `rim_radius`, `seats`, `doors`, `decal` |
| `bodyshell`, `bumper_f`, `bumper_r` | fixed body; bumpers. The cabin hangs on `chassis` as the mesh node `interior_mesh`, with no bone |
| `bonnet`, `boot` | hinge line. `boot` is the trunk lid, the hatch or the tailgate |
| `door_dside_f`, `door_pside_f`, `door_dside_r`, `door_pside_r` | front edge of the door. `dside` is the left |
| `window_lf`, `window_rf`, `window_lr`, `window_rr`, `windscreen`, `windscreen_r` | middle of the pane. Side windows hang on their doors; the rear one of a hatch hangs on `boot` |
| `wheel_lf`, `wheel_rf`, `wheel_lr`, `wheel_rr`, `hub_*` | wheel centre. `hub_*` is disc and caliper, which do not spin. The rear nodes use the mesh of the front ones |
| `steeringwheel` | centre of the ring |
| `suspension_*`, `handle_*`, `seat_*`, `engine`, `overheat`, `petroltank`, `petrolcap`, `exhaust`, `platelight`, `interiorlight`, `headlight_*`, `taillight_*`, `brakelight_*`, `indicator_*`, `reversinglight_*` | points only |

## Materials

Metallic-roughness, with `KHR_materials_clearcoat` on paint and `KHR_materials_emissive_strength` on lamps. Each has `extras.katana` with `class` ([representation.md](representation.md)) and `gta`, the shader of the game.

- `paint`: with a decal, one color map and one metal-roughness map (PNG in the file) and **no `layer`**, so the game does not tint what is already painted. Without a decal, plain numbers and `layer: PRIMARY`.
- `paint_inner`: door edges and the folds inside the gaps, always plain.
- `rim`: `layer: WHEEL`.
- `light_*`: one material per lamp the game switches, with `light_id` 1 to 13.
- `glass`, `lens`, `lens_red`: `BLEND`, two-sided.
- `screen`: one 1024 x 1024 image as color and as light: the navigation map in the upper 598 lines, the instruments below. Drawn by `vehicle/screen.c`; it shows a parked car, and the needles are part of the picture.
- `marking`: backlit symbols on switches. It is not a lamp of the game and has no `light_id`.
- `upholstery`, `upholstery_insert`, `stitch`, `belt`, `headliner`, `cast_metal`, `cap_yellow`: cabin and engine, plain numbers.

There is no normal map and there are no tangents: gaps, rolled edges, seams and tyre blocks are geometry.

At `texture: 4096` a decal takes 32 MB of video memory in the game file, and the exporter warns that a server complains above 16 MB; ask for `texture: 2048` for an online server.

## UV

- **Paint**: one map for the whole vehicle, five flat views (left, right, top, front, rear) at the same scale, none mirrored. Loose painted pieces (mirrors, handles) sit in the free square on the right.
- **Everything else**: its own map per part, in 0 to 1, for a texture added later.
- Nothing overlaps in the near model; the command checks the paint on every run and says so. `hatch_lod2` has 59 overlapping texels out of 16.8 million. In `_lod3` and `_lod4` the simplification lets paint triangles cross, over up to 1.4% of the painted area (`wedge_lod4`).

## How the shape is made

1. **Mother surface** (`vehicle/hull.c`): one smooth body with no gaps, from a plan, a roof line and side profiles. Its normals are kept to the end, so a cut never dents the reflection.
2. **Cuts** (`hard/surf.c`): curves drawn in side, top or front view cut the mesh exactly, keeping the normals.
3. **Panels** (`hard/panel.c`): each region gets half the gap, a rolled edge, an inward fold and, if it opens, a back.
4. **Trim, lamps, wheels**: profiles, ribs, lathes and wires from `hard/part.c`. A headlight is a band that follows the edge of the hood at a fixed distance, from beside the grille round the corner of the fender; the top of the grille,
   the bumper seam and the light bones are derived from it. Rear lamps: red above, reverse light and amber indicator below.
5. **Cabin** (`vehicle/cabin.c`): dash, instruments, navigation screen, steering wheel, console, shifter, pedals, seats, belts, visors, mirror. Seams are real stitches, four triangles each.
6. **Doors** (`vehicle/door.c`): the panel follows the skin at a thickness that varies (armrest, pocket, soft top); door frame, seal, sill plate and pillars follow the outline of the same cut that made the door.
7. **Engine bay and trunk** (`vehicle/bay.c`): a tub that follows the hood opening, a generic in-line engine with its parts, a lined trunk or a truck bed. The sizes come from the room the body leaves.
8. **Paint** (`vehicle/paint.c`): the drawing is evaluated at the 3D point of each texel, so a flame crosses a door gap without a seam. Flames have three layers, each with its shadow, dark airbrushed edge and pin line. They start as points on the front fender and run back; the front of the car keeps the paint color.

`src/studio/hard/` knows nothing about cars: it is meant for armour, weapons and props too, but only vehicles use it today. There is no boolean of solids in it; `geo_bool` ([geometry.md](geometry.md)) does that.

## Checks

```
sh tools/vehicletest/build.sh && tools/vehicletest/vehicletest out/car '{"body": "sport"}'      the generator alone, built in seconds
python3 tools/vehicletest/check.py out/car/*.glb      reads the files back (needs numpy): UV, normals, winding, closed convex solids, gap between the doors, every light bone on its lamp and mirrored
```

## Limits

- Five body types. No van, truck, motorcycle, convertible, badge or lettering.
- The engine bay, the trunk, the stitches and the small parts exist in the near model only; the first distance copy keeps a simpler cabin.
- In the pictures the large panes are shot through a polarizing filter (weaker reflection). It is a choice of the picture; the file does not change.
- No wear, dirt, damage model or scratches.
- The engine is the same generic one in every body, resized; no electric, V or rear engine.
- The belts hang unfastened. The screens are still pictures.
