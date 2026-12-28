# Anatomy: how `src/body` makes a person or an animal

One request, one GLB with skeleton, skin weights, muscles, fat, masses and joint limits. The format is in
[`rig.md`](rig.md), the studio contract in [`../studio/architecture.md`](../studio/architecture.md). The code is
`src/body/anatomy_*.c`; `src/body/all.c` is the only entry point, and the core calls only `body_main` (`katana body`): the rest just
announces `ST_MAKER_ANATOMY`; clothes and hair come from [`deform.md`](deform.md). No downloaded model, scan or mesh is used: every surface comes from
measurements and formulas.

## Request

`{"kind":"human","sex":"female","age":30,"build":"athletic"}`. Everything except `kind` has a default.

| Key | Values |
|---|---|
| `kind` | `human`, `man`, `woman`, `child` (8 years), `dog`, `cat`, `horse`, `bird`, `pigeon`, `sparrow`, `crow`, `eagle`, `chicken` |
| `sex` | `male`, `female` |
| `age` | years; people 2 to 90, animals only while growing |
| `height` | metres: stature, or withers (dog, cat, horse), or top of the head (bird) |
| `mass` | kg |
| `build` | `slim`, `average`, `athletic`, `strong`, `heavy`; `mass` and `muscle` win over it |
| `fat` | fraction of the mass, 0.03 to 0.6 |
| `muscle` | factor on the predicted muscle, 0.5 to 2 |
| `breed` | dog: `shepherd`, `labrador`, `greyhound`, `dachshund`, `chihuahua`, `mastiff`, `terrier`; cat: `cat`, `siamese`, `persian`; horse: `horse`, `thoroughbred`, `draft`, `pony`; bird: the names above |
| `skin`, `coat` | `"#rrggbb"`; without `skin` the seed picks one of six tones |

`color` is not used here: the studio sends a default one to every part. With no `height`, the height of the `size` box scales the
finished body, masses included, so a "0.9 m hero" is an adult made smaller and not a child. The other two sides of the box are ignored.

## Steps

1. **Measures.** Adult: 40-odd body measures from stature, mass and sex. Child: an adult reference scaled region by region with a
   table by age. Requested fat and muscle then change the girths.
2. **Skeleton.** Joints from the measures, local axes and limits (`rig.md`).
3. **Flesh as an implicit field.** Limbs and trunk are tubes with measured cross-sections, muscles are spindles with a given
   volume, the face and extremities are ellipsoids and capsules, all blended smoothly. The sections are adjusted until the volume gives
   the requested mass at the body density.
4. **Mesh.** Surface nets on the field, finer in the head, hands and feet; the regions are sewn together, edges shared by two touching
   surfaces (between toes) are opened, and the result is simplified to the triangle
   budget by edge collapse, and projected back on the field. One half is made and mirrored.
5. **Skin weights** by heat balance (Baran and Popovic, 2007): a bone warms only the vertices it reaches through the flesh.
6. **Masses.** Each bone gets the volume of the flesh it owns; the sum is the mass of the body.

## Where the numbers come from

`limits_source` and `source` in the file repeat this mark: 0 published, 1 derived from published numbers, 2 chosen by us.

| Mark in the code | Source | Used for |
|---|---|---|
| ANSUR | Gordon et al. 2014, NATICK/TR-15/007, 4082 men and 1986 women, public data; the regression is ours | adult measures |
| CPSC | Snyder et al. 1977, UM-HSRI-77-17, ages 2 to 19 | child proportions |
| CDC | growth charts of 2000, median | stature and mass by age |
| LEVA | de Leva 1996, J Biomech 29:1223 | offsets of the joint centres; its segment masses only as a comparison in the test, because ours come from volume |
| ROM | CDC joint range of motion study (Soucie et al. 2011) | hip, knee, ankle, shoulder and elbow limits |
| DEUR | Deurenberg et al. 1991, Br J Nutr 65:105 | expected fat from body mass index |
| LEE | Lee et al. 2000, Am J Clin Nutr 72:796 | expected muscle mass |
| SIRI | Siri 1961 | density from fat |
| HOLZ | Holzbaur et al. 2007, J Biomech 40:742 | upper limb muscle volumes |
| HAND | Handsfield et al. 2014, through table 2 of PMC7707470 | lower limb muscle volumes |
| SAT | PMC11869708, ultrasound | fat thickness: abdomen, thigh, chest or triceps, hip |
| DOGSEG | PMC6195294, German Shepherd segments | body density of quadrupeds (range checked, 1000 used) |
| DOGROM | PMC13192051, Anatolian Shepherd | dog standing angles and limits (derived) |
| CATB, cat angles | PMC11598937, PMC3293090 | cat limb bones, withers, joint angles |
| HORSE | PMC4019204 | horse limb bones, angles, withers |
| PIGEON | Johnston 1990, Wilson Bull 102:213 | pigeon bones |
| BIRDREG | PMC3843728, PMC3036594 | long bones of sparrow, crow and eagle from mass (derived) |
| breed standards | FCI 122 and 166 | withers of labrador and shepherd, mass of shepherd |
| vertebrae | dog: Auburn canine osteology; horse and cat: PMC11148713 | `extras.body.vertebrae`; one source found gives other lumbar counts for the cat |

**Chosen by us, no source:** depth positions of joints and details of the face, hands, paws and hooves; all other breeds; the
chicken; growth curves of animals; fat and muscle fractions of animals and birds and their split between muscles; neck, spine, tail, ear, wing and bird
leg limits; colours; the words of `build`; density of a feathered bird (650 kg/m3 of outer volume).

## Checks

```
tools/bodytest/build.sh && tools/bodytest/bodytest <folder>   # invariants, refusals, GLB files left in the folder
python3 tools/bodytest/glb.py <folder>/*.glb                  # reads the files without any of the C code (numpy)
tools/bodytest/bodytest view dog shepherd /path/prefix         # pictures: body, head, weights
```

The first covers bone order, axes, limits, left and right, masses, composition, closed skin, normals, weights, triangle budget, volume against mass, girths of
the adult against the regression, and that the same request writes the same bytes.

## Known limits

- A neutral mannequin: no hair, clothes, nipples, genitals, teeth, tongue or nails as separate parts. Fur and body feathers are only colour; wings
  and tail have real feather blades.
- No animation and no corrective shapes: elbows and knees bent far lose volume. That is the work of `deform_*` and `motion_*`.
- Visible roughness: a crease around the human hips and a ring at the knees; child and woman faces look gaunt; the horse has no
  mane and its tail is a plain tube; cat and dog eyes bulge.
- Segment masses follow our own cuts: the human trunk comes out heavier and the thigh lighter than the published fractions.
- Birds are only made standing with open wings; folding them is a pose.
- Old age changes composition and joint limits, not the skin or posture. Faces are one neutral type, without ethnic or individual variation beyond skin
  tone.
- Colour is per vertex, so its detail follows the triangles. There is no texture image; UVs are ready for one.
