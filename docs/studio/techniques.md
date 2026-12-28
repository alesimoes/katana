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

## The reference picture (`trace.c`)

`tq_scene_init`, `tq_scene_mat`, `tq_scene_mesh`, `tq_scene_ball`, `tq_scene_light`, `tq_env_sky` or `tq_env_studio`, `tq_camera`, `tq_draw`,
`tq_img_png`, `tq_scene_free`. Path tracing with multiple importance sampling; light focused by glass and water comes from a photon map
(`photons`, `photon_r`), so it has no stray bright dots. Bright indirect light is limited (`clamp`), which loses a little energy.
