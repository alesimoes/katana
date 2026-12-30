# Studio: the techniques, working

Code: `src/studio/tech/` (module `studio_tech`, command `katana studio-tech`). This is the CPU reference: slow, exact, one PNG per run. The
card version is compared against it. Hair and mesh clusters are not here (`hair.md`, `src/studio/gpu/`). Which technique draws what:
`representation.md`.

`katana studio-tech` lists the techniques, `katana studio-tech mats` the materials. Every technique takes `--out x.png --size WxH --spp n`
(paths per pixel: more is cleaner and slower). At most 4 threads (`KATANA_THREADS` lowers it). `sh tools/techtest/build.sh` builds only
this folder, in seconds.

For other parts of the studio: include `studio/tech/all.c` once (the module does it), then call the `tq_*` functions below. Units are metres,
seconds and linear light. `tq_main(argc, argv)` has the signature of a studio subcommand (`StMaker.cmd`).

## A: layered shading (`layer.c`)

| Call | What it does |
|---|---|
| `tq_mat_find(name)` | a ready material: `eye`, `glass`, `glass_frosted`, `glass_tinted`, `water`, `tile`, `carpaint`, `varnish`, `worn_metal`, `leather`, `cloth`, `steel`, `gold`, `plain` |
| copy it, then change `base`, `c2`, `amount`, `scale`, `seed` | colors, wear or pupil or fuzz, pattern size |
| `tq_mesh_curve(mesh, r)` | relief per vertex, needed by the worn materials: paint leaves the edges first, dirt and rust stay in the corners |
| `tq_bsdf`, `tq_eval`, `tq_sample` | one surface point: layers from the top down, coat (tinted, with thickness), fibres, base reflection, diffuse; or glass |

The layers share the light: what the coat reflects does not reach the base (directional albedo table), and the bounces lost inside a rough
surface are put back. The eye needs only a plain sphere: cornea, refracted iris, limbus and veins come from the shader.

```
katana studio-tech shade --mat eye,glass,carpaint,varnish,glass_tinted,worn_metal,leather,gold
katana studio-tech shade --glb helmet.glb --mat worn_metal --amount 0.4
katana studio-tech water --wave 0.0065
```

## D: micro displacement (`displace.c`)

| Call | What it does |
|---|---|
| `tq_displace(in, height, ctx, opt, out, got)` | splits only the edges longer than `opt.edge` metres, or `opt.px` pixels of `opt.cam`, then moves each point along the normal by the height in metres |
| `tq_relief_find(name)`, `tq_relief_h` | ready heights: `weave`, `twill`, `knit`, `scales`, `hammer`, `leather`, `pores`, `stone`, `scratch`, `image` (a gray picture) |
| `tq_mesh_refine(mesh, edge, max)` | the same split without relief, for example before `tq_mesh_curve` on a coarse model |
| `tq_loop`, `tq_shell` | smoothing by subdivision; a sheet turned into a solid with rounded borders |

The relief is real geometry: it shows in the outline, the shadow and the contact. Each edge decides alone, so two neighbours always agree and
there are no cracks, also at texture seams and hard edges. `got` says how many triangles came out and whether the limit stopped it.

```
katana studio-tech displace --relief weave,knit,scales,stone,leather,hammer
katana studio-tech displace --glb rock.glb --relief stone --edge 0.002 --save rock_detail.glb
```

## C: simulated cloth (`cloth.c`)

| Call | What it does |
|---|---|
| `tq_cloth_init(c, mesh, opt)` | turns any sheet of triangles into cloth; `tq_cloth_cotton()` gives the starting values (weight, bending, friction, gap between layers) |
| `tq_cloth_pin`, `tq_cloth_drag` | holds a point, moves a held point |
| `tq_cloth_floor`, `c.cap[]`, `tq_cloth_body`, `tq_cloth_body_move` | floor, capsules and a triangle mesh as obstacles; the body may move between steps |
| `tq_cloth_step(c, dt)` | one picture of motion |
| `tq_cloth_check(c)` | edges that pass through the cloth, points inside the body, stretch along and across the thread, speed |
| `tq_cloth_mesh(c, smooth, thick, out)` | the finished model: smoothed, with thickness and rounded borders |

Method: extended position based dynamics with 20 small steps per picture. Each step solves the links once forwards and once backwards; forwards
only, a triangle mesh gains energy by itself and never settles. Threads lock at 4% stretch and the diagonal at 18%, up to what ten
rounds can correct. A long range tether (Kim et al. 2012) also keeps every point within its distance along the cloth from the nearest pin, so
belt loops and necklines do not stretch; contact with the body or with itself can still pull a few links. A relief smaller than the triangles can carry is faded out, and
the command says so.

```
katana studio-tech cloth --scene drape
katana studio-tech cloth --body person.glb --relief weave --save poncho.glb
katana studio-tech cloth --body person.glb --part shirt
```

`--part` simulates a garment that is already in the model. Each loose piece is held by its top 3 cm (`--hold`), because models often have no
skin under the clothes for a waistband to rest on.

## G: Gaussian splats (`splat.c`)

| Call | What it does |
|---|---|
| `tq_splats_load(g, path, err, n)` | reads the usual `.ply` of trained splats: ASCII or binary, properties in any order, color degree 0 to 3 |
| `tq_splats_draw(g, cam, blur, bg, image)` | draws them sorted by depth, in tiles; also gives coverage and depth, so splats mix with other pictures |
| `tq_splats_bake(scene, n, degree, dirs, spp, exposure, g)` | turns a studio scene into splats |
| `tq_splats_save` | writes the same `.ply` |

Training splats from photos is not here. A baked scene keeps soft light and color that changes slowly with the view; sharp highlights
(varnish, glass, polished metal) are lost, because degree 3 cannot hold them. Use triangles for those.

```
katana studio-tech splat --in capture.ply --up 0,-1,0 --az 30 --el 15
katana studio-tech splat --count 1500000 --dirs 120      # a neutral scene, compared with light paths
```

## V: smoke, fire, cloud (`fluid.c`, `medium.c`)

| Call | What it does |
|---|---|
| `TqVol`, `tq_vol_ready` | a grid of density, and of temperature for fire; call `ready` after changing it |
| `tq_vol_save`, `tq_vol_load` | the `.kvol` file |
| `tq_fluid_init`, `F.src[]`, `tq_fluid_ball`, `tq_fluid_step`, `tq_fluid_vol` | simulates smoke and fire: sources, a solid ball in the way, buoyancy, whirls, burning, cooling |
| `tq_vol_cloud(v, size, n, seed)` | a fair weather cloud without simulation |
| `s.vol = &v` | puts the grid in a scene: it scatters light, casts shadow, and fire lights what is around it by its temperature |

One grid per scene. Smoke at the normal quality takes a few minutes on four threads; `--quality 0.6` is several times faster and blurrier.

```
katana studio-tech volume --scene fire
katana studio-tech volume --scene smoke --save smoke.kvol
katana studio-tech volume --scene cloud --seed 7
```

## P: particles (`particle.c`)

| Call | What it does |
|---|---|
| `tq_parts_emit`, `tq_parts_add`, `tq_parts_step` | sparks, embers, drops: gravity, air or the wind of a fluid, bounces on a mesh or floor, sparks that cool and split, drops that become splashes |
| `tq_parts_draw(parts, cam, image, gain, vol)` | draws the last steps as a shutter trail over a finished picture, hidden by what is in front and dimmed by smoke |
| `tq_glare(image, k)` | the glow a lens spreads around very bright points |

```
katana studio-tech particles --scene sparks
katana studio-tech particles --scene rain
```

## The reference picture (`trace.c`)

`tq_scene_init`, `tq_scene_mat`, `tq_scene_mesh`, `tq_scene_ball`, `tq_scene_light`, `tq_env_sky` or `tq_env_studio`, `tq_camera`, `tq_draw`,
`tq_img_png`, `tq_scene_free`. Path tracing with multiple importance sampling; light focused by glass and water comes from a photon map
(`photons`, `photon_r`), so it has no stray bright dots. Bright indirect light is limited (`clamp`), which loses a little energy.

## Studio photo of a finished model (`photo.c`)

`katana studio-tech photo --glb m.glb --out x.png [--az 35 --el 16 --zoom 1 --at x,y,z --spp 64 --size 960x720]` path traces a `.glb` with its own textures (color, roughness, metal, normal, light) under the lights of the pictures of the vehicles, on a darker floor. A blade lies flat. The grain is filtered on the floor only; the object stays as it was traced. `StudioMake` calls it at the end.
