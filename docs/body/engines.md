# Collision, movement and surface: how engines do it, and what katana has

**State on 2026-12-28.** Code: `src/body/motion_*.c` (the library) and `src/studio/motion/` (its use on your models), the module `studio_motion`
with the tool `StudioMotion`. Tests: `sh tools/motiontest/build.sh`. Section 7 says how to use it; section 9 lists the limits.

Each section answers three questions: how Unreal treats the subject, how Godot treats it, and what our code does.
Everything here comes from papers, books and the public documentation of the engines. No engine source was read or copied.
Marks: **[doc]** read in the official documentation on this date; **[bin]** read from the class reference printed by the
Godot 4.7.2 program itself; **[mem]** general knowledge of the author, not checked against a source: check before
relying on it. The papers of section 8 are cited from memory; their coefficients were not checked against the originals.

## 1. Units and axes

| | Length | Up | Forward of a character | Hand |
|---|---|---|---|---|
| katana, glTF | metre | +Y | +Z | right |
| Godot | metre | +Y | -Z for nodes; imported glTF models face +Z [mem] | right |
| Unreal | centimetre | +Z | +X [mem] | left |

A value in metres is multiplied by 100 for Unreal. Godot: turn the model 180 degrees under the character node, or use the
model-front option of `look_at` [mem].

## 2. Collision

**Two phases.** Testing all pairs costs n squared, so every engine first discards pairs whose boxes do not touch (broad
phase), then computes exact contact for the rest (narrow phase).

| Part | What it does | Our function |
|---|---|---|
| Sweep and prune | sorts boxes on one axis; good when most things move | `mo_sap` |
| Dynamic box tree | boxes with slack in a balanced tree; a still object costs nothing, and rays use the same tree | `mo_tree_*` |
| GJK | distance and closest points of two convex shapes | `mo_gjk`, `mo_collide` |
| EPA | depth and direction once they overlap | `mo_epa` |
| SAT with clipping | box against box with up to 4 contact points: what makes a stack stand | `mo_sat_box` |
| Conservative advancement | the moment of first touch along a movement, with or without rotation | `mo_sweep`, `mo_toi` |

One convention everywhere: the normal points from B to A, and a negative distance is penetration. A sphere is a point with
a radius and a capsule a segment with a radius, so both are exact.

**Unreal.** Each mesh has *simple* collision (boxes, spheres, capsules, convex hulls) and *complex* collision (its
triangles). Collision Complexity chooses which one answers each query. With "Use Complex Collision As Simple" the object
cannot be simulated, only hit [doc]. A body can block, overlap or ignore each channel [mem]. "Use CCD" is a flag per body;
Epic advises it only for fast objects that need precision, and the project can disable it [doc].

**Godot.** Shapes are child nodes (`CollisionShape3D`). A concave (triangle) shape is for static bodies [mem]. Layers say
where a body is, masks say what it looks for [mem]. `RigidBody3D.continuous_cd` is off by default [bin]. Two 3D engines
exist, Godot Physics and Jolt; `physics/3d/physics_engine` is `DEFAULT` [bin], so write the choice in the project instead of
relying on it.

**Rules that hold in all three**

- Give a detailed model a box, capsule or hull. In our GLB this is `extras.collision`.
- A bullet at 300 m/s moves 5 m per frame. Sweep it or cast a ray; a test per frame does not see a 2 cm wall. The test
  `t_sweep` shows both cases.
- A floor made of triangles can give a false bump at an inner edge. Engines filter these edges; ours does not (section 9).

## 3. Character controller

A character is not a rigid body. It is an upright capsule moved by sweeps.

| Subject | Unreal, `CharacterMovementComponent` | Godot, `CharacterBody3D` | Ours, `MoChar` |
|---|---|---|---|
| Move | modes: walking, falling, swimming, flying, custom [doc] | `move_and_slide()` with your own velocity [doc] | `mo_char_move`: on the ground or falling |
| Slope limit | `WalkableFloorAngle`, degrees [doc] | `floor_max_angle` 0.785 rad (45 degrees) [bin] | `slope`, 45 degrees |
| Step | `MaxStepHeight` [doc], 45 cm by default [mem] | **none**: no property for it [doc]; use a sweep up, forward and down, or ramps as collision over stairs | `step`, 0.35 m |
| Stay on the floor going down | floor search each step [mem] | `floor_snap_length` 0.1 m [bin] | sweeps down by the step height |
| Speed on slopes | `bMaintainHorizontalGroundVelocity` [doc] | `floor_constant_speed` false [bin] | horizontal speed kept |
| Standing on a slope | stays [mem] | `floor_stop_on_slope` true [bin] | stays while friction holds, then slides |
| Slides per move | `MaxSimulationIterations` limits the substeps [doc] | `max_slides` 6 [bin] | 6 |
| Edge of a ledge | `PerchRadiusThreshold`, `PerchAdditionalHeight` [doc] | none | rolls over the edge |
| Gap to surfaces | small floating distance [mem] | `safe_margin` 0.001 m [bin] | 2 mm on the floor |
| Friction | `GroundFriction`, `BrakingDecelerationWalking`: control feel, not Coulomb friction [doc] | none: you change the velocity | acceleration limited by the friction of floor and sole |

**How ours works.** Walking: move in the plane of the floor; on contact, try a step (up, forward, down), else slide along
the wall. Two walls leave only the edge between them. The rounded base touches the corner of a step with a tilted normal,
so a short ray just inside the corner decides whether the top can be walked on. Falling follows the exact parabola.

**Useful numbers.** Jump speed for a height h: `v = sqrt(2 g h)`. Real gravity feels floaty in many games: raise gravity
and compute v again, instead of raising both by trial.

## 4. Surface

A material has static friction, kinetic friction, restitution (0 no bounce, 1 full) and a type for footsteps and marks.
Real friction belongs to a *pair* of surfaces. Engines store one number per material and combine two.

- **Unreal**, Physical Material: friction, restitution, density in g/cm3, and a Surface Type. Average is the default way to
  combine; Min, Multiply and Max exist [doc]. If two materials ask for different ways, the stronger wins:
  Max, Multiply, Min, Average [doc].
- **Godot**, `PhysicsMaterial`: friction 1.0, bounce 0.0 [bin]. The *lowest* friction wins, unless one is `rough`, which
  then decides; with both rough, the highest wins. Bounces are added, and `absorbent` subtracts [doc]. It has no surface
  type: use a group or metadata on the node.

The same two numbers therefore behave differently: 0.2 against 0.8 gives 0.5 in Unreal and 0.2 in Godot.

`g_mo_surf` has 19 materials, from concrete to ice, with a footstep type. They are **design values** of the usual order of
magnitude for the average rule, not measurements. Three checks that need no simulation:

| Question | Formula | Function |
|---|---|---|
| Does it slide on a ramp? | only if tan(angle) > static friction | `mo_slope_accel` |
| How fast? | g (sin a - k cos a) | `mo_slope_accel` |
| Where does it stop? | v^2 / (2 k g) | `mo_stop_distance` |

`mo_sim_*` is a small rigid body solver (sequential impulses, Coulomb cone, substeps) that reproduces these results.

## 5. Feet on the ground

The animation is made for flat ground. At run time the feet are adapted:

1. cast a ray (or sphere) down over each foot;
2. lower the pelvis to the lowest foot, or a leg will be too short;
3. solve each leg with two-bone inverse kinematics: hip, knee, ankle, with a direction for the knee;
4. turn the foot to the ground normal, with a limit.

- **Unreal**: Control Rig, with a trace per foot, pelvis offset and Basic IK per leg, or Full Body IK with the pelvis as root;
  the hip is the root and the foot the goal in IK Rig [doc].
- **Godot**: `TwoBoneIK3D`, `FABRIK3D`, `CCDIK3D` and others derive from `SkeletonModifier3D` and run after the animation;
  the iterative ones use 4 iterations and stop at 1 mm by default [bin]. Rays come from `RayCast3D`.
- **Ours**: `mo_foot_ik` does the four steps on any pose; `mo_ik2` is exact, `mo_fabrik` handles longer chains.

Animals have one segment more. We give the metatarsus the angle of the gait and solve the two bones above it.

## 6. Gaits

A gait is *when* each foot lands. Phase 0 to 1 of one stride; duty is the share of the stride a foot stays down.

| Animal | Gait | Left hind | Right hind | Left fore | Right fore | Duty |
|---|---|---|---|---|---|---|
| quadrupeds | walk, 4 beats | 0 | .50 | .25 | .75 | .64 |
| | trot, diagonal pairs | 0 | .50 | .50 | 0 | .42 |
| | pace, side pairs | 0 | .50 | .02 | .52 | .44 |
| | canter, 3 beats | 0 | .28 | .32 | .60 | .36 |
| horse | gallop, transverse | 0 | .13 | .42 | .56 | .25 |
| dog, cat | gallop, rotary | 0 | .11 | .56 | .45 | .24 |

Human and bird: walk 0 and .5 with duty .62; run 0 and .5 with duty .34, so both feet leave the ground; hop with both together.

- **Size** comes from the Froude number, `Fr = v^2 / (g h)`, with h the hip height. Animals of different size move alike at
  equal Fr. Stride length is `a Fr^b h`. So a cat does not look like a small horse in slow motion.
- **Bounce** comes from the forces of the feet: their sum over a stride is the weight, and integrating it twice gives the
  height of the body. In a flight phase the body falls with g.
- **Planted feet do not slide.** The body crouches just enough for every leg to reach.
- **Bird**: the head stays still in the world for 70% of each step, then moves forward.
- **Flight**: beats per second from mass, span and wing area; speed from lift equal to weight; amplitude from Strouhal
  number 0.25. The reference bird (0.35 kg, 0.65 m span) gets 7.4 beats/s and 13.3 m/s.

**Avoid sliding feet in the engine.** Play the clip at `character speed / extras.speed`. Change from walk to trot or run by
speed, and blend two gaits at the same phase, not the same time.

- Unreal: a Blend Space over speed, with sync groups or markers; root motion only if the clip moves the root, and ours do not [mem].
- Godot: `AnimationTree` with a blend space and `TimeScale` [mem].

## 7. In the studio

People have a set of their own, with fights and weapons: [motion.md](../studio/motion.md). This section is for animals, and for the simple clips.

### Animations on your model

`StudioMotion(op="animate")`, or:

```
katana studio part motion horse_moves.glb '{"model":"art/horse.glb","clips":["idle","walk","gallop"]}'
```

- `model` is a realistic `.glb` (or glTF, FBX) that **already has a skeleton** and stands on its feet, Y up, looking to +Z. Every triangle, texture and other animation is kept; a clip with the same name is replaced.
- The skeleton is read by its shape: the chains of bones that reach the ground are the legs, what joins them is the hip and the chest, and the names only help. A person is recognised by
  the usual bone names. Each leg needs four bones; a bird needs three in each wing. What is missing is named in the error.
- The rotation written is the difference from the rest pose, so the axes of the bones do not matter. Bones with no part in the movement (fingers, jaw, ears) follow their parents.
- `like` (`human`, `dog`, `cat`, `horse`, `bird`) chooses whose movement; by default two or four legs and the height of the hip decide. `walk_speed` and `run_speed` in m/s; the natural speed comes from the leg length.
- Without `clips`: `idle`, `walk`, `run`, `jump`, `fall`, `hit`, `die`, `attack`. Also `trot`, `pace`, `canter`, `gallop` (quadrupeds), `hop` (human, bird), `fly`, `glide` (bird).
- The written file is read again and its skin is posed: planted feet that slide, skin that enters the floor or stretches are named in the answer.
- `extras.motion` of the root has the speed of each clip. When a creature moves faster than its clip, change the playback rate by the ratio of speeds.

### Walking through a scene

`StudioMotion(op="walk")`, or `katana studio walk city.glb --to 12,0,-4 --map map.png`. The capsule of section 4 starts at `--from` (or at the `spawn` of the scene) and is pushed to the eight
neighbours of every place it reaches, with walls, steps, slopes and the friction of each surface. The answer has the area reached, the surfaces, the edges with a fall, and for each `--to` the length
of the way or the nearest place reached; one that is not reached makes the exit code 1. Scenes of [`StudioWorld`](../studio/world.md) use their exact collision shapes, with doors open; any other model uses its triangles (up to 3 million).

### Test bodies

Kinds `human_rig`, `dog_rig`, `cat_rig`, `horse_rig`, `bird_rig`: a jointed mannequin of rounded limbs with the same clips. They are test data, not offered in the catalog.

**Import.** Godot reads the GLB as it is, but **resamples animations at 30 frames per second by default**. A cat gallop lasts
0.24 s and a pigeon wing beat 0.13 s, so they keep only 4 to 8 frames: the planted foot was up to 13% off in speed in our check.
Raise the animation FPS in the import options to 120, or pass it to `GLTFDocument.generate_scene(state, 120)`. Unreal imports glTF through Interchange, with skeletal meshes and animations;
"Import Into Level" does not support them [doc]. A tutorial on Epic's site still calls FBX the most reliable way for skeletal
meshes [doc]. Unreal expects collision made in its editor or by name; `extras` is ours and has to be read by a script.

## 8. Sources

Gilbert, Johnson and Keerthi 1988 (GJK); van den Bergen 2001 (EPA); Gottschalk 1996 (SAT for boxes); Baraff 1992 (sweep and
prune); Goldsmith and Salmon 1987 (tree cost); Mirtich 1996 (conservative advancement); Moller and Trumbore 1997 (ray and
triangle); Catto 2006 (sequential impulses); Ericson, *Real-Time Collision Detection*; Aristidou and Lasenby 2011 (FABRIK);
Hildebrand 1965 (gait phases); Alexander 1980 and Alexander and Jayes 1983 (forces, dynamic similarity); Pennycuick 1996 (wing
beat); Taylor, Nudds and Thomas 2003 (Strouhal number); Winter, *Biomechanics and Motor Control of Human Movement* (body
segments).

Documentation read: Unreal
[CharacterMovementComponent](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/CharacterMovementComponent),
[Physical Materials](https://dev.epicgames.com/documentation/en-us/unreal-engine/physical-materials-reference-for-unreal-engine),
[simple and complex collision](https://dev.epicgames.com/documentation/en-us/unreal-engine/simple-versus-complex-collision-in-unreal-engine);
through search summaries only:
[combine modes](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Chaos/FChaosPhysicsMaterial/ECombineMode?lang=en-US),
[Physics Bodies](https://dev.epicgames.com/documentation/en-us/unreal-engine/physics-bodies-reference-for-unreal-engine),
[IK Rig solvers](https://dev.epicgames.com/documentation/unreal-engine/ik-rig-solvers-in-unreal-engine),
[Interchange](https://dev.epicgames.com/documentation/unreal-engine/interchange-import-reference-in-unreal-engine). Godot
[CharacterBody3D](https://docs.godotengine.org/en/stable/classes/class_characterbody3d.html),
[PhysicsMaterial](https://docs.godotengine.org/en/stable/classes/class_physicsmaterial.html).

## 9. What was checked, and the limits

**Checked** by `tools/motiontest` (about 147,600 comparisons): distances against closed formulas; box overlap by two
independent methods; pairs against brute force; ramps, stopping distance, bounce, a stack, momentum; slope and step limits;
jump height; no penetration in random scenes, up to 60 m/s; planted feet, closed loops, bone lengths and free fall in every
gait at three sizes; the same request giving the same bytes. `tools/motiontest/godot_check.gd` loads the GLB in the real Godot
and checks that planted feet move back at the declared speed.

**Limits**

- **The collision, controller, friction and foot code is a C library inside katana.** The studio's player runs JavaScript and
  does not use it yet. What reaches a game is the animations; the walk is a check made before.
- Unreal was not available: nothing here was tried in it.
- Animal proportions, joint angles, clearances and the keyed clips (`idle`, `jump`, `fall`, `hit`, `die`, `attack`) were drawn
  by eye, not measured from animals or motion capture. A foot can be exact and the movement still look stiff.
- The published joint limits of the rig are not enforced on the poses.
- No turning, starting, stopping or transition clips. Gaits are straight and at constant speed.
- `mo_foot_ik` treats each frame alone: on stairs a foot in the air follows the step height with a jump. Smooth it over time.
- Folded wings look like boards: three rigid parts per wing, no feathers. The body is a jointed mannequin, not a finished model.
- No filter for inner edges of triangle floors, no moving platforms, no crouching, no swimming.
- The solver has no joints, sleeping or warm starting, and only box against box has several contact points. It is for checking
  and small scenes, not for ragdolls.
- The walk does not know water: it goes along a river bed. The fenced pasture of the `farm` has no gate, so the walk shows it as not reached.
- Skeletons whose root is in the chest, or legs with fewer than four bones, are refused. No clip is made for insects, snakes or fish.
- The walk tests an upright person at walking speed: no jump, no crouch, no ladder. It moves on a grid of 0.36 m or more, so a passage that only opens at an odd angle can be missed.
