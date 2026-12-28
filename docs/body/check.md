# katana body check: is this 3D character right?

For whoever makes characters with scripts (a person, or an AI session driving Blender). It reads the exported model, says what is
wrong with the place and the fix, and draws a sheet to look at. It needs no graphics card and no language model, and only reads the model.

```sh
katana body check hero.glb                       # writes hero_check.png beside the model
katana body check hero.glb --image /tmp/hero.png # or somewhere else; --no-image for none
katana body check rex.glb --as dog               # human, dog, cat, horse, bird; guessed when absent
katana body check hero.blend                     # .blend, .fbx, .obj...: converted through plugins/blender first
katana body check hero.glb --json                # the same findings for a program
```

Exit code: `0` no errors, `1` errors, `2` the file could not be read. Other options: `--body <object>` (which object is the skin),
`--stylized` (a cartoon on purpose: proportions become notes). For `.blend` and others, set `KATANA_BLENDER=/path/to/blender` if it is not on PATH.

```
hero.glb: human, 1.60 m tall, 78 object(s), 112569 triangles, 53 bones (53 recognised), 0 animation(s)
 1 ERROR cloth.poke: the skin comes through "hoodie" at the right clavicle: 40 cm2, up to 1.9 cm [Blender x=-0.187 y=0.021 z=1.317]
     fix: push "hoodie" out by 2.2 cm there (Shrinkwrap, mode Outside Surface, offset 0.003), and delete or mask the skin that is always covered
result: NOT READY, 1 error(s), 0 warning(s), 0 note(s)
```

## How to use it in a session

1. Export the character in its rest pose (T or A), then run the check. Do not call it finished while the last line says `NOT READY`.
2. Fix the **first** error in the script that generates the model, not in the exported file. Order: scale and orientation, skeleton, proportions, mesh, weights, clothes. An early error causes later ones: a model lying down also gives wrong proportions.
3. Positions are in Blender axes (Z up, front = -Y), in metres: use them directly in the script.
4. Export and check again. Then **open the sheet** and look: the check does not judge beauty, faces, materials or textures.
5. `WARN` is worth a look and may be intended. `NOTE` is information.

The sheet: row 1 is front, left side, back, three-quarter; row 2 is the skeleton from the front and the side, the head and the feet;
row 3 is a close-up of up to four problems. Red circles carry the number of the finding. **Magenta is a face seen from behind**: normal inside
a sleeve, wrong anywhere else. The green line is the ground.

## Object and bone names

Names tell the check what each thing is. Name the skin `body`; hair with `hair`, eyes with `eye`, clothes by what they are. An object that joins body,
eyes and clothes is separated by material name. Bones: [`rig.md`](rig.md) (`upper_arm_L`, `forearm_L`, ...). The names of Unreal, Mixamo and Rigify, and
Portuguese ones, are also understood. Objects ending in `_lod1`, `_lod2`... are left out.

## Codes

| Code | Meaning |
|---|---|
| `scale.size`, `scale.withers` | the height is not that of the species (often centimetres instead of metres) |
| `scale.transform` | object scale not applied, or negative (mirrored) |
| `orient.up`, `orient.front`, `orient.centre` | lying down; not facing -Y in Blender; not centred at x = 0 |
| `ground.float`, `ground.sink`, `ground.uneven` | feet above or below the ground, or one foot higher |
| `rig.names`, `rig.missing`, `rig.unknown`, `rig.duplicate` | bone names not understood, absent or repeated |
| `rig.hierarchy`, `rig.sides`, `rig.asymmetry` | wrong parent; left and right swapped; bones of different length |
| `rig.outside`, `rig.bend` | joint outside the flesh; knee, elbow or hock bending the wrong way |
| `prop.size` | part too long or too short for the species |
| `skin.none`, `skin.zero`, `skin.sum`, `skin.joint` | object not bound; vertices without weight; weights that do not add to 1; weight to a bone that does not exist |
| `skin.far`, `skin.side`, `skin.unused`, `skin.rigid`, `skin.tear` | weight to a distant bone or to the other side; bone that moves nothing; body on one bone; seam that opens |
| `mesh.inverted`, `mesh.winding`, `mesh.normals` | faces inside out; neighbours that disagree; stored normals against the face |
| `mesh.nonmanifold`, `mesh.unwelded`, `mesh.duplicate`, `mesh.degenerate`, `mesh.nan`, `mesh.index` | broken topology or data |
| `body.missing`, `body.legs`, `body.loose` | part on one side only; wrong number of legs; piece floating |
| `body.cross`, `body.hole`, `sym.shape` | limb inside another part; open border nothing covers; sides that differ |
| `cloth.poke`, `cloth.flicker` | skin through clothing or armour; two surfaces in the same place |

## Common mistakes when a script makes the body

| Mistake | Instead |
|---|---|
| Limbs placed with fixed numbers | compute every position from the joints: the forearm starts where the upper arm ends |
| Cylinders and spheres only overlapping | join them (boolean union or voxel remesh), then smooth, **then** bind |
| Scale changed on the object and not applied | `transform_apply(rotation=True, scale=True)` before parenting to the armature |
| Armature turned by -90 degrees to "fix" Y up | build with Z up and export with `export_yup=True`; the exporter converts |
| Left and right confused | the character faces -Y, so its own left is **+X**; model one half and mirror at x = 0 |
| Straight knees and elbows | bend them slightly in the natural direction, or IK may choose the other side |
| Automatic weights with the arms against the trunk or the legs together | bind in an A pose; check for vertices without a group afterwards |
| Clothes made as a scaled copy of the body | offset along the normals (3 to 10 mm), copy weights from the body, delete the skin always covered |
| Thick clothes by Solidify with the wrong sign | thickness outwards, recalculate the normals |
| Mirror with negative scale | Mirror modifier with clipping; a negative scale turns faces inside out |
| Boots added after the feet were on the ground | the lowest point is the sole: put the sole at 0 |
| Weapon or bag held "near" the hand | parent it to the hand bone, position relative to that bone |

## Proportions

Lengths are between joints. The reference is the published value; **the accepted range is our choice**, wider than the population, because a rig places joints differently
from a tape measure. Being inside the range does not mean the body looks good.

| Human, share of the height | Reference | Accepted | 1st to 99th percentile of soldiers |
|---|---|---|---|
| head, chin to top | 13.0% (D&C) | 11.2 to 15.5% | |
| upper arm | 19.1% | 13.5 to 21.5% | 17.6 to 20.7% |
| forearm | 15.0% | 12.5 to 17.8% | 13.3 to 16.8% |
| hand | 11.0% | 8.8 to 13.0% | 10.1 to 12.4% |
| thigh | 23.8% | 20.5 to 28.5% | 20.8 to 26.8% |
| shin | 23.6% | 20.5 to 27.5% | 21.5 to 26.0% |
| foot (accepted: with shoe) | 15.3% | 13.0 to 19.5% | 13.8 to 16.7% |
| shoulder width | 23.0% | 16.5 to 27.0% | 20.0 to 26.0% |
| hip joint height | 51.5% | 46.5 to 57.0% | 48.0 to 55.4% |
| shoulder joint height | 82.0% | 76.5 to 86.0% | 79.7 to 84.2% |

The low limit of the upper arm is loose because game rigs put the shoulder joint below the bony point the survey measures from.

| Share of the height at the withers | Dog | Cat | Horse |
|---|---|---|---|
| humerus | 30.5% | 38.7% | 19% |
| radius | 30.4% | 37.5% | 24.5% |
| femur | 32.5% | 41.6% | 23.5% |
| tibia | 33.7% | 43.8% | 32% |
| metatarsus | not checked | not checked | 19.5% |
| body length | 111% | not checked | 102% |
| head length | 36% | not checked | 39% |
| chest depth | 50% | not checked | 46% |

Bird: the leg is 30% femur, 45% tibiotarsus, 25% tarsus, and the ulna is 1.21 times the humerus. That is a **pigeon**: wading birds, ostriches and hummingbirds differ, so take
these lines as a hint. Breeds with short legs (dachshund, corgi) also fall outside the dog range.

Sources:

- **ANSUR**: ANSUR II, US Army survey of 2012, 4082 men and 1986 women. We computed the ratios from the public tables. Upper arm is acromion to radiale; thigh is trochanter to mid-patella; shin is mid-patella to lateral malleolus.
- **D&C**: Drillis and Contini (1966), as reproduced in Winter, *Biomechanics and Motor Control of Human Movement*. Quoted from memory, not checked against the book.
- **TP**: Terceira pony, [PMC4343030](https://pmc.ncbi.nlm.nih.gov/articles/PMC4343030/), table 1. **CR**: riding horses, [PMC4019204](https://pmc.ncbi.nlm.nih.gov/articles/PMC4019204/), table 2. Our reference is a rounded value between the groups.
- **CAT**: 37 domestic cats, [PMC11598937](https://pmc.ncbi.nlm.nih.gov/articles/PMC11598937/): mean bone length over mean shoulder height.
- **HAR**: Harcourt (1974), height from the limb bones of dogs, equations as quoted in a [later book](https://archpress.lib.sfu.ca/index.php/archpress/catalog/download/52/23/1016?inline=1), applied to a dog of 60 cm.
- **FCI**: breed standards: height to length 9:10 and head slightly over a third of the height ([Saint Bernard](https://www.fondation-barry.ch/files/standard-fci_en.pdf)), chest half the height ([Boxer](https://www.thekennelclub.org.uk/breed-standards/working/boxer)).
- **PIG**: Johnston (1990), rock pigeon, [Wilson Bulletin 102](https://sora.unm.edu/sites/default/files/journals/wilson/v102n02/p0213-p0225.pdf), mean of males, read through a search summary.

## What it does not see

- Movement. Only the pose in the file is checked: clothes may still come through when it walks. Export a posed frame to check one.
- Textures, materials, hair quality, expression, likeness.
- Without a skeleton: limb proportions, weights and limbs crossing are not checked.
- Clothing that crosses other clothing, except surfaces in exactly the same place.
- Skin joined to clothing in one object with one material: name the materials, or separate the objects.

## For the studio and for tests

`body_check_file()` in `src/body/check_main.c` runs the same rules on a file and returns the number of errors with the first problem and its fix; `ST_CHECK_BODY` announces it to
[`docs/studio/architecture.md`](../studio/architecture.md). It is not a new tool for the local model.

`katana body check --selftest [folder] [name]` builds simple bodies of the five species, breaks them in 24 ways and confirms that each fault is found and that the good ones pass. With a folder it writes the GLBs.
