# Rig format of `src/body`

What the anatomy part produces and every other body module may rely on. In memory it is `AnBody`
(`src/body/anatomy.h`); on disk it is a GLB with the same data. Common rules (metres, Y up, facing +Z, one GLB per
request, animation names) are in [`docs/studio/architecture.md`](../studio/architecture.md).

## Space and rest pose

- Metres, kilograms, right-handed, **Y up, the character faces +Z, its left side is +X**. The ground is `y = 0`.
- Human rest pose: standing, arms abducted 45 degrees from the trunk, elbows and knees straight, palms facing the thighs.
- Dog, cat, horse: standing square, with the standing joint angles of the species.
- Bird: standing, wings spread to the sides.

## Bones

Names end in `_L` or `_R` when there are two. A parent always has a smaller index than its children. Bone 0 is `root`,
at the ground, with no geometry.

| Species | Trunk and head | Fore limb (each side) | Hind limb (each side) |
|---|---|---|---|
| human | `pelvis`, `spine_1`, `spine_2`, `chest`, `neck_1`, `neck_2`, `head`, `jaw`, `eye_*` | `clavicle`, `upper_arm`, `forearm`, `hand`, `thumb_1..3`, `index_1..3`, `middle_1..3`, `ring_1..3`, `pinky_1..3` | `thigh`, `shin`, `foot`, `toes` |
| dog, cat | `pelvis`, `spine_1`, `spine_2`, `chest`, `neck_1..3`, `head`, `jaw`, `eye_*`, `ear_*`, `tail_1..N` | `scapula`, `humerus`, `radius`, `metacarpus`, `fore_paw` | `femur`, `tibia`, `metatarsus`, `hind_paw` |
| horse | the same | `scapula`, `humerus`, `radius`, `metacarpus`, `fore_pastern`, `fore_hoof` | `femur`, `tibia`, `metatarsus`, `hind_pastern`, `hind_hoof` |
| bird | `pelvis` (rigid trunk), `neck_1..4`, `head`, `jaw`, `eye_*`, `tail_1` | `humerus`, `ulna`, `manus` | `femur`, `tibiotarsus`, `tarsometatarsus`, `toes`, `hallux` |

The spine bones group vertebrae; `extras.body.vertebrae` on the root gives the real count of the species (absent for birds).

**`role`** names the function, equal in all species, so one gait or ragdoll works on any body: `root`, `pelvis`, `spine`,
`chest`, `neck`, `head`, `jaw`, `eye`, `ear`, `tail`, `girdle` (clavicle, scapula), `fore_1` (humerus), `fore_2` (forearm),
`fore_3` (hand, metacarpus, manus), `fore_4`, `fore_5`, `finger`, `hind_1` (femur), `hind_2` (tibia), `hind_3` (foot,
metatarsus, tarsometatarsus), `hind_4`, `hind_5`. A bird has no `spine`, `chest` or `girdle` (its trunk is `pelvis`), and
its `hallux` has the role `finger`.

### Local axes and limits

- The joint is at the head of the bone. **+Y runs along the bone** to its tail. **+X is the flexion axis: a positive
  rotation flexes** (elbow, knee, hip, trunk and neck forward). For ankle, tarsus and carpus see the table in `anatomy_human.c`
  and `anatomy_quad.c`; the limits always carry the sign. `+Z = X x Y`.
- A pose is `R = R_rest * Rz(z) * Rx(x) * Ry(y)`: twist first, then flexion, then sideways.
- `lim[axis][min,max]` is in degrees **from the rest pose**, not from the anatomical zero. A shoulder that abducts 180 degrees
  has 135 left, because the rest pose already uses 45. Left and right have mirrored signs on Y and Z.
- `lim_src` says whether the range was published (0), derived from published numbers (1) or chosen by us (2).

## GLB

- One scene: `root` joint tree, one skinned mesh node. The mesh has up to four primitives (materials `skin`, `eye`,
  `feather`, `horn`). Joint node rotations hold the rest axes, so inverse bind matrices are rotations plus translations.
- Attributes: `POSITION`, `NORMAL`, `TEXCOORD_0`, `COLOR_0`, `JOINTS_0` (unsigned short), `WEIGHTS_0` (float, 4, sum 1),
  and **`_FAT`** (float, metres of subcutaneous fat under the vertex: how much the surface may jiggle or compress).
- `extras` of each joint: `role`, `length_m`, `limits_deg` `[[xmin,xmax],[ymin,ymax],[zmin,zmax]]`, `limits_source`, `mass_kg`, `com`
  (bone frame), `radius_m` (capsule along the bone).
- `extras.collision` of the root: `shape` (`capsule` for humans, `box` for animals), `size` in metres, `mass` in kg.
- `extras.body` of the root: species, breed, age, female, height, mass, fat, muscle, other (the last four in kg), density,
  vertebrae, `muscles` (`name, from, to, p0, p1, volume_cm3, belly_m, source`, points in the frames of their bones) and `landmarks`
  (`name, bone, p, girth_m`, world, rest pose) for clothes and armour.

## Mesh

Closed skin without holes, symmetric in X at rest, with no hair, clothes, teeth or inner mouth. It is a neutral mannequin at
every age: no nipples or genitals are modelled. Eyes are separate closed spheres in their sockets.
