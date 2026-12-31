# Studio: finished assets from one request

**State on 2026-12-29: built (`src/studio/gen/`, module `studio_gen`). People were generated from a description only, drawn on the RTX 3050, and the pictures were looked at. No language model has used it.**

Rule (owner): the quality lives in the code and is the default. The model only asks; it never picks numbers.

This finishes a vehicle that already exists as a file. To make one from words, use `StudioVehicle` ([vehicle.md](vehicle.md)).

```
StudioCharacter(description="homem de uns 45 anos, forte, cabelo curto preto, de terno")
StudioCharacter(sex="woman", ancestry="indigenous", hair="long black", outfit="social", fivem=true, out="parts/ana")
StudioGenerate(kind="object", model="chest.glb", out="parts/chest")
katana studio generate <person|object|vehicle|scene> <folder> ["description" | JSON | @file]
```

## The chain

| Step | Person | Object, vehicle, scene |
|---|---|---|
| 1. source | the module `body` ([models.md](../body/models.md)), or `model` | `model`, a realistic file. **Without one: `not available`**, nothing here makes them from words |
| 2. classes | every material gets its class, from the file or its name; the class brings the technique ([representation.md](representation.md)) | same |
| 3. subdivision | parts with the largest triangles first, skin well before the rest, until the range of the role | only skin, cloth, leather, scales and stone. Metal, glass and wood have corners and are never rounded |
| 4. fine relief | pores by place on the face, lines (deeper with age), lip creases, skin colour and shine; weave, denim, leather grain | same, and stone, whose vertices move too |
| 5. skeleton and movement | idle, walk, run | the animations of the file |
| 6. hair | hair, beard, eyebrows and lashes in curves, module `studio_gpu` ([hair.md](hair.md)) | |
| 7. files | the whole model and copies for distance, with smaller textures | same |
| 8. check | the written file is opened again; the body check for people | same |
| 9. pictures | portrait with hair, and a sheet of six views (head and body, with the hair), drawn by the renderer ([renderer.md](renderer.md)) on the card, or on the CPU without one | a sheet of triangles only |

With `fivem` (or the word in the description) a person also becomes a FiveM resource, through `katana studio ship`: checked, and installed when the server folder is configured. `kind`: `ped` (default), `clothes` or `both` (two resources). A person with a defect in the check is not exported. Hair, eyebrows and beard are curves and do not go into the resource yet: in the game only the hair painted on the skin shows.

A step that a module off or missing code cannot do is printed as `pending: <step>: <why>`. Today always pending: hair that moves with
the animation, wheels that turn, and the techniques of the table that no module offers.

## Defaults by role

| Kind | Role | Triangles | Textures | Relief map | Copies | Strands |
|---|---|---|---|---|---|---|
| person | main | 100,000 to 200,000 | 4096 | 4096 | 3 | 120,000 |
| person | medium | 40,000 to 80,000 | 2048 | 2048 | 3 | 60,000 |
| person | distant | 5,000 to 20,000 | 1024 | none | 2 | 12,000 |
| object | main / medium / distant | 50 to 150 / 15 to 50 / 1 to 8 thousand | 4096 / 2048 / 1024 | 4096 / 2048 / none | 3 / 3 / 2 | |
| vehicle | main / medium / distant | 100 to 300 / 40 to 100 / 5 to 20 thousand | 4096 / 2048 / 1024 | none | 3 / 3 / 2 | |
| scene | main / medium / distant | 0.5 to 3 million / 150 to 500 / 20 to 100 thousand | 4096 / 2048 / 1024 | 4096 / 2048 / none | 4 / 3 / 2 | |

The table is `src/studio/gen/profile.c`. The person ranges are the owner's; the others are first values. Texture sizes are ceilings: a smaller source is not enlarged. In the role `main` a
model above the range keeps every triangle; the other roles are reduced to theirs.

A person is asked in plain words, in English or Portuguese: `description`, or any of the fields of [models.md](../body/models.md) and `hair`, `hair_length`,
`hair_color`, `beard`. All are optional. The program fills in the rest from the seed, prints what it chose (`chosen here:`) and what it read differently (`note:`), and
never asks back or fails for a word. Without `out` the tool writes to `characters/person_<number>`. Other keys, for who wants them: `model`, `name`, `seed`, `wear`, `armor`, `triangles`
`[low, high]`, `texture`, `relief`, `lods`, `strands`.

## Subdivision

`subdiv.c`: one level turns each triangle into four. Loop for triangle meshes; Catmull-Clark when at least 85% of the triangles pair into quads, which gives back the quad mesh a
model had before export. The rule is applied to welded points, so UV seams stay closed; UV, colour and bone weights (at most 4) are interpolated; shape keys go through the same rule as the
position. Open borders and hard edges (split normals) are treated as curves and stay sharp.

## Fine relief

`relief.c`: a height in metres, from the 3D position (no break at UV seams) or, for weave, from the UV. It is added to the normal map the material already has. Detail smaller than
about two texels fades out instead of becoming noise. It is refused, and said, when the texture repeats over the surface or is too coarse. Only stone moves
vertices: pores are far smaller than the triangles of a face, and moving them would deform it.

On a person made here the skin also gets, from the same places: colour (melanin in patches, blood on cheeks, nose and ears, darker pores, a few moles, freckles when
the description says so or by chance on fair skin), roughness (oilier forehead and nose, wetter lips) and the shade inside the pores. The places are measured from the vertices bound to the head
bone. A person of yours (`model`) keeps its own colour and gets the relief only.

## Face

- **Features**: 23 traits, a head shape and four small asymmetries are drawn from the seed, with the MakeHuman targets. The words for face, eyes, nose and mouth fix some of them. Without them every man of the same age had the same face.
- **Seed**: made from the description and the name, so the same request gives the same person and another name gives another. `seed` fixes it.
- **Shape keys** in the `.glb`, by muscle: `blink_left blink_right eyes_wide squint brow_down brow_up brow_inner_up jaw_open smile lip_raise frown pucker lips_part lips_press sneer`. Lashes and lower teeth follow the skin.
- **Expression**: `relaxed` (default), `neutral smile laugh serious angry sad surprised tired`. It is only the starting weight of those keys, so an animation can leave it.

## Clothes

`src/body/human_cloth.c` uses the pieces of the MakeHuman pack (CC0): 12 sets and 6 pairs of shoes. Each set is split by its panels (UV islands) into 11 upper and 7 lower garments, which
are combined; each garment gets a new cloth, colour (18) and pattern (8: plain, melange, breton, stripes, plaid, oxford, herringbone, pinstripe). Stripes and checks follow the cut of every panel, in
metres. Folds, seams, buttons and denim wear are kept; the logo of the pack is removed. Every cloth is its own material, with its own weave and roughness.

Anything the pack does not have (medieval clothes, armor, capes, hats, long dresses) comes from the [wardrobe](../body/wardrobe.md), by the key `clothes` or by words in the description.

What the person carries (a helmet under the arm, a sword in the hand, a shield on the back) and what the answer says about details that were not made: [hold.md](hold.md).

What the description does not say is drawn from the seed. `KATANA_FABRICS` may point to a folder with fabric scans named as Poly Haven names them (`cotton_jersey_diff_1k.jpg`, CC0); their
grain is then added. Nothing is downloaded.

## Files

`<name>.glb`, `<name>_lod1.glb`..., `<name>.kgroom` with `.1` (eyebrows), `.2` (lashes) and `.3` (beard), `<name>_portrait.png`, `<name>_sheet.png`. The `.glb` says its kind, role, speeds and hair file in the
scene's `extras`. No mesh of hair, eyebrow or lash is in it; the ones of MakeHuman only mark where the strands start.

## Limits

- Other engines do not read `.kgroom`; a game project puts the hair into the model as lines ([hair.md](hair.md), "In a game").
- The cuts of clothes are those of the pack. It has no dress, hoodie, sweatpants, men's shorts, long coat, uniform, sandals or boots; asking for men's shorts gives jeans.
- Expressions move the skin but make no new wrinkles, and there is no tongue.
- Short hair is `crop` (long on top, short at the sides), or `fade` for coily hair. There are no other cuts and no fringe.
- Each style has one parting and one crown; at the crown of `crop` the strands point at the camera and look greyer.
- Main textures are PNG: a main character is near 50 MB.

## Tests

`sh tools/gentest/build.sh <out>` compiles the chain without the rest of katana; `<out> selftest` checks subdivision, relief and the word list. `tools/gentest/person.sh` makes one whole person. `tools/tooltest/studio_tools.sh` checks the two tools, an object, and the answers when a module is off.
