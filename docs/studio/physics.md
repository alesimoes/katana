# Studio physics (`src/studio/phys/`)

**State on 2026-12-27: built, tested alone against closed formulas; no game made by the model uses it yet.** Contracts: [architecture](architecture.md). Not to be confused with `src/compute/phys_*` ([physics](../physics.md)), which is scientific physics.

The module does two things:

1. It is the **maker `phys`** of the studio: from a short description it simulates a break, a fall, a splash, and writes a GLB with the animation baked in.
2. It is a **C library** (prefix `gp_`) with the solver behind those parts, for other modules.

Units are those of the studio: metres, kilograms, seconds, radians, Y up, right-handed, characters face +Z.

## 1. What the model can ask for

`"look": {"kind": "shatter", "material": "glass", "pieces": 20}`. Everything has a default; `{"kind": "shatter"}` is enough.

| kind | Keys (default) | Result | Animation |
|---|---|---|---|
| `shatter` | `shape` box, cylinder, cone (box); `material` (stone); `pieces` 2 to 80 (14); `force` in m/s (2); `hit` from -1 to 1 on each axis ([0, 0.2, 1]) | whole object at time 0, then it breaks and the pieces fall | `die` |
| `collapse` | `rows` (6), `columns` (4), `material` (brick), `force`: speed of the ball in m/s (6) | a wall of blocks hit by a ball that is not drawn | `die` |
| `ragdoll` | `body` man, woman, dog, horse, cat (man); `mass`; `push` in m/s ([0, 0, -1.2]); `stiffness` 0 to 5 (0.15) | a jointed body that falls, one node per bone | `die` |
| `car` | `mass` (1300), `speed` (12), `bumps` in metres (0.012) | body and four wheels, in place, rocking on its springs | `run`, loops |
| `splash` | `drops` (160) | a ball of water falls into a pool | `hit` |
| `smoke` | `puffs` (24), `heat` in degrees above the air (40), `wind` in m/s (0) | a column of smoke | `idle`, loops |
| `burst` | `count` (60), `speed`, `gravity` (1), `drag` (0.8), `spread` in degrees (70) | sparks | `hit` |

All take `color`, `seconds` (2; 3 for smoke; `car` is always 1) and the size of the request. Materials: `glass`, `stone`, `concrete`, `brick`, `wood`, `ice`, `clay`. They set density, colour, and how the solid is cut: glass and ice in fine pieces near the hit, wood in splinters along the grain, brick in courses.

A bad value is refused with the key and a value that works. A part over the triangle limit is refused with the number of pieces that fits. The same request and seed write the same bytes.

## 2. How it works

| File | What it holds |
|---|---|
| `base.c` | vectors, quaternions, 3x3 matrices, sine, exponential and arctangent of our own, random numbers |
| `hull.c` | convex polyhedra: cut by a plane, volume, centre and inertia, wrapping of a cloud of points |
| `collide.c` | shapes and contacts, rays, triangle ground |
| `world.c` | bodies, joints, solver, sleep, events |
| `wind.c` | air: profile, gusts, turbulence, zones, drag, blast |
| `fracture.c` | Voronoi pieces, bonds, stress, splitting into bodies |
| `ragdoll.c` | jointed bodies from a table of bones |
| `vehicle.c` | car |
| `particle.c` | particles |
| `fluid.c` | smoke and water on a grid, shallow water, buoyancy |
| `make.c` | the maker and the GLB writer |

**Solver.** Contacts are found once per step; the step is then split into short substeps (4, or 8 with a ragdoll). Each substep applies the impulses of the previous one, solves joints and contacts as damped springs, moves, and solves again without the spring, so that pushing bodies apart does not add energy. Friction follows the Coulomb cone; there is rolling resistance, restitution, and sleep by island. Fast bodies do not pass through thin walls, because contacts are created ahead by the distance travelled in the step. Free rotation keeps angular momentum exactly.

**Shapes.** Sphere, capsule, convex hull (box, prism, cone, wrapped points), infinite plane, height grid, triangle mesh. A body can have many shapes. On triangle ground, only the front face pushes and coplanar triangles make a single contact, so a box or a ball does not trip on the edges between them.

**Joints.** Ball, hinge, fixed, slider, rope (minimum and maximum length), cone with twist. Limits, motors, springs to a target pose, and a breaking force or torque.

**Destruction.** A convex solid is cut into Voronoi cells that fill it exactly; neighbours are bonded by the area they share. The load (weight, contacts) is routed through the bonds as in a network of springs. A bond over the strength of the material breaks and the calculation repeats, so one break can cause the next. Loose groups become bodies and keep the velocity they had at that place. `gp_fract_strike` breaks by distance instead, for a game blow.

**Car.** Each wheel is a ray with a spring, two damping rates and an anti-roll bar. The tyre is a magic-formula curve on combined slip with a relaxation length, which is also what holds a parked car on a slope. Engine curve, six gears, differential, brakes, handbrake, Ackermann steering, air drag.

**Fluids.** One staggered grid and one pressure solver serve both. Smoke carries density and heat with second-order advection. Water uses particles with a local velocity gradient (APIC). `gp_lake_*` is shallow water, much cheaper, for lakes and floods. Buoyancy uses the exact submerged volume of the hull.

**Wind.** `gp_wind_at(wind, point, time)` gives the air velocity anywhere, with no stored state, so cloth, hair, plants, smoke and bodies can ask the same function. Logarithmic profile with height, gusts in time, turbulence without divergence, and zones: fan, vortex, blast.

## 3. Determinism

Only operations that IEEE 754 defines exactly are used (`+ - * /`, square root, `floor`, `ldexp`); sine and the rest are our own. katana is compiled with `-ffast-math`, so the module turns that off for itself, and it also restores the denormal numbers that fast-math programs flush to zero. Bodies, pairs and contacts are ordered by creation. `./build.sh cross` compares the bits of a mixed scene and of all makers between `-O0` and `-O2 -mfma -ffast-math`. Compared on this machine and with this gcc only.

## 4. Using the library

```c
GpWorld *w = gp_world();                                     /* body 0 is the fixed world */
gp_plane(w, gp_v(0, 0, 0), gp_v(0, 1, 0));
int id = gp_body(w, GP_DYN, gp_v(0, 3, 0), gp_q1());
gp_box(w, id, (GpX){{0, 0, 0}, {0, 0, 0, 1}}, gp_v(1, 1, 1), 600);   /* size, density */
gp_ready(w, id, 0);                                          /* mass, centre and inertia from the shapes; > 0 sets the mass */
for (int i = 0; i < 120; i++) gp_step(w, 1.0 / 60);
GpV p = gp_origin(&w->b[id]);
gp_world_free(w);
```

- `w->ev` lists the shapes that began to touch in the step, with point, speed and impulse: use it for sound and dust.
- `GP_MOVED` bodies follow the velocity you give them and push the others: a character from a controller goes here.
- `gp_hook(w, fn, ctx, 1)` runs in every substep: use it for forces such as `gp_float` and `gp_air_drag`; `gp_fract_step` runs once per step (last argument 0).
- `gp_ragdoll` takes any table of bones (`GpBone`). Draw with `gp_ragdoll_pose`, which chains positions through the joints.
- Pointers returned by `gp_box`, `gp_joint` and the like are valid until the next one is created.

### Border with character collision (`src/body/motion_*`)

That module owns distance between convex shapes (GJK, EPA), sweeps, the character controller and foot placement. None of that is repeated here: this solver needs contact patches with a stable identity between steps, which it takes from separating axes with face clipping, and exact formulas for spheres and capsules. A shape known only by a support function enters as `GP_OUTSIDE`, through one pointer:

```c
static int adapter(const GpShape *a, GpX xa, const GpShape *b, GpX xb, double margin, GpMan *out);   /* 1 = filled n (from a to b), np, p[].p, .sep, .id */
gp_outside = adapter;                       /* for example over mo_collide; its normal goes from b to a, so flip it */
```

The adapter is not written, because no shape of today needs it.

## 5. Checks

`cd tools/studiophys && ./build.sh` compiles the module alone and runs it; `./build.sh cross` adds the comparison of bits. Every line prints the value, the formula and the tolerance.

Result on 2026-12-27: 122 of 122 checks pass, and the same bits with both sets of compiler options. Some of the values:

| Check | Got | Expected |
|---|---|---|
| free body spinning for 30 s, change of angular momentum | 3e-12 | 0 |
| friction 0.2 on a 20 degree slope, distance in 1 s | 0.759 m | 0.756 m |
| pendulum period | 2.3179 s | 2.3175 s |
| 12 stacked boxes, 10 s, largest shift | 59 mm (1% of the height is allowed) | 0 |
| rope force under a hanging weight | 19.613 N | 19.613 N |
| momentum before and after a break | 4e-16 | 0 |
| car top speed, traction against drag | 1551.7 N | 1551.8 N |
| box of density 600 in water, depth | 0.2404 m | 0.24 m |
| wave in shallow water | 3.15 m/s | 3.13 m/s |

The ragdoll of a man, a dog and a horse (480 kg) is dropped: joints open at most 21 mm for a moment and 1.2 mm at rest, and limits are passed by at most 0.08 rad.

## 6. Limits

- **Not used by a game yet.** The studio spine calls the maker through `ST_MAKER_PHYS`; that path was not run here. The GLB files were checked by the tests of this module, not by the spine's validator.
- The simulation of a part is baked: in the game the break always happens the same way. There is no physics in the player's page.
- Baked parts are rigid nodes. Smoke is a set of balls and water a set of drops, not a volume or a surface.
- One thread, on the CPU. Good for hundreds of bodies, not for tens of thousands.
- Hulls, spheres and capsules only for moving bodies; a concave moving object must be made of several shapes. Triangle ground cannot move.
- Bodies do not bend: no cloth, rope with thickness, or soft bodies.
- A ragdoll dropped exactly upright may stay standing or kneeling, because nothing pushes it: give it a `push`. Limb inertia is increased a little so that thin limbs hold their limits.
- The quadruped has approximate proportions with no measured source, and cat uses the same table. Material strengths are orders of magnitude.
- Determinism was compared with one compiler on one machine.
- Running out of memory ends the process, as in the rest of katana.

