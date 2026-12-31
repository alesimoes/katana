# Studio: people, clothes and armour for FiveM

**State on 2026-12-28: `--kind ped` and `--kind clothes` write the whole resource in C (`bones.c`, `skin.c`, `ymt.c`, `yed.c`, `ped.c` in `src/studio/fivem/`), with no external program, and read it back.
No file made here has been loaded in the game: there is no GTA V on this machine. The list of what only the game can confirm is long, and is below.**

```
katana studio fivem make person.glb -o resources/bob --name bob --kind ped [--sex m|f] [--two-sided]
katana studio fivem make dressed.glb -o resources/street --name street --kind clothes [--sex m|f|both] [--slot auto|jbib|...] [--only names] [--fit joints.json|body.glb]
katana studio fivem make vest.glb -o resources/vest --name vest --kind clothes --slot task
katana studio fivem make helmet.glb -o resources/hat --name hat --kind clothes --slot p_head
katana studio fivem make rifle.glb -o resources/rifle --name rifle --kind prop --hold
katana studio ship person.glb --kind ped|clothes [--name N] [--sex m|f]      # writes, checks and installs in the configured resources folder
katana studio fivem check <resource folder | .ydd | .yft | .ymt>      katana studio fivem open <folder | .ydd> -o back.glb
```

## A whole person (`ped`)

Input: a `.glb` with skin and bones, standing, Y up, in metres, looking to any side. Joint names understood: ours (`thigh_L`, `upper_arm_L`), UE, VRM, Mixamo and the ones of the game (`SKEL_...`).
Joints the game does not have (twist, hair, skirt) give their weight to the nearest ancestor that has a place. The cape and skirt bones of a person made here are different: the game plays its own
animations and would leave those bones still. In a whole person they become springs (below); in clothes the cape goes with the chest and the skirt is shared between the pelvis, the thighs and the calves, and **they do not swing**; the export says so.

| File | Contents |
|---|---|
| `stream/N.ydd` | one model per component: the names of materials and meshes say which (`hair`, `jeans`, `shoes`, `tee`...), the bones say the rest; skin is cut into head and arms/torso. The head carries the skeleton |
| `stream/N.yft` | the 98-bone skeleton of a common person, with the proportions of the model, plus the bones that swing. No physical body |
| `stream/N.ytd` | textures: color up to 2048, relief and shine up to 1024; when the file would pass 16 MB of video memory, the heaviest are halved, relief and shine first and the face last |
| `stream/N.yed` | springs of the cape, skirt and long hair; only when there are any |
| `stream/N.ymt` | which components and textures exist |
| `peds.meta`, `client.lua`, `fxmanifest.lua` | `/N` turns the player into the person, `/N_npc` puts one in front |

The person keeps its own body: nothing is stretched. The animations of the game have the hip about 1.00 m above the ground, so the whole person is resized to it (by up to 25%, and the command says how much); beyond that it only warns.

### Cape, skirt and long hair (`stream/N.yed`)

The game has an expression dictionary per person, a small program that runs after the animation; one of its instructions ties a bone to a spring. `yed.c` adds up to 30 bones to the skeleton (128 in all): `cape_c_e` 4 x 3 from the chest, `skirt_c` 8 around the
legs, `hair_c_e` 5 x 2 from the head when the hair passes the chin, and writes a spring for each: stiffness, damping, limits of the turn on each axis, weight. `peds.meta` names the file.

- A spring has no collision and no wind. What keeps the cloth out of the body is the limit of the turn: 3 degrees inwards (1 from the second bone of a chain on), 40 to 65 outwards. So the skirt also keeps part of its weights on the legs, or a raised knee would come through.
- If the game ignores the springs, the person looks as before: cape with the chest, skirt with the legs, hair with the head.
- The file takes the place of the game's own expression set for this person (`ExpressionSetName` is `null`). That one drives the face and the muscle helpers, which our people do not use.
- The check opens the file again: sizes, signature, limits, and that every spring has its bone in the `.yft`.
- **Not confirmed**: nobody ran it in the game. The layout comes from public readers; the units of stiffness and damping are not public and were taken as 1/s2 and 1/s. If the cloth is too loose or stiff in the game, the table is `FY_KIND` in `yed.c`.

Clothes of the freemode person use the skeleton of the game, which cannot get bones. There the only real way is the cloth of the game (`.yld`), a simulated mesh with its own collision and pins. **katana does not write it yet**: public readers
describe the file, but it is a whole mesh with edges, pins and collision that must agree with the drawable, a wrong one closes the game, and there is no file here to compare with. A person of its own (`--kind ped`) is the way to have a cape that swings. No script native moves a single bone of a person, so a client script cannot do it either.

### Hair

Our hair is curves (`person.kgroom` beside the `.glb`), and the game only draws triangles. When that file is there, the hair module makes the same style in triangles (`katana studio draw --glb person.glb --groom person.kgroom --triangles hair.glb`,
`src/studio/gpu/cards.c`) and the exporter adds it to the person: an inner mass with a closed texture of strands, and over it strips that follow real strands of the style, with locks painted in a texture with cut-out transparency.
Eyebrows, lashes and beard are small strips that go with the head, kept a little above the skin; a full beard also has an inner mass. Under them the skin texture carries the start of every strand ([hair.md](hair.md)), so no clean skin shows between the strips. Hair and strips hang on the head; what falls below the chin also follows the neck and the chest. The `.glb` and our own pictures keep the curves.
Without the module `studio_gpu` the person is still made, without hair, and a warning says so. The smaller copies of a cut-out texture keep the same covered area, or the strands would vanish from afar.

### Metal

The material of a person in the game has no metal: the color of steel was drawn as light cloth, and plate armour looked like porcelain. A metal reflects and has almost no color of its own, so what it would reflect
standing outdoors is painted in its texture (`fh_metal` in `shade.c`): light sky above, a dark line at the horizon, ground below, streaks of light around, the relief of the piece, and shadow where one plate covers another.
Leather and cloth in the same texture are not touched. The highlight that moves with the light is still the one of the game. The painted light turns with the piece: an arm raised over the head keeps the light it had at rest.

### Weight

A person is brought to about 64,000 triangles with hair, and a garment to 18,000, before anything is written. The budget is shared by the size and the detail of each component, the head gets more, and the command says how many triangles each one lost and
how far the surface moved at most. Points are only removed, never moved, so weights, seams and texture positions stay exact; edges longer than 3.5 cm are not created, so knees and elbows still bend. A light model is not touched.
The game draws only the front of a triangle. Where the back of an open plate, a cape or a skirt can be seen from outside, it gets triangles of its own (whole pieces, up to an eighth of the budget); `--two-sided` does it for all.
Every component also gets three copies for distance (about 42%, 16% and 5% of the triangles, from 12, 30 and 75 m); of the hair strips fewer remain, and wider. `studio fivem open ... --level 1|2|3` shows a copy.

## Clothes and armour (`clothes`)

For the online person (`mp_m_freemode_01`, `mp_f_freemode_01`). From a dressed person it takes the garments and leaves the body, eyes, teeth and hair out; `--only` names what to take, `--slot` forces the place.
Each point is moved from our body to the body of the game: one move per bone (place, direction, length), mixed by the weights. A model whose bones are already `SKEL_...` is not changed.

| Slot | For | Slot | For |
|---|---|---|---|
| `jbib` | top | `task` | armour, vest |
| `lowr` | legs | `accs` | undershirt |
| `feet` | shoes | `teef` | scarf, chain |
| `berd` | mask | `hand` | bag |
| `hair`, `head`, `uppr`, `decl` | hair, head, arms, decals | `p_head`, `p_eyes`, `p_ears`, `p_lwrist`, `p_rwrist` | props: no skin, tied to one place |

- A hard piece without skin needs `--bone SKEL_Spine3` (or another): the piece where it is worn, on a person standing at the origin, looking at +Z.
- A prop without skin has its origin at the head joint, looking at +Z.
- More colors: `<model>_b.png`, `<model>_c.png`... beside the model, or `<model>_jbib_b.png` when there are several pieces.
- `/N [color]` in the chat puts the pieces on the player (collection natives of FiveM; needs a recent client).
- The game hides nothing by itself: pick arms (`uppr`) and undershirt (`accs`) that go with a new top.

`--fit` gives the real joints of the body: a `.json` such as `{"SKEL_L_Hand": [-0.55, 0.05, 0.12]}` (metres, origin at the hip, front +Y, left -X), or a `.glb` with the bones of the game. Joints not given are estimated.

## Weapons

`--kind prop --hold` adds the command `/N_hold`, which attaches the model to the right hand. It does not shoot. An add-on weapon that shoots is **not** made: the model itself would fit (a drawable with
a few bones), but the metas describe damage, recoil, sound and animations in some hundred fields, and nothing here could tell right from wrong. `--kind weapon` answers `not available`.

## What the check looks at

Every `.ydd`, `.yft` and `.ymt` is opened again from the bytes: pages and pointers, four weights that add to 255, bones inside the list, names against their hashes, order of the dictionary, bone numbers against the table,
rest position against its inverse, skeleton in the head and the same number of bones in the `.yft`, every component and color of the `.ymt` with its model and texture, counts, collection name against the `.meta`.

## What only the game can confirm

1. **The body of the freemode person.** Its rest position is not public, and no file of the game was opened to get it. The joints used are estimated from a public table of bone lengths, with the arms 45 degrees
   down, and are the same for man and woman. Expect clothes that do not sit exactly on the body, arms above all, until `--fit` gives the real joints. The surface of the body is not known at all, so skin may show through tight clothes.
2. **The axes of the bones.** The game plays absolute rotations, so each bone must have the axes the game expects: X along the bone, Y to the front, and in the hand to the thumb side. This follows a public table for trunk, legs and arms; for feet,
   fingers and head it is a rule of ours. A wrong axis shows as a twisted limb.
3. That a person without a physical body is accepted, and how it behaves when it should fall.
4. Registers and values of the shaders `ped`, `ped_alpha` and `ped_default_cutout`: names, order and vertex layout come from public tables, registers from the rule of the other shaders.
5. Meaning of the flags left at zero in the `.ymt`, and the values of `peds.meta` (those of an ordinary passer-by).
6. The turn of props (head and wrists) and the grip of `--hold`.
7. No facial animation is promised: eyes and jaw move with their bones if the model has them; the other face bones exist but hold no point. No first-person model.
9. The springs of the `.yed`: that they run, their units and their limits.
8. The hair uses `ped_default_cutout` (strips) and `ped` (inner mass): there is no hair shader in our public tables, so the shine of the strands is that of a common surface. The distances of the lighter copies are ours.

## Tried on

The test (`tools/tooltest/fivem.sh`) makes a person of boxes and reads the result with a second reader written apart.

Two finished characters also went through (2026-12-28). One of ours became a person of 5 components, 33,850 triangles and 98 bones (52 tied to its own joints); it was resized by 1.157, and its textures were reduced on their own from 19.3 to 14.3 MB (15 MB as a file, under the 16 MB the server advises). A character with Unreal joint names became a person too.
Top, leggings and shoes of the first became clothes for both bodies: size x 1.093, shoulders x 1.339. Opened back and looked at, the person is whole; the clothes keep their shape, but the top is visibly widened at the shoulders, which is only right if the estimated body is.
A woman with a long dress, a cape and long hair (2026-12-30) became a person of 128 bones, 30 of them with springs. With every spring at its inner limit, the ends of the cape stay 14 cm from the axis of the legs and trunk (18 at rest), those of the skirt 12 (13 at rest) and those of the hair 11 (12 at rest).
None of this was seen in the game.

## Sources

Facts only; no code was copied and nothing was kept: bone order, numbers and `peds.meta` values, [gta-v-data-dumps](https://github.com/DurtyFree/gta-v-data-dumps); bone lengths and axes, [qbx-editor](https://github.com/Qbox-project/qbx-editor) (GPL);
shader parameters, vertex layouts and the `.yed`, [fivefury](https://github.com/Hancapo/fivefury); the spring values of the `.yed`, [CodeWalker](https://github.com/dexyfex/CodeWalker) and openrage; file naming and `.ymt` contents, [durty-cloth-tool](https://github.com/DurtyFree/durty-cloth-tool) and
[star-clthn](https://github.com/Eministar/star-clthn); collections, [Cfx.re documentation](https://docs.fivem.net/docs/).
