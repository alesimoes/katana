# Rig format of `src/body`

The bone names, roles and data that the body modules understand. People made by `katana body make` ([`models.md`](models.md)) use these names;
an imported model may use its own, as long as the check recognises them. Common rules (metres, Y up, facing +Z, one GLB per
request, animation names) are in [`docs/studio/architecture.md`](../studio/architecture.md).

## Space and rest pose

- Metres, kilograms, right-handed, **Y up, the character faces +Z, its left side is +X**. The ground is `y = 0`.
- Rest pose: standing; a person has the arms away from the trunk, a bird has the wings spread.

## Bones

Names end in `_L` or `_R` when there are two. A parent always has a smaller index than its children. Bone 0 is `root`,
at the ground, with no geometry.

| Species | Trunk and head | Fore limb (each side) | Hind limb (each side) |
|---|---|---|---|
| human | `pelvis`, `spine_1`, `spine_2`, `chest`, `neck_1`, `neck_2`, `head`, `jaw`, `eye_*` | `clavicle`, `upper_arm`, `forearm`, `hand`, `thumb_1..3`, `index_1..3`, `middle_1..3`, `ring_1..3`, `pinky_1..3` | `thigh`, `shin`, `foot`, `toes` |
| dog, cat | `pelvis`, `spine_1`, `spine_2`, `chest`, `neck_1..3`, `head`, `jaw`, `eye_*`, `ear_*`, `tail_1..N` | `scapula`, `humerus`, `radius`, `metacarpus`, `fore_paw` | `femur`, `tibia`, `metatarsus`, `hind_paw` |
| horse | the same | `scapula`, `humerus`, `radius`, `metacarpus`, `fore_pastern`, `fore_hoof` | `femur`, `tibia`, `metatarsus`, `hind_pastern`, `hind_hoof` |
| bird | `pelvis` (rigid trunk), `neck_1..4`, `head`, `jaw`, `eye_*`, `tail_1` | `humerus`, `ulna`, `manus` | `femur`, `tibiotarsus`, `tarsometatarsus`, `toes`, `hallux` |

A person with movements also has helper bones whose names contain `twist`; they are added with the movements, not by the body ([motion.md](../studio/motion.md), How it is made).

A model may lack some of them: people made here have no `neck_2`, `jaw` or `eye_*`.

**`role`** names the function, equal in all species, so one gait or ragdoll works on any body: `root`, `pelvis`, `spine`,
`chest`, `neck`, `head`, `jaw`, `eye`, `ear`, `tail`, `girdle` (clavicle, scapula), `fore_1` (humerus), `fore_2` (forearm),
`fore_3` (hand, metacarpus, manus), `fore_4`, `fore_5`, `finger`, `hind_1` (femur), `hind_2` (tibia), `hind_3` (foot,
metatarsus, tarsometatarsus), `hind_4`, `hind_5`. A bird has no `spine`, `chest` or `girdle` (its trunk is `pelvis`), and
its `hallux` has the role `finger`.

## Optional data

Read when present; without it the clothes module uses small tables of its own.

- `_FAT`, vertex attribute: metres of fat under the vertex, how much the surface may jiggle.
- `extras.body.muscles` of the root: `name, from, to, p0, p1, volume_cm3, belly_m`, points in the frames of their bones.
- `extras.role` of each joint, as above. It wins over the name.
- `extras.collision` of the root: `shape`, `size` in metres, `mass` in kg.
