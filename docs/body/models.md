# Bodies: where they come from

No body is drawn by code. A person is assembled by katana itself, in C, from the CC0 data of MakeHuman: a base mesh, sculpted shapes, a skeleton, skins and
clothes. An animal, or any other character, is a realistic model the user already has. Both end as one GLB that the character check
([`check.md`](check.md)) reads and that the clothes module ([`deform.md`](deform.md)) can add to. Stylized packs are not used. Blender is not needed.

```
katana body make '{"description":"homem de uns 40 anos, alto e forte, de jaqueta"}' man.glb [triangles]
katana body make '{"sex":"woman","age":"45","ancestry":"indigenous","outfit":"social"}' woman.glb
katana body make '{"kind":"dog","model":"my_dog.glb"}' dog.glb
katana body check woman.glb
```

The same requests come from the studio (`ST_MAKER_BODY`, [`architecture.md`](../studio/architecture.md) section 4). For a finished character, with hair, relief,
movement and pictures, use `StudioCharacter` ([generate.md](../studio/generate.md)).

## A head made on its own

`katana body head body.glb head.glb out.glb`: the network that makes a whole figure gives its face few points. A head made from a close portrait is scaled and placed over the head of the body (closest points, no rotation: both face +Z), the old head, neck and bare skin of the neckline are cut away, and both go into one file with their own textures. The head piece is a short bust (`rig_bust.c`): head, all the hair, neck, trapezius, tops of the shoulders and collarbones. Its base hides inside the clothes, so there is no seam on the neck:

- skin and hair are told apart by the two colors of the piece itself (middle of the face, top of the head); a braid that hangs below the bust is followed as a tube up to the chin, and the tip of a shoulder that touches it is told from it by color, measured on the loose part of the braid;
- below the chin, skin that is outside the clothes, or less than 0.6% of the height under them, is moved inside; what cannot be moved, or stays just over the clothes at the shoulders, is cut off and counted in the note;
- at the bottom of an open neckline the chest slopes forward until it touches the clothes from inside, so that no gap shows from above;
- a braid that runs into the clothes is lifted over them, slice by slice, by the mean depth of each slice, with the lift smoothed along the braid; the holes the network left under the braids are closed, and the patch copies color and relief from the whole braid one step further along the strand (material `hair_patch`, with a small texture of its own);
- a standing collar higher than the cut stays on the body; loose chips of the old hair and neck above the cut are left out. The old skin, and the new skin that does not fit under the clothes, are cut along a smoothed line that crosses the triangles, so the neckline has no teeth;
- the nape and the back of the bust, which the drawing does not show, take the color of the skin in front at the same height, as a smooth mean; bare specks surrounded by dark hair take the color of the hair around them. Both are painted inside the texture of the head, point by point (`src/body/rig_paint.c`), not triangle by triangle, so no facets show;
- below the chin the hair is a separate part (`extras.piece`: `head` or `bust`), so that it swings while the skin stays with the clothes.

Weights around that piece (`body rig`): away from the neck, hair and shoulder skin that the network made as one surface come apart, so the braid does not pull strips out of the shoulder; the skin of the neck passes to the face over about 2 cm; a collar that stayed on the body follows the chest, not the face; over the shoulder the change from chest to arm is spread about 3 cm along the surface, so fur and pads do not open in points when the arm goes up. Long hair gets 2 chains of 6 bones.

## A skeleton on a figure without one

`katana body rig piece.glb out.glb` puts the 68 bone skeleton of the human generator on a standing figure made elsewhere (TRELLIS.2, or any static `.glb`): Y up, facing +Z, arms away from the body. A body of ours is posed to the measures of the piece (hands, elbows, crotch, knees) and each point of the piece copies its weights. Mesh, textures and materials stay. Above the neck everything follows the head; a bust copies the weights of the clothes over it, and the bare neck goes from the neck bone to the head bone by height; the hand is turned and sized to the hand of the piece, and each finger has its own bones (fingers fused in the mesh bend together).

Around the armpit the nearest point of the donor is not enough: the inner edge of a wide sleeve hangs closer to the chest than to the arm, and would stay behind as a pointed web when the arm goes up. `src/body/rig_arm.c` decides there which points belong to the arm and which to the trunk, by the shorter way through the volume of the body to the core of each (air costs 3 times more), settled with the neighbors on the mesh. The change from one to the other is gradual only at the fold, over a width in meters, and lies more on the sleeve than on the trunk. On top of the shoulder the weights of the donor stay. Normals are not used: network pieces have linings and flipped faces. The fold of the armpit is hidden in the standing pose and the network often paints it in another color (shadow, shirt), which shows as a stripe when the arm goes up: when the clothes around it have one color, what differs there is repainted with it (`rf_pit`). A single mesh still stretches at the fold when the arm is above the shoulder: there is no cloth simulation.

## People

Every field is optional and takes plain words, in Portuguese or English (`src/body/human_words.c` has the words). `description` is a sentence that may say all of
them; a field wins over it. What nobody said is drawn from the seed so that it fits the rest. A word that is not known never fails: the nearest one is used, or a
drawn value, and the answer says which.

| Field | Values (and words like them) |
|---|---|
| `sex` | `male`, `female` |
| `age` | 1 to 90, "uns 40 anos", `child`, `teen`, `young`, `adult`, `elderly` |
| `height` | `short`, `average`, `tall`, `very_tall`, or 0.5 to 2.4 m |
| `build` | `very_slim`, `slim`, `average`, `athletic`, `strong`, `chubby`, `heavy` |
| `muscle` | `weak`, `average`, `strong`, `very_strong`, apart from the build: "baixo e gordo, mas forte". `huge` is a giant brute (adults): muscle shapes past the data of real people, wide shoulders, thick neck, large hands; the build does not add fat, the man is barefoot and, if nothing is said about clothes, shirtless. A description that says so wins over `strong` or `very_strong`. Height goes up to 3 m |
| `proportions` | free multipliers for any character, 1 = normal: `muscle` (to 3), `head`, `neck`, `shoulders`, `chest`, `waist`, `hips`, `arms`, `forearms`, `hands`, `thighs`, `calves`, `feet` (0.5 to 2.5), `pointed_ears` (to 1.5). Under 18 only head, hands, feet and ears change. `muscle: huge` is one ready set of them |
| `metal` | parts whose skin is metal (cyborg, robot): `left_arm`, `right_arm`, `left_leg`, `right_leg`, `torso`, `head`, `half_face`, `all`; several with commas. Clothes over a metal part hide it |
| `beard: long` | to the chest |
| `skin` | also `green`, `blue`, `red`, `purple`, `gray` |
| `top`, `bottom` | `top: none` (men): shirtless. Shorts for a man are the trousers cut at the knee; `torn_shorts` leaves a ragged edge |
| `shoulders`, `hips` | `narrow`, `wide` |
| `legs` | `short`, `long` |
| `neck` | `short`, `long`, `thick`, `thin` |
| `hands`, `head` | `small`, `big` |
| `ancestry` | `black`, `white`, `mixed`, `latino`, `indigenous`, `east_asian`, `southeast_asian`, `south_asian`, `arab`, `mediterranean`, `pacific`; two of them ("black and asian") give the mean |
| `skin` | `very_light`, `light`, `medium`, `tan`, `brown`, `dark`, `very_dark`, or `"#rrggbb"`; without it, a tone in the range of the ancestry |
| `face` | `oval`, `round`, `square`, `long`, `heart`, `diamond`, `triangular` |
| `eyes`, `eye_shape` | `brown`, `brownlight`, `blue`, `deepblue`, `lightblue`, `bluegreen`, `green`, `grey`, `ice`; `almond`, `narrow`, `hooded`, `deep`, `big`, `small`, `round` |
| `nose` | `big`, `small`, `wide`, `narrow`, `hooked`, `flat`, `upturned`, `bulbous`, `straight` |
| `mouth` | `full`, `thin`, `wide`, `small` |
| `outfit` | `casual`, `elegant` (social), `sport`, `work`, `urban`, `historical`, `armor`, `none`; or pieces, "red jacket and jeans". A person under 18 is always dressed |
| `clothes` | any garments in words, over or instead of the outfit: [`wardrobe.md`](wardrobe.md) |
| `top`, `bottom`, `top_color`, `bottom_color`, `pattern` | one garment, colour or pattern ([generate.md](../studio/generate.md), Clothes) |
| `expression` | `relaxed`, `neutral`, `smile`, `laugh`, `serious`, `angry`, `sad`, `surprised`, `tired`: starting weight of the shape keys |
| `hair`, `hair_length`, `hair_color`, `beard` | read here, made in curves by [hair.md](../studio/hair.md) |
| `seed` | another person for the same words; without it, it comes from the request |
| `wear`, `armor` | pieces of [`deform.md`](deform.md) over the clothes, with 40% of the triangles |
| `texture`, `guides` | for the programs that call this: largest side of a texture (default 2048); `true` adds the meshes that mark where brows, lashes and beard start |

How it is made: `human_data.c` finds and reads the files; `human_shape.c` mixes the shapes, the face and the skeleton; `human_cloth.c` chooses, splits and paints
the clothes; `human_mesh.c` triangulates, keeps UV seams, computes normals and reduces; `human_make.c` puts it together. The result has 53 bones named as in
[`rig.md`](rig.md), up to 4 weights per vertex, 15 shape keys of the face, one material per cloth, metres, ground at zero. No hair, eyebrow or lash is a mesh in a
finished file. Without a triangle limit the person is not reduced. There is no animation here.

### Proportions, and nobody equal to anybody

The base mesh has an upper arm about 12% shorter than a real one (0.144 of the height, against 0.162), and in several bodies shorter than the forearm. The
joints are in the right place in that mesh, so it is the mesh that is corrected: `hu_limbs` moves the length shapes of upper arm, forearm, hand, thigh and shin
until each segment, measured from joint centre to joint centre, has the length wanted for the age and sex. The same shapes move skin, joints and clothes together,
so weights stay valid. The reference is de Leva (1996) for adults, cited from memory; for children it is interpolated and approximate.

Thickness is corrected the same way (`hu_girths`). The base mesh gave an average woman an upper arm of 24 cm around, below the 5th percentile of women, and everybody a wrist of 12 to 14 cm.
Each limb is measured on its own skin as a tape does, and the skin moves away from the bone by what is missing; clothes, gloves and armour follow because they rest on it. The upper arm follows
NCHS, Vital and Health Statistics 3(46) (2015-2018): men of 30 to 39 years, 29.2 cm at the 5th percentile and 35.2 at the median; women, 25.1 and 32.0. The average body here has 33.5 and 29.5 cm,
a little below the median, because that population is overweight. Elbow, forearm, wrist, palm, thigh and calf are proportions of the arm, by approximation.

Around that mean each person has a place of their own, drawn from the seed: height, fat, muscle, trunk against legs, arms, hands, shoulders, hips, neck, head and
23 traits of the face (`hu_frame`, `hu_face`). A word moves the draw, it does not fix it: two people asked with the same words still differ. In a game project
a character of role `civil` or `enemy` with `count` above 1 gets up to three bodies, which share sex and clothes and differ in the rest.

`sh tools/bodytest/build.sh <out> && <out>` prints the segments of 17 bodies against their range and three groups of ten people, and fails if one is out of range or
two are too alike. It draws nothing.

### What is approximate

- **Ancestry.** MakeHuman has three sculpted bases: African, East Asian and European. `black`, `east_asian` and `white` are those bases. Every other
  one is a blend of the three with small changes of bone, nose and eyes, drawn between half and one and a half times a mean, and a range of skin tones; it was
  tuned by eye, not measured on people. `indigenous` is mostly the Asian base with some European, wider cheekbones and copper skin: it stands for the
  peoples of the Americas in general, not for one people. A tendency is never a rule: the seed moves 23 traits of every face.
- **Skin.** The pack has one skin per base, sex and three age bands; the tone is changed over it. Boys under 15 use the female skin, which has no beard shadow.
- **Chubby and heavy**: the largest weight of the macro shapes is still slim, so belly, hips, arms and legs are added with the shapes of each part; tuned by eye.
- **Children** come from the 1 and 10 year shapes of MakeHuman; there is no skin made for them.
- **Historical** and **armor** are the sets `peasant` and `plate armor` of [`wardrobe.md`](wardrobe.md): made here, because the pack has no period clothes.
- **Clothes** are the cuts of the pack ([generate.md](../studio/generate.md), Limits).

### Covered skin: metal, armor, suits, glow, torn clothes

- Without `helmet`, a metal arm or leg is not painted skin: the skin is removed and a mechanism is built over the skeleton (frame, pistons, cables,
  joint discs, partial plates, segmented fingers), and `half_face` gets a sunken plate, a lens over the eye, a jaw rod and cables (`src/body/human_mech.c`).
- `metal` also takes `helmet` (the head is smoothed into a closed helmet, no hair). `all, helmet` is a full powered armor.
- `metal_color` and `suit` share one writing: `red; head gold; forearms gold`. Parts: head, torso, arms, forearms, hands, legs, shins, feet, left, right;
  a segment with no part colors everything. Metal gets raised panel seams and a face plate; `suit` is a smooth skin-tight suit.
- `glow`: `eyes`, `chest`, with an optional color (`eyes and chest light blue`).
- `damage`: `torn` or `shredded`. Cloth gets slashes and jagged hems; the shirt and trousers of the outfit become wardrobe pieces so they can tear.
- Anything that grows on the body (horns, tail, wings, halo...) is a wardrobe piece: see [wardrobe.md](wardrobe.md).

### The data: origin, size, licence

katana looks for the data in `KATANA_HUMAN_DATA` (a folder with `core` and `pack`), then in `~/.katana/human`, then where the MPFB extension of Blender keeps
it. If it is nowhere, the first person downloads it once to `~/.katana/human`, saying so; `KATANA_OFFLINE=1` forbids that and the request fails with the
reason. From the first zip only the data folder is extracted, by file type; no program.

| Part | Origin | Size | Used from it |
|---|---|---|---|
| core | the `data` folder of MPFB 2.0.18, `github.com/makehumancommunity/mpfb2` (zip of the tag; `KATANA_HUMAN_CORE_URL` changes it) | the server does not say; the data alone makes a zip of 44 MB, 73 MB unpacked | `3dobjs/base.obj`, `targets/` (1,258 shapes), `rigs/standard/rig.game_engine.json`, `weights.game_engine.json` |
| pack | "MakeHuman system assets", `files.makehumancommunity.org` (`KATANA_HUMAN_PACK_URL` changes it) | 280,737,770 bytes; 279 MB unpacked | `skins/`, `eyes/`, `teeth/`, `clothes/`, `eyebrows/`, `eyelashes/` |

Licences, checked on 2026-12-29:

| Files | What says it |
|---|---|
| pack: all 55 `.mhclo`, 85 `.mhmat` and 62 `.obj` | each file's own header: released as CC0 in September 2020. The pack's list gives CC0 for its 94 assets |
| `base.obj` | its own header: CC0 |
| `weights.game_engine.json` | its field `license`: CC0 |
| the shapes (`.target.gz`), `macro.json`, `rig.game_engine.json` | nothing in the files. `LICENSE.md` of MPFB puts them under CC0 1.0: base mesh, targets, rigs, expressions, textures and "JSON data with mesh information" |
| textures (`.png`) | `LICENSE.md` of MPFB and the page of the pack: CC0 |

The program code of MPFB is GPLv3: none of it is in katana, was copied or is run. Only the data and the facts of its file formats are used. No file of
either package is in this repository. What is made with them is free of conditions.

## Animals and other models

`dog`, `cat`, `horse` and `bird` need `"model"`: a `.glb` with a realistic mesh, skeleton and weights (other formats: `blender__convert`).
With `wear`, `armor`, `feathers` or `simulate` the pieces are added; otherwise the file is imported as it is. The note of
the request ends with the result of the check.

An imported model keeps its own bone names. The check and the clothes module find the function of each bone from `extras.role`, or
from the usual naming schemes. Neither creates a skeleton or skin weights for a mesh that has none.

## Modern armor and gear

With `metal` `all,helmet` (the words "modern armor", "power armor", "armadura moderna"/"tecnologica") the body gets overlapping plates cut from its own
surface, panel seams and a closed helmet (`src/body/human_armor.c`). `metal_color` colors each part. `gear` adds `thrusters`, `flames`, `jetpack`,
`repulsors`, `wrist_blasters`, `shoulder_cannon`, `missile_pods`. Medieval armor is a wardrobe set (`outfit` `armor`) and is not affected. Flying itself
is game logic: there is no flight animation yet.

`body rig` also replaces the hands of a network figure when they are skin colored: the old triangles around the hand are removed and the hands of the donor body are added in the same place and pose, with the skin tone of the character's own face (median of the skin on the front of the head); when the face shows no skin (closed helmet, mask), the color is read from the old hands of the piece.
