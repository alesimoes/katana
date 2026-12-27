# Game studio: materials and textures (`src/studio/mat/`)

**State on 2026-12-27.** Built and checked with its own test, without a language model and without a real run of the image model. The contract is
`src/studio/api.h` and [`architecture.md`](architecture.md); the entry is `mtl_make`, announced as `ST_MAKER_MAT`. No library and no downloaded texture.

## What the model writes

| `kind` | Makes |
|---|---|
| `material` | a material on a simple `shape` (`box`, `ball`, `cylinder`, `slab`, `card`), or on an existing model with `"on"` |
| `ground` | a slab 4 x 0.1 x 4 m, grass if no material is given |
| `card` | crossed sheets with cut-out (grass, hair, mane); `"sheets"` 1 to 16 |
| `atlas` | up to 64 materials in one texture and one material |

```json
{"kind":"material","material":"wood","color":"#5b3a22","shape":"box"}
{"kind":"material","material":"brick","on":"parts/tower.glb","target":"walls"}
{"kind":"atlas","atlas":["wood",{"material":"steel","px":512},"brick"]}
```

| Key | Meaning |
|---|---|
| `material` | a name below, or words in Portuguese or English (`"parede de tijolos"` gives `brick`) |
| `params` | the parameters of that material; they are also accepted at the top level (`"melanin":0.7`) |
| `color` | `#rrggbb`, for the materials that have a colour |
| `px` | side of the texture: 64 to 2048, a power of two. Default 512 (256 for each item of an atlas) |
| `tile_m`, `relief` | metres covered by one repeat; multiplier of the relief (0 to 10) |
| `graph` | the text of a texture graph instead of a ready material |
| `image` | a PNG or JPEG file to turn into a material |
| `prompt` | words for the image model |
| `on`, `target`, `tiles`, `uv` | the GLB to change, the name of a mesh, node or material in it (`*` = all), repeats over its own UV, `"box"` to ignore its UV |

## Ready materials

`skin` `scales` `cotton` `denim` `silk` `knit` `leather` `steel` `gold` `copper` `rust` `painted_metal` `wood` `planks` `bark` `granite` `marble` `rock`
`cobblestone` `brick` `concrete` `asphalt` `plaster` `soil` `sand` `gravel` `grass` `moss` `leaves` `fur` `rubber` `plastic` `ice` `snow` `lava`
`grass_card` `hair_card`. Each one is a graph in `presets.c`, in the same language the model can write. `tools/mattest/mattest graph <name>` prints it.

Parameters other than `color`: `skin` melanin, blood; `cotton` threads; `steel`, `gold`, `plastic` roughness; `copper` patina; `rust` rust;
`painted_metal` wear; `wood` rings; `planks` boards; `marble` vein; `soil` wet; `grass` dry; `fur` length; `lava` heat.

## The graph

One node per line (or `;`), `name = operation inputs key=value`. An input is a node above, a number or a colour.

```
param color #8a5a3c
set size_m=0.6 height_m=0.004
n = noise scale=6 octaves=6
c = cells n n scale=12 out=edge warp=0.1
height = smooth c lo=0 hi=0.3
albedo = tone $color n vary=0.5
rough = levels n to0=0.6 to1=0.9
```

- Outputs, by name: `albedo` (required), `height`, `rough`, `metal`, `ao`, `emissive`, `opacity`. What is missing is derived.
- Generators: `noise white cells bricks weave knit wood wave uv strands scatter photo`. Filters: `add sub mul min max screen overlay diff mix levels smooth
  pow inv band norm ramp tone gray blur warp tile curv skintone`. A wrong key or name returns the line, the cause and the accepted keys.
- `set`: `size_m height_m density friction bounce ior sheen sheen_rough clearcoat clearcoat_rough transmission emissive alpha=cut|blend cutoff normal rough0
  twosided`.
- **The same operation with the same settings gives the same pattern**, so `out=height` and `out=id` of the same `cells` match. Use `seed=` for another one.
- Every generator is periodic on the square, and every filter wraps, so a graph has no seam to repair. The exception is `strands wrapy=no`, used by the cards.
- The graph is computed at twice the size and reduced (up to `px` 1024).

## Derived maps

- **Normal**: from the relief in metres (`height_m` over `size_m`), so the slope does not depend on the resolution. glTF convention, green up.
- **Ambient occlusion**: 32 rays per pixel over the relief, cosine distribution around the normal, with wrap; reach is a quarter of the texture.
- **Roughness**, if the graph gives none: `rough0` plus the variance of the fine slopes.
- **From a picture** (`image` or `prompt`): centre square, large-scale light removed, borders joined along the path of least difference, relief estimated from
  light and dark. Roughness, metal and scale come from the closest ready material. That relief is a guess: dark is taken as low (`"invert":1` changes it).

## Image model

`prompt` runs `katana render generate` (Stable Diffusion, 512 x 512, [`../render.md`](../render.md)) only if the models are installed; the agent's GPU memory is released and
taken back as in the `Render` tool. The picture is kept in `~/.katana/cache/textures`, because the studio builds the parts several times. Without the models, or
if it fails, the ready material closest to the words is used and the note says `prompt not used` with the reason.

## Output

One GLB: base colour (with alpha for cut-out), normal, occlusion/roughness/metal in one image, and emission, as embedded PNG. Sheen, clear coat, IOR, transmission and
emission strength use the ratified `KHR_materials_*` extensions, listed only in `extensionsUsed`. `extras` of the material hold `size_m`, `density`, `friction` and
`restitution`; the root node has `extras.collision` with the mass from volume and density.

A model without `TEXCOORD_0` gets box projection in metres. This separates the vertices by triangle (the triangle count stays the same).

## Checks

`sh tools/mattest/build.sh && tools/mattest/mattest selftest <folder>`, then `python3 tools/mattest/glbcheck.py <folder>/*.glb` (an independent reader: numpy and PIL).
Result on 2026-12-27: 111 checks, no failure, and the ten GLB files accepted by the reader. The same run under the address, leak and undefined-behaviour checkers is clean. The checks cover the seam, mean colour and metal/not-metal split of every
ready material, the same bytes for the same request, the shapes, the atlas, a material put on an existing model, 150 damaged models and the error messages.
What is no longer used in a model that receives a material (old material, images, vertices) is removed from the file, unless it has an extension this code does not know.
`mattest sheet out.png wood steel ...` draws ball, floor with repeats, colour, height, normal and packed map. All ready materials were looked at in these sheets.

## Limits

- No real image from the image model was turned into a material: that path was tested with a substitute program.
- Skin has pigment and relief but no light scattering below the surface: glTF has no ratified extension for it. A body needs the texture laid out on its own UV
  (lips, cheeks, nails); this module only makes the tiled skin.
- Fur and hair here are textures and cut-out cards, not strands.
- One repeat pattern is visible on large floors; there is no blending of variants.
- An atlas cannot repeat inside itself, and sheen, clear coat and transmission are dropped in it (the note says so). It does not merge the materials of an existing model.
- Box projection uses the scale of the node itself, not of its parents, and does not support shape keys.
- With `prompt`, "same input, same bytes" holds while the stored picture exists.
- Textures are PNG; there is no GPU-compressed format (KTX2).
- Threads are not used on Windows, and the image model is not available there.
