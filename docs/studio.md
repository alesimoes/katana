# katana studio: a native game engine operated by the model

**Plan, 2026-12-27.** Nothing in this document was built, compiled or measured for it. "Exists" means the code is written on a branch, not that it was joined or tried with a game. Numbers marked *target* are goals, *arithmetic* are calculations, and *counted* were read from the asset files today.

The studio is a katana module that makes games from a description. Its contract between parts is `docs/studio/architecture.md` (branch of the spine, section 4 below); this document adds what that one lacks: a **native runtime in C with a real-time GPU renderer**, and the order of work. Godot, Unreal and Blender stay as optional plugins for import and export (`docs/games.md`, section 8).

## 1. Where such an engine can be better, and where it cannot

Being operable by an AI is no longer a difference in itself. Unreal 5.9 ships an experimental MCP server inside the editor, with tools for actors, Blueprints, materials, input, scene capture and automation tests [1]; Godot has several community servers. What remains open is the result: in GameCraft-Bench (140 Godot tasks) the best agent scored 41.46% and most stayed below 40% [2]. In Play2Code, adding a player that tries the game and reports back brought the rubric pass rate to 66.8%, 14.6 points above agentic coding alone [3].

So the bet is on the loop, not on the graphics:

| Property | Why an editor built for people makes it hard | What we do | How we know (section 6) |
|---|---|---|---|
| The game is text and data | state is spread over binary assets, editor state and code | one description; everything else is derived and can be deleted | delete the build, rebuild, same hashes |
| Deterministic run without a window | variable step, threads and floating point change the result; determinism is an option, not the base | integer rules, fixed step, hash of the state at each tick | same hash over runs, threads and compiler options |
| The model sees the result | a screenshot is ambiguous and costs context | picture **plus** a text report from the object-id image: what is visible, how large, what hides it | the report agrees with the scene |
| Automatic players | a test must be written per game | the player copies the state, explores, and records wins as inputs | planted defects found |
| Checking and repair | errors are in a log for a person | each error names the key and a value that works; the program repairs what it generated | repair rate on planted defects |
| Iteration in seconds | import, shader compilation, editor start | only what depends on the changed key is rebuilt; nothing restarts | time from change to picture |
| Reference image | the engine has no truth to compare with | a slow path tracer of the same scene in the same code | image error, per frame |

**Not a difference we can claim:** image quality, tools for artists, platforms, documentation, ecosystem, multiplayer at scale. The established engines are ahead on all of them. Nobody may write "better than Unreal or Godot" in this repository except for a row of section 6 that was measured.

## 2. Architecture

```
 request --> model --> game.json (text, merge patches)
                          |
                    spine: validate, build graph with hashes
                          |
      makers: geo  mat  body  world  phys  game  audio     importers: glb, plugins
                          |
                    pack: deduplicated, compressed, streamable (.kpak)
                          |
        +-----------------+------------------+
        |                 |                  |
   sim (C, integer,    draw (Vulkan)     page (browser,
   no window)          window or image    already on the spine)
        |                 |
        +--> events, hashes, replays, pictures, id report
                          |
        automatic players and checks --> verdict, one next action --> model
```

**Decisions**

1. **The simulation does not know the renderer.** `sim` advances 1/60 s per step from a state and an input. `draw` reads two states and interpolates. Without `draw`, the game still runs, is tested and is won.
2. **Rules are integers; the rest may be floating point.** The mechanics module already works in whole numbers (one metre is 8192 units), which makes replay on other machines possible. Rigid bodies use floating point with only the operations IEEE 754 defines exactly, as the physics module does. This matters because katana is compiled with `-ffast-math -mfma`, both of which break reproducibility between compilers [4]: every file of `sim` must turn them off for itself, and a test must compare `-O0` with the release options. Pictures are **not** promised to be equal between cards.
3. **Rules of one game are data first, then code spec.** Behaviour trees, utility and conditions come as data. What they cannot express is written in the code spec of `docs/codegen.md`, compiled to a small integer bytecode with a step limit: it cannot crash the process, can be replaced while the game runs, and is copied with the state. Shipping may translate the same spec to C. The mechanics exist today in JavaScript and GDScript; a C version becomes the reference and the others are compared with it by state checksum.
4. **The studio runs in its own process.** The renderer has its own Vulkan device. A lost device or a crash ends that process, not the agent, and all its video memory returns when it ends. Before it starts, the agent releases the card through `gpu_suspend` (`src/engine/gpu_suspend.c`), as the `Render` tool does.
5. **A game ships without the model.** The player is a small executable built from the `sim`, `draw` and `audio` sources only: no inference engine in the package.
6. **Content is addressed by hash.** The key of a derived file is the hash of its inputs and of the version of its maker. Equal textures are stored once. This is what makes iteration fast, and it is needed anyway (section 5).

**A module that plugs in and out.** Three levels, each with a test:

| Level | Plug | Unplugged |
|---|---|---|
| Build | `#include "studio/<part>/all.c"` and its `ST_MAKER_*` macro | the part is absent; everything compiles, the spine uses its simple maker |
| Run | on by default; `KATANA_STUDIO=0` for all, `KATANA_STUDIO_<PART>=0` for one | not declared to the model, not listed in the catalog |
| Resources | allocated when a part is asked for | no thread, no video memory, no file open while idle |

No code of `src/engine` or `src/agent` may call a studio function except through the tool table and the flow. The renderer does not extend `vk/kvk.h`: that file serves inference, is compute only, and stays untouched.

**Interfaces frozen by task T0** (2026-12-27). The header `src/studio/play/play.h` and `docs/studio/pack.md` are the reference; this is the outline:

```c
/* src/studio/play/play.h: the only header shared by sim, draw, see and pack */
typedef struct PlPack PlPack;      /* read-only, mapped file: meshes, clusters, textures, skeletons, colliders, instances */
typedef struct PlState PlState;    /* one flat block without pointers: copy = memcpy, hash = whole block */
typedef struct { uint32_t keys; int16_t look[2], move[2]; } PlInput;
PlPack  *pl_pack_open(const char *path, char *err, size_t n);
int      pl_state_init(const PlPack *, uint64_t seed, PlState *);
void     pl_step(const PlPack *, PlState *, const PlInput *);              /* 1/60 s; no clock, no allocation, no I/O */
uint64_t pl_hash(const PlState *);
typedef struct { float eye[3], quat[4], fov; int w, h; uint32_t flags; } PlView;
int      pl_draw(const PlPack *, const PlState *a, const PlState *b, float t, const PlView *, uint8_t *rgba, uint32_t *ids, float *depth);
```

`pl_draw` has two implementations behind the same signature: the CPU rasterizer of the view module (slow, needs no card, is the check of the other) and the GPU one.

## 3. Real-time renderer

### 3.1 What katana has and lacks

| Piece | State |
|---|---|
| Vulkan loaded at run time, device choice, memory budget, buffers, compute pipelines, indirect dispatch, time stamps | exists in `vk/kvk.h`; **compute queue and buffers only**: no images, graphics pipelines, swapchain or ray tracing. The new layer copies the pattern, not the file |
| SPIR-V embedded as C headers, `glslang` in `ref/vk` | exists; same method for the new shaders |
| Vulkan headers with mesh shader and ray query | present in `vk/include` |
| CUDA through the driver API (`src/engine/cu_*.c`) | exists. **Not for the frame**: it has no access to the rasterizer or, without another proprietary library, to the ray tracing cores. Optional use: offline work such as texture compression or the reference path tracer. Everything must work without it |
| PNG and JPEG readers | exist in `src/vision` |
| Software Vulkan driver on this machine | `lvp_icd.json` is installed, so shaders can be tested without the card; not tried |

### 3.2 Three device levels, one picture model

| Level | Device | Geometry | Light |
|---|---|---|---|
| L0 | CPU, no Vulkan | view module | direct light, shadow |
| L1 | Vulkan 1.2 with compute and indirect draws (integrated card, older cards) | clusters culled in compute, indirect draws | shadow maps, ambient occlusion, light probes |
| L2 | adds ray query, mesh shader when present (RTX 3050 here) | the same clusters | ray-traced shadows and a radiance cache |

L1 comes first and must stay complete: an effect of L2 replaces one of L1, never the only version. L1 on the integrated card of this notebook could leave the RTX to the model; whether that is fast enough is a question for measurement.

### 3.3 Frame, with the published techniques

| Step | Choice for the first version | Later, only if a measurement asks for it |
|---|---|---|
| Geometry | clusters of up to 128 triangles, culled per cluster on the GPU by frustum, cone and depth pyramid in two passes | continuous level of detail by a graph of cluster groups, with streaming, as in Nanite [5]; open references: `clusterlod.h` [6], `vk_lod_clusters` (Apache-2.0) [7] |
| Visibility | visibility buffer: triangle and instance per pixel, materials evaluated afterwards in compute [8] | software rasterizer for tiny triangles |
| Sun shadow | L1: cascaded maps; L2: one ray per pixel | virtual shadow maps |
| Many lights | light grid with clustered culling | stochastic sampling with a fixed ray count per pixel, as in MegaLights [9] |
| Indirect light | L1: probe volume computed by our own path tracer, refreshed in the background; L2: world radiance cache in a spatial hash, with few rays per pixel, as in GI-1.0 [10] and SHaRC [11] | reservoir resampling, ReSTIR PT Enhanced (2026: 2 to 3 times faster than its predecessor, by its authors) [12]; ORCA, a cache without temporal history (2026) [13] |
| Ray budget | fixed total per frame | variable rate per pixel with a constant total (2026) [13] |
| Sky and air | precomputed tables of the atmosphere, Hillaire 2020 [14] | volumetric clouds and smoke |
| Characters | skinning in compute, 4 weights; hair as cards with alpha test | strands |
| Textures | BC7 for colour, BC5 for normals, streaming by mip | neural compression, decoded in the shader: fits the cooperative-matrix experience of the engine, but costs frame time [15] |
| Antialiasing and scaling | own temporal upscaler in compute, from 720p or 900p | learned upscaler, if our own passes the quality test. Vendor libraries are out: they are not ours |
| Reference | path tracer over the BVH of `src/studio/geo/bvh.c`, then on L2 with ray query | - |

Compiling a pipeline during play causes stutter, so there is **one material shader with parameters**, not a graph per material: the texture graphs of the material module are baked to textures. All pipelines are created at start and kept in the driver's cache file.

### 3.4 Budget on this machine (RTX 3050 Laptop, 4 GB; i7-11800H; 61 GB RAM)

*Targets* for 1920 x 1080 output, model released from the card:

| | Time per frame | Video memory |
|---|---|---|
| Culling, visibility, skinning | 3.0 ms | 250 MB (geometry) |
| Shadow and direct light | 3.0 ms | 150 MB |
| Indirect light and its filter | 4.0 ms | 250 MB; SHaRC's suggested 2^22 entries take about 160 MiB [11], so start with a quarter |
| Materials, sky, transparency | 3.0 ms | 900 MB (texture pool, fixed size) |
| Upscale, exposure, interface | 1.5 ms | 150 MB (screen images) |
| Reserve | 2.1 ms | - |
| **Total** | **16.6 ms** | **1.7 GB** |

These figures are an allocation to be checked in T3, not a prediction. If L2 does not fit, the block is delivered at L1. Reviews of a nearby 4 GB card found that ray tracing in commercial games suffers from the memory size [16], which is why the pool is fixed.

## 4. What is already written

All of it is on branches of today (`worktree-agent-<id>`), started from `6dfbcd19`; none is on `main`, several are unfinished. Lines are the C files of the part.

| Part | Branch id | Lines | Use here | Missing for the native runtime |
|---|---|---|---|---|
| Spine: description, validation, build, automatic player, repair, `Studio` tool, browser page | `aa5d5902` | 1,300 | the core of the loop | dependency graph with hashes; `sim` in C in place of node |
| Geometry: exact booleans, UV, simplification, repair, BVH, GLB | `a074660d` | 2,800 | clusters and detail levels start from `simplify.c`; BVH for the reference tracer | cluster grouping, more than one core |
| View: CPU renderer, sheets, 3D page | `a8ac674a` | 1,200 | L0 and the check of the GPU image | output of ids and depth |
| Anatomy: people, dogs, cats, horses, birds with skeletons | `a133b46a` | 2,000 | characters | in progress |
| Deformation, cloth, hair | `a4ae4809` | 1,900 | clothes | in progress; real-time cost unknown |
| Motion: gait, inverse kinematics, collision, character controller | `ad4e3568` | 1,900 | character in the block | in progress |
| Surroundings: city, hillside, farm, buildings with walk check | `a7039c05` | 1,700 | `hillside` is close to the block; the walk check | textures, detail levels |
| Physics: rigid bodies, fracture, car, ragdoll, fluids | `a8fefb8c` | 1,500 | `sim` | state in one flat block, speed with many bodies |
| Mechanics: rules, AI, quests, proof of levels | `a9f7e879` | 1,500 plus JavaScript and GDScript | rules, automatic players | the C version |
| Materials: texture graphs, 36 presets | `aec31241` | 1,700 | textures | block compression |
| Sound and music | `abfcb3a8` | 1,200 | sound | mixer in real time with position |

On `main`: `katana game` and the engine plugins (`src/app/game.c`, `plugins/godot`, `plugins/unreal`, `plugins/blender`), vision for models with a projector (`docs/vision.md`), the code spec (`docs/codegen.md`), the image engines (`docs/render.md`). The GLB is read or written by several of these parts, each with its own code; T0 chooses one reader for the runtime.

Order to join: spine, geometry, view, materials, then the others one at a time, each with its own tests and the plug test of section 2.

## 5. First scene: one block of Rei do Morro

The files are the owner's, in `/mnt/dados/source/ferramentas-3d`, **read only**. Nothing from them enters this public repository: not models, textures, pictures, packs, names of characters or the scene file. The scene lives in the owner's project folder. Tests in the repository use generated stand-ins with the same shape of problem.

*Counted* today with a read-only script (the folder was still being written to):

| Set | Files | Triangles | Largest | Images inside | Distinct images | Pixels, all / distinct |
|---|---|---|---|---|---|---|
| Hillside (`mundo/morro`) | 76 | 174,860 | 11,906 | 1,045 | 107 | 498 M / 49 M |
| City (`mundo/cidade`) | 38 | 239,866 | 53,952 | 941 | 149 | 482 M / 75 M |
| Vehicles | 15 | 563,934 | 59,827 | 20 | not counted | 7 M / - |
| Weapons and small items | 18 | 142,110 | 15,912 | 58 | not counted | 56 M / - |
| Characters (`saida/*.glb`) | 41 | 2,808,697 | 143,857 | 603 | 363 | 1,244 M / 683 M |

What follows from it (*arithmetic*, with mip levels):

- Loaded as they are, uncompressed, the hillside textures would need about 2.7 GB. Deduplicated and in BC7, about 66 MB. **The packer matters more than any lighting technique.**
- Characters are the heavy part: about 68,000 triangles and 30 million pixels each on average, or some 40 MB per character in BC7 before deduplication. Twelve at full size could take half the texture pool, so mip streaming and detail levels for characters are part of the milestone.
- The largest skeleton has 53 joints; the clips are `andar` and `parado`. The vehicles' notes say there is no collision, no detail level and no front fork that steers. The runtime must derive collision and detail levels itself.
- Materials use `KHR_materials_specular`, `clearcoat`, `anisotropy` and `emissive_strength`; the first version may ignore anisotropy, with a warning.

## 6. Milestones and criteria

Every criterion is a command with a pass or fail result and a log. Speed is measured on this notebook with no model on the card and nothing else using it, on mains power, three runs, reporting the median and the worst. A target that fails is reported as failed, not lowered in silence.

### M1: the block runs

One street or alley with at least 40 building and wall pieces, a public stair, 4 vehicles and 12 animated people, daylight, a character controlled in third person.

| # | Criterion | Target |
|---|---|---|
| 1 | Built by one command from a text description, no editor; asset folder unchanged | same hash of the asset folder before and after |
| 2 | Rebuilt from nothing twice | identical pack, byte for byte |
| 3 | Fixed 60 s camera path at 1920 x 1080 on the RTX 3050 | median 16.6 ms or less, 99th percentile 33.3 ms or less, no frame over 100 ms after the first second |
| 4 | Video memory of the process | 1.7 GB or less |
| 5 | 36,000 steps (10 minutes) with recorded input, 10 runs, 1 and 8 threads, `-O0` and release | one single hash |
| 6 | Same 10 minutes without a window | 30 s or less |
| 7 | Change one key: a position; a rule; a texture | picture or verdict in 1 s; 1 s; 3 s |
| 8 | GPU image against the CPU renderer on 20 fixed views, comparing object ids | 99% of pixels agree |
| 9 | Automatic player reaches 8 marked places and the recorded inputs replay | 8 of 8 |
| 10 | 20 planted defects (hole in the ground, floating piece, blocked stair, inverted surface, missing texture, frozen character, and so on) and 5 clean copies | 18 or more found, 0 false alarms |
| 11 | Studio unplugged | katana builds and its tool tests pass; idle studio uses 0 MB of video memory |
| 12 | Privacy | no file of the asset folder in `git ls-files`, checked by hash |

The owner also looks at the block and says whether it convinces. That is recorded as an opinion, not as a measurement.

### Next milestones

| | Content | Done when |
|---|---|---|
| M2 | **Comparison.** The same block, assets, camera path and resolution in Godot 4.7.2 (installed here), set up as well as we can, with its settings published | a table with frame time, memory, time from change to picture, cold build time and repeatability, for both, including the rows we lose. Unreal is added only if the owner installs it |
| M3 | **Light.** L2 path, time of day, night with 100 or more lights, reference path tracer | mean FLIP error [17] against the reference on 20 views, lower than L1 on at least 16, inside the frame budget of M1 |
| M4 | **The local model operates it.** 20 one-line requests on the block ("close the alley and give another way", "make the guard hear the motorbike"), 3 tries each, compared with the same requests through the Godot plugin | success judged by checks written before the run; calls, tokens and minutes reported. Through `tools/heavy.sh` |
| M5 | **A playable mission** with goal, enemies that see and hear, vehicle, sound, save | finished by the automatic player in 10 of 10 seeds; then 3 people play it and their notes are kept |
| M6 | **A district.** 1 km by 1 km from the same kit, streamed, 200 people with simplified behaviour at a distance | crossing it by car at 60 km/h keeps criteria 3 and 4 of M1, with no missing geometry on the path |
| M7 | **Delivery.** Player without the model, packaged for Linux; export of the description to Godot, then to Unreal | the package runs on a clean user account; the exported scene opens and passes `katana game check` |

Superiority may be stated only as: "on this scene and machine, X was N against M", from M2 or M4.

## 7. Parallel work

**T0 is done** (2026-12-27: spine, geometry, view, materials, mechanics, physics, audio and import of outside models joined; results in `docs/studio/architecture.md`, section 8). It was: join the spine, geometry and view on one branch, write `src/studio/play/play.h` and the pack format, and generate a stand-in block (about 80 pieces, repeated textures, 12 skinned figures) for the tests. After that, each task owns its folder, touches no other, and needs no language model:

| Task | Owns | Delivers | Checked alone by |
|---|---|---|---|
| T1 Pack | `src/studio/pack/` | GLB to `.kpak`: deduplication, mip levels, BC7 and BC5 encoders, clusters, detail levels from `geo`, colliders | equal bytes over runs; decode error of the encoders; stand-in block below 150 MB |
| T2 Graphics layer | `vk/kvg.h` | images, graphics and compute pipelines, ray query, swapchain, off-screen target; libraries of the window system loaded at run time | triangle, textured mesh and compute image on the software driver, validation layers silent when available |
| T3 Frame L1 | `src/studio/draw/` | culling, visibility buffer, materials, sun, sky, probes, upscaler, time stamps per pass | ids against the CPU renderer; table of time per pass |
| T4 Simulation | `src/studio/sim/` | flat state, step, C version of the mechanics, crowd, copy and hash | checksum equal to the JavaScript and GDScript versions; criteria 5 and 6 |
| T5 Character | `src/studio/actor/` | controller, camera, animation blending, foot placement from `body/motion_*` | recorded input climbs the stair without sinking or sliding beyond 2 cm |
| T6 Seeing | `src/studio/see/` | text report from ids and depth, comparison of two pictures, visual defects | planted defects on images from the CPU renderer |
| T7 Players | `src/studio/bot/` | archive of states with return and exploration, as in Go-Explore [18], over `pl_step`; coverage; softlock search | levels with a known answer; levels with no solution |
| T8 Reference | `src/studio/ref/` | path tracer on the CPU, resumable; FLIP | furnace test (closed white room keeps its energy); two samplers agree |
| T9 Build graph | `src/studio/*.c` (spine) | dependencies by hash, partial rebuild, reload in a running player | change of each kind of key rebuilds only its part |
| T10 Rule bytecode | `src/studio/rule/` | code spec to integer bytecode, step limit, replacement while running | random programs give the same result as the C code generated by codegen |
| T11 Mixer | `src/studio/audio/` | positional mixing in real time over the WAV makers | output to a file compared with the formula |
| T12 Comparison | outside the repository, plus the script | the block in Godot with the same camera path | same instance count and positions; can start as soon as the scene file exists |

T3 needs T1 and T2 for its last step only; until then it uses the software driver and one mesh. L2 light (M3) starts after T3 and T8. Joining is done by one agent, one part at a time, never by the authors in parallel. Agents take turns on the card: `tools/heavy.sh` keeps one heavy process at a time, and Blender is often using the same card.

## 8. Risks

| Risk | Sign | Response |
|---|---|---|
| Many parts written in parallel do not fit together | T0 takes much longer than expected | stop new parts until the spine passes with those that exist |
| 4 GB is not enough | criterion 4 fails | smaller pool, more detail levels, L1; do not remove people from the scene to pass |
| Own GPU code hangs the desktop, since it is the same card | lost device | separate process, limit on work per submission, software driver first |
| Temporal upscaler and noise filters give a blurred or trailing image | FLIP in motion worse than still | keep native 900p as an option; compare with moving cameras, not only still ones |
| The model does not use the engine well | M4 | change vocabulary and messages before adding features. The spine has not been tried with a model either |
| The model judges pictures badly | T6 against vision on the same defects | the text report decides; the picture is a complement |
| Automatic players pass a boring or ugly game | owner's opinion against the verdict | the verdict is "works", never "good" |
| One author's checks agree with the same author's mistakes | defect found by the owner that a check should have seen | the CPU renderer, the reference and the other engine are independent references; add each missed defect to the planted set |
| License and similarity of assets | - | the asset folder has its own rules (fictional factions, no real faces or brands); publishing the game is the owner's decision |

## 9. What is not attainable

- **A game of the size and finish of the largest 2026 releases.** Those are made by very large teams over many years: recorded performances, written and voiced content, art, testing on every platform. An engine does not replace that. The realistic aim is a small area with convincing light, solid behaviour and very fast change.
- **Full path tracing in real time on this 4 GB card** at an acceptable resolution, with a full scene. The reference tracer is for still images and checks.
- **The language model and the full renderer on the card at the same time.** They take turns; the game runs, the model waits. Behaviour of characters driven by the model during play is therefore out of the first milestones.
- **Consoles, mobile and online play at scale.** Consoles need contracts and closed development kits.
- **Parity with the tools and ecosystem of Unreal or Godot.** That is why export exists: a project must be able to leave.
- **Proof that a game is fun, or that it has no defects.** The players find problems; they do not certify absence.

## References

Read today unless noted; "summary" means only the abstract, project page or search extract was read, so check the paper before implementing.

1. Epic Games, *Unreal MCP in Unreal Editor*, Unreal Engine 5.9 documentation, experimental. https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor
2. Luo et al., *GameCraft-Bench*, arXiv 2606.17861, 2026 (summary). https://arxiv.org/abs/2606.17861
3. Huang et al., *GUI Agents for Continual Game Generation*, arXiv 2605.28258, 2026 (summary). https://arxiv.org/abs/2605.28258
4. Catto, *Determinism*, 2024. https://box2d.org/posts/2024/08/determinism/
5. Karis, Stubbe, Wihlidal, *Nanite: A Deep Dive*, SIGGRAPH 2021 course Advances in Real-Time Rendering (cited from memory, not opened)
6. Kapoulkine, `clusterlod.h` in meshoptimizer (summary). https://github.com/zeux/meshoptimizer
7. NVIDIA, `vk_lod_clusters`; its ray tracing needs an NVIDIA extension, its raster path a mesh shader. https://github.com/nvpro-samples/vk_lod_clusters
8. Burns, Hunt, *The Visibility Buffer*, JCGT 2(2), 2013 (summary). https://jcgt.org/published/0002/02/04/
9. Narkowicz, Costa, *MegaLights*, SIGGRAPH 2025 (documentation read, slides not). https://dev.epicgames.com/documentation/en-us/unreal-engine/megalights-in-unreal-engine
10. Boissé et al., *GI-1.0*, arXiv 2310.19855 (summary; its published times are for a high-end card). https://arxiv.org/abs/2310.19855
11. NVIDIA, *SHaRC integration guide*. https://github.com/NVIDIAGameWorks/Spatial-Hash-Radiance-Cache/blob/main/docs/Integration.md
12. Lin, Kettunen, Wyman, *ReSTIR PT Enhanced*, I3D 2026 (summary). https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/
13. *Advances in Real-Time Rendering in Games*, SIGGRAPH 2026: Greenberg, *ORCA*; Olejnik, *Variable Rate Ray Tracing* (summary). https://advances.realtimerendering.com/s2026/index.html
14. Hillaire, *A Scalable and Production Ready Sky and Atmosphere Rendering Technique*, EGSR 2020 (cited from memory, not opened)
15. Belcour, Benyoub, *Hardware Accelerated Neural Block Texture Compression with Cooperative Vectors*, 2025 (summary). https://arxiv.org/abs/2506.06040
16. TechSpot, review of the RTX 3050 Ti Laptop, 4 GB (summary). https://www.techspot.com/review/2297-geforce-rtx-3050-ti-laptop/
17. Andersson et al., *FLIP: A Difference Evaluator for Alternating Images*, 2020 (summary). https://research.nvidia.com/publication/flip
18. Ecoffet et al., *First return, then explore*, Nature 590, 2021 (summary). https://arxiv.org/abs/2004.12919
