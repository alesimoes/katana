# The wardrobe: one tool for any garment

There is one tool that dresses a person, not one per item. A request in words (Portuguese or English) becomes **pieces**; a piece is a line of text; the
line is measured, cut, draped, painted and weighted on the body that is going to wear it. A new kind of garment is a new line, not new code.

```
katana studio wear "tunica medieval de la marrom com capuz" --person "homem de 40 anos forte" -o hero
katana studio wear "coroa" --on hero/hero.glb -o king                     # adds to what the person already wears
katana studio wear "cota de malha" --person "..." --save mail.glb          # keeps the piece
katana studio wear mail.glb --person "mulher baixa de 60 anos" -o other    # the same piece, cut again for another body
katana studio wear helmet.glb --on hero/hero.glb                           # your own rigid mesh (StudioMake, photo to 3D), on the head
katana studio wear list                                                    # pieces, sets, materials
katana body wardrobe "elmo e capa verde"                                   # only shows how the words are read
```

The model calls the same thing as `StudioWear` (`request`, `on`, `person`, `only`, `save`, `out`, `fivem`, `role`, `op`). `--only` replaces the clothes
instead of adding to them; `--fivem` goes on to `studio ship` ([fivem-ped.md](../studio/fivem-ped.md)). `studio person` and `body make` take the same words in the key `clothes`.

## A piece

```
name : words : place : part ; part ; ...
sash : faixa ninja|ninja sash : + layer=6 : shell limb=torso from=-.05 to=.16 gap=.3 mat=silk dye=black
```

| Field | Meaning |
|---|---|
| `words` | expressions that name the piece, separated by a bar; `*` at the end of a word accepts any ending |
| `place` | what it replaces: `t` torso, `b` legs, `f` feet, `h` head, `g` hands, `+` nothing (goes over). `layer=N`: order of dressing, inside to outside. `with=a+b`: what comes along if nobody named that place. `like`: takes cloth and colour of the piece named before it. `set`: the fourth field is a list of pieces |
| parts | a type and `name=value` settings |

Lines in `~/.katana/wear/*.wear` (or the folder in `KATANA_WEAR`) are read together with the built-in ones and win over them. A whole line can also be given as the request.

## Parts

| Type | What it is |
|---|---|
| `cloth` | cut from the surface of the body: torso, sleeves, legs, skirt; loose ones fall in a cloth simulation. In a plate material it is a rigid shell with the same cut |
| `cape`, `hood` | cloth hung from the shoulders; cloth around the head, open at the face, down to the shoulders |
| `shell` | a stiff shape around one `limb`: `torso`, `neck`, `head`, `arm`, `forearm`, `thigh`, `shin`, `foot`, `shoulder`, `elbow`, `knee` |
| `glove`, `shoe` | the hand with an offset; a shoe of the MakeHuman pack (`id=shoes03`, `shoes04`, `shoes05`), dyed |
| `made` | a finished `.glb` (`art=path`) scaled to `head`, `foot`, `hand` or `torso` |

Settings of `cloth` (lengths of ease, neck and trims in cm):

| Setting | Meaning |
|---|---|
| `torso`, `sleeve`, `leg` | 1 = has a torso; sleeve 0 none, 1 elbow, 2 wrist; leg 0 none, 1 knee, 2 ankle |
| `hem` | 0 waist, 1 crotch, 2 knee, 3 ankle, 3.3 floor; below the crotch it is a skirt |
| `ease`, `arm_ease`, `leg_ease`, `cuff`, `gather` | room between body and cloth; `cuff` widens (or, negative, closes) the end of the sleeve |
| `flare`, `folds`, `slit`, `open`, `belted` | width and waves of the skirt; side slits; open at the front; held at the waist |
| `neck`, `depth`, `vneck`, `collar` | half width and depth of the neckline, V shape, height of the collar |
| `buttons`, `lace`, `quilt`, `stitch`, `trim` | details that are painted, in colour and relief; `trim` is a border in the second colour, `dye2` |
| `thick`, `stiff`, `old`, `shine` | thickness in mm; 1 = does not fall; wear and dirt; less rough |

Settings of `shell`: `from`, `to` (along the limb), `arc`, `turn` (degrees), `gap`, `gap2` (cm, at both ends), `dome` (closed cap), `peak`, `brim`, `brim_arc`, `droop`,
`lames` (overlapping bands), `ridge`, `bulge`, `flute`, `rim`, `rivet`, `points`, `point_h`, `taut`. All parts: `mat`, `dye` (a name or `#rrggbb`), `dye2`, `pat`
(`stripes`, `plaid`, `herringbone`, ...), `art` (`cross`, `fleur`, `star`, ..., or the path of a `.png`), `emblem_size`.

## What grows on the body

Pieces `horns`, `ram_horns`, `tusks`, `fangs`, `antennae`, `back_spikes`, `tail`, `dragon_wings`, `angel_wings` and `halo` use the part `grow`
(`src/body/wear_grow.c`): a tapered tube along a curve (`len`, `radius`, `yaw`, `pitch`, `curl`, `twist`, `taper`, `ridge`), or a wing
(`pat=wing` membrane, `pat=feather` feathers). `limb=head|torso|pelvis` with the direction `off_x off_y off_z` says where it starts; `gap` lifts it
off the skin. `dye=skin` takes the skin color. Each is rigid on the bone it starts from: wings and tail have no bones of their own yet.

Cloth, capes and hoods take `torn=1` (torn) or `torn=1.7` (in rags).

## How it is made

`wear_spec.c` reads the words; `wear_surf.c` has the mesh and the measured body; `wear_cloth.c` and `wear_shell.c` make the parts; `wear_paint.c` lays the patterns
on a sheet and paints colour, relief and roughness/metal; `wear_make.c` dresses. The pieces go on from the inside out, and each one is measured against the body plus everything already worn. What is completely covered is removed, and the skin near
an edge is pulled in, so that it does not come through in motion. Weights come from the skin under the cloth; a plate follows one bone, and the domes of the shoulder, elbow and knee follow the two bones of the joint, half way. Under the plates there is mail (`voiders`, mail hose), so an open joint shows mail and not padding. The finished file keeps the lines
in `extras.wear`: that is why a piece can be cut again for another body, and a person made elsewhere cannot be dressed with `--on`.

## What is not good yet

- **Only capes, long skirts and long hair swing.** They have their own bones (`cape_c_e`: 4 columns of 4; `skirt_c_e`: 8 columns of 3, for a hem below the knee; a shorter one follows the thighs), and `StudioLife` writes the
  swing into each movement ([motion.md](../studio/motion.md)). The cloth between two columns is skinned, not simulated: a shoe or a knee can still show through in a fast run or a kick. Sleeves and short skirts follow the body.
  In a game project they also run in real time near the camera, with wind and collision ([motion.md](../studio/motion.md)); in FiveM, with springs, only for a whole person ([fivem-ped.md](../studio/fivem-ped.md)).
  Outside a game project, in a movement that was not made by `StudioLife`, the cape and the skirt hang from the chest and the pelvis and stay still.
- **Plates** still stand off the arm on raised arms, and may cross each other or the surcoat in extreme poses; what shows between them is mail.
- **Tailoring**: no lapels, no pockets, no real opening for a zip; a suit is a plain jacket over a shirt. Buttons, lacing, stitches, embroidery and emblems are painted (colour and relief), not modelled.
- The **poncho** is still a very wide shirt, and small tears may show in a surcoat worn between mail and plates.
- **Shoes** are the three pairs of the MakeHuman pack, dyed; a boot is a shoe with a leather leg. There are no sandals, high heels or bare toes in shoes.
- **Emblems** by word are simple shapes. A lion, an eagle or a brand is not drawn: give a picture in `art=`.
- **What the program does not know** by name needs a line of your own or, for a rigid object, a `.glb` from `StudioMake`. A made `.glb` is scaled to the place by its box and must face forward; soft clothes from a photo are not fitted this way.
- Judged by eye, by the assistant, on sheets of about fifteen outfits, most of them on one man.

A piece for the head can be carried instead of worn: the key `held` of `katana body make` makes it in the size of the person, and [hold.md](../studio/hold.md) puts it under the arm or in the hand.
