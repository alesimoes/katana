# Clothes, armour, feathers and soft tissue

`src/body/deform_*.c` takes a GLB with a skeleton ([`rig.md`](rig.md)) and writes the same body dressed. What it does not understand in the file
leaves as it came. The result of every simulation is ordinary glTF data: pieces follow the skeleton by weights, and simulated animations are
morph targets on top, so any viewer shows the same thing. No graphics card, no model, no other library.

It is used in two ways, both through the studio contract ([`architecture.md`](../studio/architecture.md), section 4):

- a body whose description has one of the keys below: `body_make` in `src/body/make.c` makes the person with 60% of the triangles and this part
  adds to the same file with the rest (the person already has clothes, so here `wear` and `armor` go over them);
- the kinds `dressed` (over your own `"model"`) and `cloth` (a loose piece).

## Keys

| Key | Values |
|---|---|
| `wear` | list of `shirt tshirt tank jacket vest pants shorts skirt robe cape boots gloves`; or objects `{"type":"shirt","fabric":"linen","color":"#335577","length":1,"loose":0.02,"flare":0.3}` |
| `fabric` | `cotton linen silk wool denim velvet leather canvas` |
| `armor` | `"plate"` for all, or a list of `cuirass fauld helmet pauldron rerebrace couter vambrace gauntlet cuisse poleyn greave sabaton`; with `armor_color`, `armor_rough` |
| `feathers` | `true`, or `{"length":0.04,"color":"#806040","iridescent":true}` |
| `simulate` | `true` (the animation `walk`) or a list of animation names of the file; `fps` 4 to 30; at most 160 frames in all |
| `skin` | only for `dressed`: `#rrggbb`, or `{"melanin":0.45,"blood":0.004}` |
| `cell` | size of the cloth grid in metres (0.03) |
| `shape`, `wind` | only for `cloth`: `tablecloth round_table sheet curtain flag`; wind in m/s for the flag |

A request that cannot be met returns the key that is wrong and a value that works. Limits per request: 3000 MB (`KATANA_BODY_MB`) and 900 s of CPU.

## Methods

| Part | Method | Published source |
|---|---|---|
| skinning | linear and dual quaternion | Magnenat-Thalmann et al. 1988; Kavan et al. 2008 |
| muscle | spindle of constant volume between origin and insertion | Scheepers et al. 1997; Wilhelms and Van Gelder 1997 |
| fat | elastic layer, exact damped oscillator, thickness from `_FAT` | derived here; the shear modulus (1000 Pa) is chosen |
| cloth | XPBD with small steps, dihedral bending, long range attachments, Coulomb friction | Macklin et al. 2016, 2019, 2014; Van Gelder 1998; Bridson et al. 2003; Grinspun et al. 2003; Kim et al. 2012 |
| contact | BVH, signed distance with angle weighted pseudonormal | Ericson 2005; Baerentzen and Aanaes 2005 |
| armour | rigid plates moved by shape matching in each pose; what would still cut the skin is trimmed | Müller et al. 2005 |
| colours | skin from melanin and blood absorption | Jacques 2013; Jensen et al. 2001; d'Eon et al. 2011; Chiang et al. 2016 |

Fabric stiffness follows the order of magnitude of the Peirce and Kawabata tests; the individual values are chosen.

## Checks

```
sh tools/deformtest/build.sh && tools/deformtest/deformtest     # cases with a known answer
tools/deformtest/deformtest make '{"kind":"dressed","body":"human","wear":["shirt","pants"]}' out.glb [triangles]
```

The first compares with formulas: gradient of the fold angle, distance to a sphere, radius of a twisted tube, muscle volume, frequency of the fat layer, a
hanging strip in the Peirce test, cloth on a ramp, cloth over a sphere without crossing it. The second dresses a simple doll that exists only in this test, or a `"model"`, and prints how many triangles cross the skin and
how many cross other cloth.

## Known limits

- **Cloth still crosses itself** in dressed bodies: the note says how many triangles (`self`). They are mostly layers over each other; crossings with the skin are zero in the requests
  tried.
- People made by `katana body make` have no animation of their own, so `simulate` needs a file that has one.
- The generated garments look simpler than the ready clothes of [`models.md`](models.md): prefer `outfit` or the [wardrobe](wardrobe.md) for a person, and keep `wear` for bodies that are not of this katana.
- No seams, buttons, collars, pockets or zips: a garment is the shape of the body at a distance, cut and dropped.
- Body feathers are cards with a direction, not simulated.
- Hair and fur are refused: they are strands, made elsewhere (`docs/studio/hair.md`), never a mesh.
- Armour was tried on a standing adult; children and extreme builds were not.
