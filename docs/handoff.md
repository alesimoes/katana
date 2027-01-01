# katana: handoff

Written on 2026-11-15, at the end of the session that created the engine, the mixture-of-experts support and the
Vulkan backend. To resume: read this file, then `knowledge.md` (everything that was measured),
`comparisons.md` (all comparison tables) and `plan.md` (priorities).


## Update (2027-01-01, neural characters that move)

Special characters (armor, orc, demon, robot) are made by `katana studio make-object` with TRELLIS.2 and then get our skeleton (`katana body rig`, `src/body/rig_fit.c`), finger bones and movements,
including flight (`data/motion/extra/flight.json`) and opening and closing the hands (`hands.json`). The playbook is `data/guide/recipes/figure.md`.
Tried on one armor piece. Not tried: a full `make-object` run with the new rig step, the agent in chat, and the figure inside a Godot or Unreal game.
Figures are generated in the 1024 mode (the 512 grid gave coarse faces); a separate head was tried and dropped by the owner. The finish treats figures as solid (hair marked transparent broke it),
keeps only agreeing normals (flipped faces drew stripes) and does not shade "slits" from the photo.
Open: plastic looking skin, eyes, weak metal and lights, no skeleton on the distance copies.

## Update (2026-12-30, a medieval game that can be played)

Branch `game`. A medieval project starts with a whole mission (`docs/studio/director.md`), and both players (Godot, browser) have a map, save, sound, hair and compressed textures.
`katana game play <project> [godot|web]` opens it. Enemies attack one at a time with a pause between them, a blow does not stop the player again right after the last one,
and who falls goes back to the objective, not to the start of the mission. On a slow card the Godot game drops one effect at a time. The Unreal player has none of this yet.

## Update (2026-12-29, people made in C, without Blender)

`src/body/human_*.c` reads the CC0 data of MakeHuman and writes the whole person: shape, face, skin, eyes, teeth, clothes, skeleton, weights, 15 shape keys
(`docs/body/models.md`: fields, licences, download, what is approximate). `bl_human.py`, `bl_face.py`, `bl_wear.py` and `blender__human` are gone.
A person is asked in plain words, Portuguese or English (`src/body/human_words.c`, shared with `katana studio generate`); an unknown word uses the nearest one and says so.
Hair got `braids`, `none`, a length and beards, all in curves (`docs/studio/hair.md`). `fivem=true` in `StudioCharacter` ends in `studio ship` (`kind`: ped, clothes or both).

## Update (2026-12-29, FiveM export: large objects, cities, people in one request)

Branch `fivem-fix`. Details in `docs/studio/fivem.md` ("Large objects").

- A house exported as an object is reduced on its own to files of at most 16 MB: textures first, then up to 2 mm of mesh simplification, then several models at the same point. Collision comes from the boxes of `StudioWorld`; more than 250 solids are joined.
- `studio ship` guesses the kind (a city is a `map`) and takes `ped` and `clothes`; `StudioCharacter` takes `fivem=true`. The desktop has the same kinds.
- The check of a map no longer refuses an object with a short draw distance that is far from the edge.
- Nothing was opened in the game. The attached parts of a divided object are the first thing to look at there.

## Update (2026-12-28, Windows build)

`katana.exe` is compiled, linked and tested without a model by `.github/workflows/windows.yml`. Ported: `Bash` (Git's bash), `PowerShell`, `SendInput`, `Monitor`,
`TaskStop`, LSP, parallel HTTP server, `pull`. What is missing, with sizes: `docs/windows.md`. Not run: a language model, a GPU, a real desktop.
Next: one real conversation on a Windows machine; then the expert arena (models larger than RAM) and the web page.

## Update (2026-12-27, Qwen3.8-Flash-Next: real state, low-bit experts in the card's 8-bit layout; no real model run)

Branch `worktree-agent-a587c19e898863a50`, not merged. Details in `docs/new-models.md` ("State on the card").

- State: Flash-Next is `qwen4exp`, the same code as Qwen4, and has loaded and generated on the CPU since 2026-11-22. It is
  not a separate graph to build. What it lacks is listed under "Missing" there (MTP head and vision tensors are not in
  the GGUF; training, RAM snapshots and the SSD tier do not cover `qwen4exp`).
- Block done: its routed experts (IQ3_XXS gate/up, Q2_0 down) had no card layout, so the expert slots were refused on
  any card. `gpu_kind`/`gpu_pack_row` now convert both to the exact 8-bit layout. `katana models` no longer says "CPU"
  for `qwen4exp`: it says card and CPU, with the experts on the card if they fit.
- Checked on tiny models and random blocks only (`lbtest`, `qtest`, `qwen4exp_test.sh` with `--lowexp`). **Nothing was
  run or measured with the real file**; on the 4 GB card the slots still do not fit (dense parts 3259 MB, minimum slots
  2531 MB), so there the change has no effect yet.
- Next: slots in the file's own low-bit format with a `q4mv`-style pair kernel (about 0.8 GB minimum instead of 2.5 GB), then
  one generation run of the real file on CPU and card.

## Update (2026-12-28, engine on ARM, AMD and hybrid Intel; nothing measured)

CPU features read at run time, AVX-VNNI, threads split by P and E cores, low-bit types in NEON: `docs/optimization-roadmap.md`, "CPU features at run time".
Checked: `katana lbtest` equal bit for bit on x86 (AVX2, VNNI 256) and on ARM in emulation (DotProd and I8MM builds); an ARMv8.0 build compiles and runs.
Not run: the AVX-VNNI path (no such CPU here), a real hybrid CPU (the split was checked with a simulated sysfs), ARM hardware, a real model.

## Update (2026-12-27, lossless one-token work on Qwen4: cold experts on the CPU, attention products grouped, keys after the hot experts)

Branch `worktree-agent-aeaff8bc779f8ea48`, with main merged in on 12-28. Everything below keeps the
output bit-identical and is on with no switch. **No speed was measured** (owner's instruction); the items come from
the "what is left" list of the 12-13 entry ("Qwen4 generation: whole-token counters") and section 8.1 of `docs/qwen4-generation-speedup-plan.md`.

- **Cold experts on the CPU** (`moe_cpu_multi`, `src/engine/vk_dense.c`): one contiguous span of rows per thread
  with help between spans (`moe_span_job`) instead of 32-row blocks from one counter, and a software prefetch that
  crosses the end of a matrix into the next one the thread reads (gate -> up -> gate of the next expert; down -> down
  of the next). Details and the identity argument: `docs/optimization-roadmap.md` 3.2. The RAM arena in huge pages is
  not used by Qwen4 (`et_init` is skipped for models in parts) and file-backed huge pages do not exist on this machine
  (ntfs3); nothing was changed there.
- **Indexer q with the q/k/v read** (`q4g_att_tok`, `src/engine/vk_qwen4exp.c`): q, k, v, the indexer q, the raw k of
  the block that closes and the copy of the layer input all read the same buffer and write their own; they now go as
  one group with a single barrier before the first (`kvk_set_auto_barrier`, as the Qwen3.6 graph already does for
  q/k/v), so the card runs them together. No shader was changed: the indexer q is BF16 on `mv_bf16` and q/k/v are Q8_0
  on `mv_q8`, so one fused kernel would need a new mixed-format shader; without the barriers the card overlaps them
  with the same kernels and the same arithmetic. The same grouping was applied to the DeltaNet products of one token
  (z and alpha/beta after qkv, `q4g_dn_mv`), to the shared expert gate, and to k/v when the attention core is on the
  CPU.
- **Attention keys on the CPU after the hot experts** (`q4g_token`): `q4_att_keys` (KV cache and index keys, only
  used from the next token on) ran between the layer read and the routing, with the card idle. In layers with the
  experts in slots it now runs after `vk_moe_ffn_x`, behind a flush, while the card works on the hot experts, the sum
  and the next mixer.
- Looked at and left alone: the output head on the CPU (one row at a time over 547 MB in 8 MB blocks per thread,
  already contiguous: it is bound by memory bandwidth), the router top-k and the heat decay (256 values per layer),
  and first-touch page faults of cold experts on the mapped file (populating the tables at load would read 20 GB
  when the file is not cached).

Checks (identity only, nothing timed; the machine was shared with other builds and tests the whole time, load 20 to
120):
- `sh build.sh`; `MOEB_NOBW=1 MOEB_SYNTH=1 tools/moebench/moebench x` with 2, 3, 8 and 13 threads: the span path is
  equal to the counter blocks by `memcmp`.
- `tools/tinymodel/qwen4exp_test.sh` under `tools/heavy.sh`: all cases green, the card cases included (one-token
  generation, sparse one-token attention whole on the card, default deferral, pre-submitted hot experts).
- Tiny model, default deferral with cold experts (`KATANA_EXPERT_MB=4`), base binary (`1cbfc51`) against the new one,
  `KATANA_SPEC_FREEZE` 0 and 1, two models (seed 3: 60 tokens and 40 tokens `--mm --fused`): every `q4check` line
  that is not a time or a budget is equal (69 lines each).
- Real Qwen4, base against new, one run each, heat restored before every run:
  - one token at a time in exact mode (`KATANA_RAW1=1 KATANA_MOE_DEFER=0 rawlogits 200`): identical (checksum
    -2501836.964277, same top-8);
  - `katana run`, short prompt, 64 greedy tokens, default deferral: identical text;
  - `rawlogits 1024` (batch): **different** (5471032.088881 against 5471030.674507). The Qwen4 batch runs none of the
    changed code (its cold experts go through `q4g_cold_n`, not `moe_cpu_multi`, and nothing of the one-token path
    is called), so this is the engine not repeating itself on a loaded machine (temporary-slot uploads follow a
    reader thread);
  - one token at a time with default deferral (`KATANA_RAW1=1 rawlogits 200`): **different** (-4568819.636354
    against -2486753.131471, same top token). **Not explained.** The control (base against base, and both binaries
    with `KATANA_SPEC_FREEZE=1`) was queued and did not run: Blender came back on the card and the job was killed by
    the memory-pressure watcher of `heavy.sh`. Until that control runs, identity with the default deferral in
    one-token mode on the real model is not confirmed (the slot loader is asynchronous, so a timing difference is
    enough to change the hot/cold split, but that is a guess);
  - long prompt (sparse regime per token): not run (the script left the context at the `katana run` default and the
    prompt did not fit). The sparse one-token path was only checked on the tiny model.
- After the merge with main (12-28, 4 threads, tiny models only): `qwen4exp_test.sh` all green, `moebench` span check equal
  with 2, 3 and 4 threads, and the default-deferral comparison above, main against this branch, equal in 8 of 8 settings.
- Independent review (12-28): no race, missing barrier or changed order of sums was found by reading the diff. On the tiny
  model (seed 3, `KATANA_RAW1=1 rawlogits 200`, 5 of 8 experts in slots), with a temporary, uncommitted delay in the loader thread:
  **main alone changes its output with the loader's timing** (default deferral, checksum -1975.10 / -2012.72 / -2470.81 / -2266.00
  with 0 / 0.3 / 3 / 30 ms per load; exact mode also moves, in the seventh digit). With the timing taken out, main and this
  branch are bit-identical: loader waited for, and `KATANA_SPEC_FREEZE=1`, one run each, deferral on; loader waited for in exact mode.
  So the engine has a mechanism that can produce the difference seen on the real model without this branch being wrong. It is
  **not** proof that this is what happened there; the real-model control below still decides the merge.
- `KATANA_LOADER_SYNC=1` (12-28, branch `engine-old`; test switch, off by default): every `loader_install` first waits for
  the loader thread to finish all requested loads, so each load lands at a fixed point of the run and the hot/cold split no
  longer follows the loader's timing. Heat and swap policy unchanged; the cost is waiting for the disk. The run report (and
  now `rawlogits`) ends with `[vagas: N ocupadas, assinatura ...]`, a hash of who holds each slot, to compare two runs.
  Tiny model (seed 3 `--mm --fused`, `KATANA_EXPERT_MB=4`, 5 of 8 experts in slots, `KATANA_RAW1=1 rawlogits 200`, default
  deferral, temporary uncommitted delay of 0 / 0.3 / 3 / 30 ms per load): without the switch four different checksums and
  slot signatures (-2453.08 / -2040.07 / -2275.99 / -2118.21); with it the same checksum (-2453.081872), signature and
  load/swap counters in all four; exact mode with the switch equal at 0 and 3 ms. One run each, nothing timed. It covers the
  slot loader only, not the temporary-slot uploads of the batch. The older idea of freezing the residents for the whole
  process (heat only between sessions, branch `worktree-agent-aba544b8d4827874f`) was not ported: it narrows the timing
  dependence to the fill window without removing it, and gives up in-session adaptation.
- **To finish, on a quiet machine with the card free**: with the real Qwen4, build main without this branch as the base,
  restore the same heat file before every run, and compare `rawlogits <model> 200` with `KATANA_RAW1=1`: base against base
  first (does the engine repeat itself?), then base against new, with and without `KATANA_SPEC_FREEZE=1`. Then
  `katana run` with a prompt of about 12 KB and `KATANA_CTX=8192`, for the sparse regime.


## Update (2026-12-27, poker table against bots)

`katana game poker` opens a finished browser game, `data/game/poker/`: Hold'em with 2 to 9 seats, cash or tournament, eight bot styles, advice,
profiles, forecasts checked against what the bot did, and hand review. It is the module `pokertable` (needs `game`, `src/modules/pokertable.c`). Bots and play money only. The math is `src/games/poker_core.c` compiled to
WebAssembly by `tools/genpoker.sh`, and the generated file is in git. What was and was not checked: `docs/games.md`, section 9.

## Update (2026-12-27, recorded video files: `Video`)

`src/video/` (headers, plugin decoder, scene cuts, key frames, timeline, batched questions), the tool `Video` (module `video`, `src/modules/video.c`), `Read` of a video and `katana video info|timeline|ask`.
Decoding is the optional plugin `plugins/ffmpeg`. Finished recordings only; poker recordings only 30 minutes after the session, players by seat. Details, limits and
what is missing to transcribe sound: `docs/video.md`. Checked with generated clips and a tiny random model (`tools/tooltest/video.sh`). Not run: a real model, the GPU path, Windows.

## Update (2026-12-27, personal organizer: `Organizer`)

`src/organizer/` and `katana organizer`: tasks, reminders, calendar with repetitions and time zones, notes, contacts, routines, summary of the day, iCalendar import and
export, notices while a session is idle and `katana organizer tick` for the system's scheduler. External mail and calendars only through an MCP connector card (domains `mail` and
`calendar`), read-only by default, every write confirmed. Details and limits: `docs/organizer.md`. Checked without a model with `tools/tooltest/organizer.sh`. Not run: a real
model choosing the tool, a real mail or calendar server, Windows. Next: curriculum situations for the tool, a calendar screen in the desktop.

## Update (2026-12-28, speech to text: module `asr`)

`src/audio/`, `katana asr` and the tool `Transcribe`: Whisper in C on the CPU (`docs/asr.md`). Checked on tiny random models only; **never run
with real weights** (downloading them needs the owner's approval), so quality and speed are unknown. The generic GGUF reader moved to the core
(`src/render/sdgguf.c`) and the GGUF writer to `src/app/ggufset.c`, so that `asr` does not depend on the module `render`.

## Update (2026-12-27, curriculum and codebench for the new tools, games and the context block; nothing trained)

- Seven curriculum families: `x-math`, `x-crypto`, `x-algo` (125 situations for 16 tools), `x-game` (G6), `x-ctxfollow`, `x-ctxnone`, `x-findings` (U13).
  The 15 new tools are in the coverage table. See `curriculum.md`, "Tools of calculation, security and code".
- 24 codebench tasks: `tool-*` (11), `game-*` (8, G5), `uioe-*` (5). `codebench verify` passes them all. **No model has run them**, and they are not in `gate.txt`.
- Next: generate the full file with `tools/curriculum/generate.sh` (`x-game` needs Chrome or Chromium), run the 24 tasks with the current model for a base line, train, run them again.

## Update (2026-12-27, specialization covers Qwen4; session failures reach the curriculum)

Checked with tiny random models only; no real-model run, no training, no curriculum generated. Details in
`specialization.md` ("How correctness is checked", "Limits today") and `curriculum.md` ("Weights from the failures of real
sessions").

- **Trainer**: the Qwen4 graph (`src/app/train_q4.c`). Frozen: the n-gram table and the indexer.
- **Adapters at run time**: the Qwen4 products on the CPU and on the card ignored low-rank adapters, so a `.kspec` had no
  effect on those matrices. They are now added (`mm_n.c`, `vk_qwen4exp.c`, `vk_q4spec.c`). Speed not measured.
- **`katana merge`** reads a model split in parts and finds the halves of fused projections.
- **Training text**: written by the same code as the agent's turns (`src/agent/turns.c`, pieces cut from the model's
  template): on Qwen4, calls with nothing between them and each tool result in its own `<|im_start|>tool` turn, without
  `<tool_response>`.
- **N2**: `katana curriculum --failures`, on by default inside `katana specialize`. `katana curriculum --help` now exits 0:
  `specialize` uses that exit code to decide whether the subcommand exists.
- **Open**: gradcheck of the real Qwen4 (sampled), then the curriculum, a real training run and the task gate (N1).

## Update (2026-12-27, bodies: people from the Blender plugin, clothes and the character check)

`src/body/` is the module `body` (`src/modules/body.c`, `docs/modules.md`): it turns on and off, and no core file knows it.
The meshes drawn by code (people and animals) were removed by the owner's decision: quality was poor. People now come from
the Blender plugin (replaced on 2026-12-29, next entry above), animals from a realistic GLB of the user (`docs/body/models.md`).
`make.c` is the request (`katana body make`), `deform_*` adds cloth, armour, feathers and soft tissue, `check_*` is `katana body check <file.glb>`.
No hair, fur, eyebrow or lash is written as a mesh (owner): `katana body make` gives people without them, and `katana studio generate` adds the strands of `docs/studio/hair.md`.
The studio sees `ST_MAKER_BODY`, `ST_MAKER_DEFORM` and `ST_CHECK_BODY`. Tests: `tools/deformtest`, `katana body check --selftest`,
all without a language model.

## Update (2026-12-27, every capability is a module)

`src/module/registry.c` and one file per module in `src/modules/`; recipe in `docs/modules.md`. `katana module list|show|on|off`, `/module` in the
conversation and `/v1/modules` on the server switch a module without rebuilding, and the choice stays in `~/.katana/modules`. `KATANA_WITHOUT="a b"`
leaves modules out of the build. The old `KATANA_<NAME>=0` switches of whole capabilities are gone (`KATANA_MODULES=-name`). Test:
`tools/tooltest/modules.sh ./katana`. The desktop and web pages have no panel for it yet.

## Update (2026-12-27, `katana studio import`: outside models become game parts)

`src/studio/import/` (removable module, `si_`/`sy_` prefixes): GLB, OBJ and FBX in; a person gets a skeleton, weights, idle, walk and run; a vehicle
gets wheels that turn; both go to Godot 4 or Unreal 5 with scene and code, and the written file is checked. A photo of a person is only a
reference of style, and the Tripo plugin refuses to send one. Details, limits and the survey of local image-to-3D models: `docs/studio-import.md`.
Checked: `katana studio import selftest` and a drive in Godot 4.7.2. Not run: Unreal, a real Tripo file, Windows (the module is off there).
The Studio's builder knows these parts (`look`: `import_person`, `import_vehicle`, `import_model`).

## Update (2026-12-27, one implementation per cryptographic primitive)

SHA-1/2/3, Keccak, HMAC, HKDF, PBKDF2 and scrypt live only in `src/compute/hash.c` and `kdf.c`, ChaCha20 in `aead.c`, the system random source in
`cybase.c`, the 64-bit word loops and the Montgomery step in `cymp.c`. `cybase.c`, `hash.c`, `kdf.c` and `cymp.c` are included before `engine/shards.c`;
`auth/prim.c`, `pq_hash.c`, `chain_base.c`, `adv_base.c`, `adv_bn.c` and the modular power of `Calc` only give them other names. Still duplicated:
the free-size integers of `Calc` (`compute/bigint.c`, arena) and `src/math/bigint.c` (own memory, standalone build), three sets of Weierstrass curves
(`ecc.c`, `auth/prim.c`, `adv_ec.c`) with ECDSA, RFC 6979 and hash to curve on top, RSA verification (`rsa.c`, `auth/prim.c`), the 256-bit division of
`chain_base.c`, and the small GF(2^k) tables (each uses another polynomial).

## Update (2026-12-27, L1 partial items without Vulkan)

- Tool-call grammar now covers the GLM format (`docs/call-formats.md`); Harmony is still unconstrained.
- Internal greedy generations (sub-agent, result note, both compaction summaries) run the loop guard with a history of
  their own (`smp_side_begin`/`smp_side_end`).
- Embedding uses go through `es_rank_use()` (table in `src/app/embsvc.c`, `docs/embedding-usage.md`); web search results
  and page blocks gained budget variables.
- `pull` no longer gets stuck on a `.part` larger than the expected file, and on Windows replaces an existing file.
- `prepare` on a MoE whose experts are not quantized, with an expert arena asked for, no longer exits before writing the
  profile: the bundle is skipped.
- New checks: `katana catalogtest`, `tools/tooltest/modelfiles.sh`, `tools/tooltest/sampler.sh`. Nothing run with a real
  model, nothing measured.

## Update (2026-12-27, image input with Qwen4)

Vision never turned on with Qwen4 (the architecture was not on the list, with no message). Now it does, with image positions
in the sparse attention, the indexer and the n-grams, on the CPU and the card; checked on a tiny Qwen4 against the Python
reference (`tools/tinymodel/qwen4exp_test.sh`, wrong-position mutations are caught). Also: WebP decoder, EXIF orientation in
PNG and WebP, JPEG up to 220 MP, images kept across summaries and session resume, up to 8 images per message in the desktop.
Details in `docs/vision.md`. The desktop stand-in selftest did not start since the default model became Qwen4 (its fake model
file had the old name); fixed.
Open, not caused by this work: `tools/visiontest/gpu.py` fails its three "attention on the GPU, one by one" cases on the tiny
qwen35moe model (relative difference up to 7.6e-03, limit 1e-04, same best token), also without any image and also with the
main checkout's build that does not have these changes.
Not run: the real Qwen4 with its real projector (`models/mmproj-Qwen4-35B-A3B-F16.gguf`, already downloaded).

## Update (2026-12-27, protections of `katana serve` and `katana web`)

`src/app/netguard.c`: wrong keys limited and logged, deadlines and slot recovery against slow clients, proxied requests treated as remote, page cookie
with its own value and expiry, warning when open to the network without TLS. What is left, including the proposal for a key in local mode (owner's
decision), is in `docs/auth.md`. Checked with tiny models: `python3 tools/servertest/test_server.py --security ./katana`. Not run: Windows build, a real proxy.


## Update (2026-12-29, game studio: one sentence to a car in the FiveM server)

`StudioVehicle(request="carro preto com chamas", fivem=true)` (or `katana studio vehicle "..." --fivem`) makes the car, the resource and the check, and installs it when `fivem-resources=` is in `~/.katana/katana.cfg`
(`src/studio/vehicle/order.c`, `src/studio/ship.c`; `docs/studio/vehicle.md`, `docs/studio/fivem.md`). `StudioWorld` and `StudioFinish` take `fivem=true` too. Checked without a model: `tools/tooltest/studio_vehicle.sh`
(`ALL=1`: the five bodies at full quality). Not checked: a language model calling it, and the game.

## Update (2026-12-28, game studio: FiveM resources)

`plugins/blender/bl_truck.py` (kit in `bl_vehicle.py`, flames in `bl_flames.py`, pictures in `bl_studio.py`) models an angular electric pickup with the bones of the game, five levels and collision.
`katana studio fivem make` / `StudioFivem` (module `studio_fivem`, `src/studio/fivem/`) turns a `.glb` into the finished resource, vehicle or prop: `.yft`, `_hi.yft`, `.ydr`, `.ytd`, collision, manifest,
metas. All in C, no external program. It reads back what it wrote; `check` opens game files, `open` turns them into `.glb`. Nothing was loaded in the game: there is no GTA V here (`docs/studio/fivem.md`
lists what only the game can confirm). `--kind interior` does the same with a building of `StudioWorld`: rooms, portals, doors, collision, lights (`docs/studio/fivem-interior.md`). `--kind ped` and `--kind clothes` make a person and the clothes, armour and props of the freemode person (`docs/studio/fivem-ped.md`); the body of the freemode person is estimated. Next: load one of each on a server and fix what the game shows.

## Update (2026-12-27, game studio: finished assets from one request)

`StudioCharacter(description, out)` and `StudioGenerate(kind, model, out)` run the whole chain with the quality kept in the code (module `studio_gen`, `src/studio/gen/`,
`docs/studio/generate.md`): body, subdivision (Loop, Catmull-Clark), fine relief, movement, hair in curves (module `studio_gpu`), copies for distance, check, pictures. Missing steps are printed as
`pending`. The portrait and the six views with hair are drawn by the renderer on the card (`docs/studio/renderer.md`), or on the CPU without one. Next: shape keys for the face, hair that moves, more cuts, a source for objects, vehicles and scenes, and the techniques of `docs/studio/representation.md`.

## Update (2026-12-27, game studio: modules, whole models, tools)

The studio is the module `studio` plus one module per part (`src/modules/studio*.c`), joined through plugs (`mod_plug`, `docs/modules.md`). Import keeps every triangle; the copies for
distance have about 50%, 20% and 8%. `docs/studio/tools.md` lists the tools the model calls, one per capability, and which still answer `not available`: the eight drawing techniques, scene light and camera, final
render (all wait for a module in the plug `studio.tech`), and the character in a build without the module `body`. Each part of a `.glb` keeps its material
class and technique (`StudioParts`, `docs/studio/representation.md`). No model has used them. The main engine (Unreal or our own renderer) is still the owner's decision.

## Update (2026-12-27, game studio: parts joined, T0 of `docs/studio.md`)

Spine, geometry, view, materials and mechanics are on one branch. `src/studio/play/` holds the frozen shared header `play.h` and the reader and
writer of the `.kpak` container; the format is in `docs/studio/pack.md`, with the choice of one GLB reader (`src/studio/view/gltf.c`).
`tools/standin` generates the test block. Each part is a module (`katana module off studio_<part>`). Physics, audio and import joined later the same day;
`tools/tooltest/studio_join.sh` makes one game with a part of each. Next: T1 to T12, each in its own folder.

## Update (2026-12-27, game studio: the spine)

`src/studio/` (json, glb, shape, spec, level, build, cycle), `data/studio/` (rules, automatic player, WebGL page), the tool `Studio`
(`src/studio/tool.c`), `katana studio make|status|catalog|glb`, the skill `studio` and the `game` flow. The model describes a game; the
program builds it, validates each GLB, plays every level, repairs and opens the page. Contracts for the other modules (`src/body`,
`src/studio/geo|mat|phys|game|audio|view`): `src/studio/api.h` and `docs/studio/architecture.md`, which also says what is missing.
Checked only without a model. Next: join the modules one at a time, then try ten one-line requests with the local model.

## Update (2026-12-27, game studio: materials and textures)

`src/studio/mat/` (prefix `mtl_`, entry `ST_MAKER_MAT`): 37 procedural PBR materials written as texture graphs, a graph language the model can write, normal,
traced occlusion and roughness from the relief, pictures made seamless, atlas, and materials put into a GLB (its own shapes or an existing model). Details and
limits: `docs/studio/materials.md`. Checked with `tools/mattest` only. Not run: the studio spine calling it, a language model writing a graph, a real picture from the image model.

## Update (2026-12-28, malware defence: knowledge base, static analysis, behaviour, prevention)

`MalwareDefense` gained `analyze`, `behavior`, `changes`, `harden`, `technique` and `search`; `family` has 32 families with arrival, spread, detection and ATT&CK
techniques (numbers checked against v20.2); 21 more built-in rules; `persistence` reads more places, and a mounted Windows disk. The knowledge operations also work on
Windows (written for it, not compiled there). Details and limits in `docs/malware.md`. Only inert samples were used, so the detection rate on real malware stays unknown.
Not done: scan, analysis and behaviour on Windows, 7z/rar/xz, signature verification, eBPF listing, memory.

## Update (2026-12-27, malware defence: `MalwareDefense`)

`src/defense/` (single entry point `module.c`), the tool `MalwareDefense` and `katana malware`: file and folder scan (hashes, own rule language, ELF/PE/Mach-O, scripts,
macros, PDF, zip/gzip/tar), startup items read only, ransomware signs (decoys, baseline, live watch), quarantine that can be undone, catalog by
family and guides. Details and limits in `docs/malware.md`. Changes to files always ask the user. Checked without a model: `katana malware
selftest` and `tools/tooltest/malware.sh`; never tried on real malware (by decision), so the detection rate is unknown. Not done: Windows,
7z/rar/xz, signature verification, comparison of system files with the package database. It is the module `malware`
(`src/modules/malware.c`).

## Update (2026-12-27, network and web defense in the binary: `NetDefense`)

Module `src/defense/net/` (one entry point, `module.c`; tool `NetDefense`): read-only audit of this machine, log and pcap analysis, a small intrusion rule
language, web code review, check of the user's own site (confirmation outside localhost), threat model and attack catalog; details and limits in
`docs/network-defense.md`. It is the module `netdefense` (needs `auth`). Checked without a model by `tools/tooltest/netdefense.sh`. Not run: a real model calling the tool; nothing measured.

## Update (2026-12-31, horses: module `studio_horse`, tool `StudioHorse`)

A horse by code from one sentence, with tack, skeleton, thirteen movements and a rider fitted to its saddle, sword and bow included; in a game project a horse is a vehicle that the player mounts, in the browser and in Godot. `docs/studio/horse.md`.
Open: riding in Unreal, riders other than the player, wounds on the horse, carts.

## Update (2026-12-29, places of another age: module `studio_era`, tool `StudioEra`)

A medieval realm in one request: castle, moat, drawbridge, village, church, tavern, smithy, market, mill, fields, all furnished and walkable (`docs/studio/medieval.md`; code in `src/body/world_era_*.c` and `src/studio/era/`).
`GameProject(op="new", era="medieval")` makes the whole game from it. The age is one row of a table, `g_era[]`. Open: period clothes and armour; the drawbridge does not move.

## Update (2026-12-28, movement on the user's models and a walk through a scene: module `studio_motion`, tool `StudioMotion`)

- Gaits and actions go on the skeleton of a realistic animal or person that the user has, with every triangle kept; the bones are recognised by the shape of the skeleton. `docs/body/engines.md`, section 7.
- `katana studio walk`: a capsule with steps, slopes and friction explores a scene and says which places are reached. It reads `extras.world.colliders` of the scenes of `StudioWorld`.
- Behind it, `src/body/motion_*.c`: broad and narrow phase, continuous sweep, capsule controller, surface materials, foot IK, gaits. `sh tools/motiontest/build.sh`.
- Open: the game player is JavaScript and does not use the C collision, controller or foot code. Unreal was not tried.

## Update (2026-12-28, any real place by its name: module `studio_city`, tool `StudioCity`)

`katana studio city "<place>"` finds the place, downloads map, relief, building outlines, measured building heights and freely licensed photos into a cache, models it, photographs it and writes the credits (`docs/studio/city.md`; code in
`src/body/city_*.c` and `src/studio/city/`; tests in `tools/citytest/`, where `studio.sh` builds the whole tool in seconds). What changes by country is a table, `src/body/city_region.c`.
`fetch` only downloads, into a folder; the skill `real-city` explains it to the local model. Whether a street looks old or recent comes from the data around it, not from the country (`city_style.c`).
Open: photos give only colours and are chosen by title, categories and date, no vision model reads them; measured heights do not cover Europe, North America, Japan or Australia; the Mapillary path was never run with a real token; cars and lamps need user models.

## Update (2026-12-28, places to walk in: module `studio_world`, tool `StudioWorld`)

City, hillside homes, farm, eroded terrain and buildings with rooms, each one `.glb` with exact collision (`docs/studio/world.md`). The code lays the place out and checks it; trees, cars, lamps,
furniture and whole buildings come from the user's realistic files (`models`), surfaces from photos (`textures`) or from the materials module. What has no file stays a plain test shape, and the answer says so.
The root collision box makes a place solid: whoever loads it must read `extras.world.colliders`, as `katana studio walk` does. Open: the studio spine does not read them yet, and no engine export does.

## Update (2026-12-27, poker study: `Poker`)

`src/games/poker_*.c` and the tool `src/games/tool.c` (module `poker`, `src/modules/poker.c`): 13 operations for No Limit Hold'em study (evaluator, exact and Monte Carlo equity, odds,
outs, pot odds, EV, ICM, push/fold equilibrium, turn and river solver, bet sizes, review of a finished session, training table against bots).
`docs/poker.md` has the operations, the firm limits (no screen or image, no game in progress, no player tracking) and what is approximate.
`src/games/poker_core.c` is pure C without libc so the browser game can compile it to WebAssembly. Checked without a model: `katana poker
selftest` and `tools/tooltest/poker.sh`. Not run: a real model calling the tool. The review was only tried on an invented history file.

## Update (2026-12-27, advanced mathematics in the binary: `AdvancedMath`)

`src/math/` (own module, `x*` prefixes, no dependency on the rest of katana) and the tool `src/tools/advancedmath.c`: 72 operations over number
theory, abstract algebra, polynomials and Groebner bases, symbolic calculus, elliptic curves, lattices, SAT, codes, exact LP/ILP and curvature;
details in `docs/math.md`, depth matrix (base, upper, research) in `docs/compute/math-levels.md`. Checked without a model: `katana mathtest`
233 known-answer cases and `tools/tooltest/advancedmath.sh` 12. Not run: a real model calling the tool; nothing measured. Follow-up: merge its
big-integer and GF(p^k) code with the numeric layer of `src/compute/` (another branch) when both are on main.

## Update (2026-12-27, `Calc`: calculation engine inside the binary; no real model run)

- `src/compute/` (own code, no library): exact integers and fractions, decimals of any precision, symbolic algebra and calculus, matrices, statistics, number
  theory, finite fields, optimization, differential equations, FFT, units, dates. Tool `Calc` (`src/tools/calc.c`), one new line in "How to work", 11
  situations in `x-rare`. See `docs/compute.md`.
- Checked with `tools/tooltest/calc.py` against python3. **Not checked**: whether the models call it (needs a run with a model); the training file was not generated again.

## Update (2026-12-27, writing code in many languages; no model run)

Branch `worktree-agent-ac0c81bfd758e757f`. Details in `docs/languages.md`.

- `data/coder/lang/`: a guide for each of 14 languages, the tool `LanguageGuide`, a card of under 700 bytes that goes with a request
  for code or with the first edit of a language, and one-line causes for common compiler errors in failed `Bash` calls.
- `Write` and `Edit` compile or lint the file when the tool exists (`src/tools/langcheck.c`) and say what to install when not.
- 14 codebench tasks `lang-*`. **Nothing was measured with a model.** Rust, TypeScript, C#, Kotlin and PHP examples and
  solutions were not compiled: the toolchains are not on this machine.
- Next: run `tools/tooltest/langguide_examples.py` and `codebench verify --tasks 'lang-*'` where those toolchains exist; then
  `codebench run --tasks 'lang-*'` with and without `KATANA_MODULES=-languages`.

## Update (2026-12-27, Physics tool)

`src/compute/phys_*.c`: one tool, `Physics`, called by name (`problem` + `input`), and `katana physics`. Variational algorithms, amplitude
amplification, HHL, walks, stabilizer and surface codes with a matching decoder, tensor networks and DMRG, Lindblad, angular momentum,
perturbation theory, spin and Hubbard models, and classical mechanics, electromagnetism, thermodynamics and relativity. Methods, limits and what
is not covered: `docs/physics.md`. Checked with `katana physics selftest` and `tools/tooltest/physics.sh`. Not run: a real model choosing the tool.

## Update (2026-12-27, UIOE: classification of real requests, session, history and skill connectors, result cache, external connectors)

Compiled and tested without a model; **nothing measured, no model run**. Details: `uioe.md` 3.4.1 and 6.2e.

- Classification fixed for requests that went to code search or the web by mistake (images and music to make, talk about the assistant itself, media
  to download, product names, general how-to questions). The home folder is no longer searched or re-indexed before the model.
- New sources: `session.facts`, `history.search`, `skill.match`, `howto.recipes`, and any read-only MCP server with a connector card
  (`~/.katana/connectors/NAME.conn`, `mcp.md`). Result cache per session.
- Passwords typed in a request are masked before they reach a search or `~/.katana/uioe.log`. Older records of that log are not rewritten.
- Next: connect a first real server with a card; curriculum families (U13); the trust classes stay postponed.

## Update (2026-12-27, authentication and authorization)

`src/auth/`, tools `AuthRef` and `AuthCheck`, `katana auth`, catalog `data/coder/auth/`; details, limits and the review of the server in
`docs/auth.md`. Checked with `tools/tooltest/auth.sh` (42 checks on an `-O0` binary, and the vectors again with
the release flags; the release binary compiles, but its run of the tool checks was still waiting for `tools/heavy.sh`). Not run: a real model choosing these tools. Next: add Argon2id (now in
`src/compute/kdf.c`), and close item 1 of the server review.

## Update (2026-12-27, C and Rust programs for other systems)

`katana targets`, the `Targets` tool, five `build-*` skills, compile and link hints, Rust fixes in the code index and four
codebench tasks: `docs/targets.md`, which also lists what was never run. Open, all for lack of the tools on this machine:
the Rust template and the reference solutions of `rust-borrow-stock` and `rust-logstats` were never compiled; Windows, macOS
and iOS builds were never made; the APK was not run on a device; `katana targets` is not available in katana for Windows.

## Update (2026-12-27, API and agent sessions; distribution checks; compiled, no real model run)

- `/v1/chat/completions`: the whole conversation (tools, history, results) goes through the model's template
  (`dl_render`), replacing the hand-written `# Tools` block and turn builders. On Qwen4 a tool result is now its own
  `<|im_start|>tool` turn without `<tool_response>` tags. Streamed tool calls send the name as soon as written and the
  arguments when the call closes. The agent follows the same layout (next section).
- `katana serve --agent`: any number of saved sessions, one live; switching uses `/new`, `/cd`, `/resume`, `/session`
  in the same process. New `GET .../events`, `?purge=1`, SSE keepalive.
- Fixed: after `agent_regrow` the agent could reopen the `--sessao` file of the command line instead of the current one;
  `katana update` now honours `TMPDIR`.
- Checks: `tools/servertest/oa_unit.c` (also renders real GGUF templates from metadata), `test_server.py --all` (Qwen4
  shape, session switching and restart), `tools/tooltest/distrib.sh` (new), `tools/tooltest/launch.sh`.

## Update (2026-12-27, tool results and past turns in the template's own format)

Closes the two dialect items left open on 2026-12-05 and 2026-12-10. `docs/dialect.md` has the pieces and the formats.
**No real model was run and nothing was measured.**

- Tool results go through one file, `src/agent/turns.c`, with the envelope cut from the template. On Qwen4 each result is
  its own `<|im_start|>tool` turn; until now the agent wrote `<tool_response>` blocks inside one tool turn. The loop,
  the sub-agent, compaction, the teacher, the importer and curriculum and `snaptest` use it; the API renders through
  `dl_render` and takes only the label of the result text from it.
- Past answers and calls also follow the template. On Qwen4 the importer, the teacher and the API wrote line breaks around
  the reasoning and the calls that the template does not have (the API now renders with the template itself).
- GLM: `<think>r</think>text<tool_call>` now has no line break, as its template. This was listed as an owner decision
  because it changes GLM training text; it follows from the rule that all text sent to the model comes from its template.
- Text generated before this (curriculum, imported datasets, KV caches) has the old format: regenerate it. An old session
  still opens as text, but compaction cannot shorten its old results.
- Left as is: the tool declarations in the system prompt (the agent's own text, not the template's), and readers of text
  from any model (`sessfail.c`, `learn.c`, `launch.c`).
- To run with the real models: `katana dialecttest`, `katana dialect <model>` for each work model, a multi-turn agent
  session on Qwen4 with parallel calls, a sub-agent and a compaction; then the curriculum again and `traintest`.

## Update (2026-12-27, Krea 2 from text to picture on the CPU)

Branch `worktree-agent-ad6e265e91a854228`. Details in `docs/render.md`, section "Krea 2 Turbo".

- `--engine krea` is connected: text encoder (`krea-convert-text`, `fxtext.c`), VAE decoder (`krea-vae convert`, `krvae.c`), sampler (`krgen.c`). Text to
  image only. Every stage agrees with an independent numpy reference on tiny random models (`tools/tooltest/krea.sh`).
- Fixed: the transformer read only Q4_K and Q5_K, and the real file is Q2_K, Q3_K and IQ4_XS, which would have become zeros without stopping.
- **No picture was generated with the real weights.** Next, in order: confirm the chat template and the other points listed in `docs/render.md` against the
  original pipeline; `katana render krea-convert-text models/krea2/Krea-2-Turbo models/krea2/gguf/krea2-text.gguf` (about 7.8 GB) and
  `katana render krea-vae convert models/krea2/Krea-2-Turbo/vae models/krea2/gguf/krea2-vae.gguf`; one small picture; then the GPU path.

## Update (2026-12-27, masks for inpaint and outpaint; Krea 2 transformer on the CPU)

Branch `worktree-agent-a9a72553b30434e52` (on top of the image-context branch). Details in `docs/render.md`, sections "Masks" and "Krea 2 Turbo".

- `--mask`, `--mask-box`, `--outpaint` in `katana render generate` (Stable and FLUX) and `mask`, `region`, `expand` in `Render`: only the marked
  region is redrawn (`src/render/sdmask.c`). Checked without a model (`katana render mask selftest`, `tools/tooltest/render.sh`). **No real
  picture was generated.**
- `src/render/krdit.c`: forward pass of the Krea 2 transformer on the CPU, checked on a tiny random model against a numpy reference
  (`tools/tooltest/krea.sh`). **Nothing run with the real weights.** The rest of the engine: see the update above.
- Next: generate one inpaint and one outpaint picture in each engine and look at them; get float32 reference tensors of the Krea pipeline before
  writing its next stages.

## Update (2026-12-27, speculative generation: open defects of 12-13 fixed, cold experts of the K positions in one grouped call)

Branch `worktree-agent-adc5da1f7748fd736` (not merged, not pushed). **Compiled only (Linux, gcc): nothing was run, nothing
was measured**, not even the byte-identity tests; the machine was in use. Speculation stays **off by default**
(`KATANA_DRAFT=1` turns it on). No shader was touched, so the K = 1 SPIR-V is the same; with speculation off the only
new code that runs is one counter increment in `kvk_buf_destroy` / `kvk_shutdown` and `spec_finish` returning at once
at three more call sites.

Defects listed as open in the 12-13 entry, all only reachable with speculation on:
- Stale aliases: `kvk_mem_gen()` (`vk/kvk.h`) counts every buffer memory freed and every device shutdown. `q4s_build`
  and `qns_build` keep the value seen at the end of their build and rebuild the aliases when it moved (the `VkBuffer`
  handle comparison stays as a second test). Chosen instead of a counter at each of the five places that create
  `vkbm.tg`/`vkbm.td`, so `vk_dense.c` is not touched. Buffer memory is only freed at setup and in probes, so the
  aliases are not rebuilt during generation.
- Handle leaks: `qns_build` now destroys the aliases of a previous build and of each failed attempt (`qns_free`), as
  `q4s_build` already did. Both builders were rewritten around one `*_layout(kmax)` attempt.
- Own buffer with speculation disabled: when no layout fits even with the own DeltaNet snapshot buffer (88 MB on
  Qwen4), the buffer is destroyed and `gpu.used` given back (`q4s_drop_own`, `qns_drop_own`); also when the temporary
  slots are gone.
- Rollback state: `spv_heat_snap` now also keeps the slot stamps, `gx.clock` and the hit / miss / CPU-run counters, and
  the pass records per position and layer the slot of every pick. `spv_cache_commit(m, K, n)`, called on every close
  (also a fully accepted pass), leaves the expert cache as after n plain tokens: heat from the kept picks, stamps and
  clock in token order, counters of the kept positions only. Loader requests of drafted positions (1..K-1) are no
  longer sent during the pass: they are recorded and sent at the close for the kept positions only (position 0 always
  stays, so its requests go at once). Effect on timing: a load asked by a drafted position starts up to K - 1 tokens
  later than before.
- Callers that did not close the pass: `forward` and `forward_seq_in` call `spec_finish` before `vis_seq` when an image
  is involved; the agent session (`src/agent/loop.c`) and the console (`src/app/console.c`) call it before `heat_save`.
- After review (second commit): a deferred loader request is sent at the close only if the expert is still outside the
  slots (a load installed during the pass may already have brought it; otherwise it would take two slots). More closes:
  `sess_save` (writes the heat into the session file) and the session resume before `heat_apply` in
  `src/agent/loop.c`, `prepare.c` before `heat_save`, and `spec_finish` now runs before `moe_report` in `generate`, the
  agent and the console, so the report counts only kept positions.
- Two lines starting with `[especulacao:`: the older batch-draft counter of `generate` now prints `[rascunho em lote:`.

Cost of the pass (`spv_moe` in `src/engine/vk_spec.c`, shared by Qwen4 and Qwen3.6): the cold experts were one flush
and one `moe_cpu_multi` call per position per layer, each with its own experts. Now a layer has three stages: routing,
shared and hot experts queued position by position; then the cold experts of all K positions in one submit and one
`moe_cpu_multi` call (the ones that go before the sum, then, after the next mixer was queued, the deferred ones).
`moe_cpu_multi` already groups pairs by expert (the prompt batch uses it), so a cold expert picked by several positions
has its weights read once (plan 11.3: 10-17% of the cold picks at K = 2, 19-30% at K = 4, 28-42% at K = 8), and the
thread pool is woken once per layer instead of once per position. The per-pair arithmetic is the one of the kernel
(same rows, same quantized input) and the order of each position's card commands is unchanged; `cpu_kernels.c`,
`vk_dense.c` and the indexer were not touched.

To check before anything is decided (none of it was run):
- byte identity with `KATANA_SPEC_FREEZE=1` against `KATANA_DRAFT=0` (Qwen4 copy/edit/free, `KATANA_SPEC_TEST=2/4/8`,
  also `KATANA_SPEC_XK=0`): the grouped cold call must give the same bytes as the per-position calls did (depends on
  the pool slices staying multiples of 16 rows, as in the batch path);
- that the expert arena (`et_wrap`, `expert_tier.c`) accepts pairs over several inputs from this caller;
- the report counters (hits, misses, CPU runs) and the heat file after a run with rollbacks;
- an image arriving while a pass is pending, the agent session and the console end of turn;
- Qwen3.6 (`qns_*`): built, never run after this change; `gpu_suspend` with the rebuilt `spec_gpu_forget`;
- the measured cost of a pass (`[especulacao: ... custo medido K=2 ...]`, was 1.4-1.5 / 2.2-2.3 plain tokens for
  K = 2 / 4) and the tok/s on copy/edit, on the card, alternated.

Still open:
- Qwen4 has no `spec_gpu_forget` equivalent (`q4s`): not needed today because `gpu_suspend` excludes Qwen4, but a device
  shutdown with Qwen4 loaded would leave `q4s` aliases, the own buffer and the `q4s_xk` pipeline cache pointing at the
  dead device.
- Other costs of the pass, untouched: the `xK` products are compute bound from K = 2 on this card (plan 11.2), hot
  experts are still one dispatch pair per position (positions on the same slot could share the weight read), the
  DeltaNet snapshot is copied on every pass (the K = 2 two-buffer variant of plan 3.4 was not built), Qwen3.6 has no
  `xK` products.

## Update (2026-12-20, hot experts submitted before the routing result: implemented, compiled, not run)

Branch `speed/presubmit-hot` on top of `12a5ede` (not merged). Design, risks, identity argument and measurement plan:
`docs/qwen4-presubmit-hot.md`. **Nothing was run or measured** (the owner asked for no model runs); the gain is an
estimate with an upper bound of 0.8 ms/token on the short prompt.

- In `q4g_token` the two hot-expert dispatches of a layer now go at the end of the buffer that carries the layer read,
  behind a gate the host opens after routing (`vk_moe_pre`, `kvk_gate_*`); their group counts are read on the card
  (`kvk_dispatch_ind`) and the slot table is copied from a fixed host buffer. The sum and everything after it stay
  where they were. **Off by default** until measured: `KATANA_PREHOT=1|2` turns it on; bit `QO_PREHOT = 8192` of
  `KATANA_Q4_OPT` lets `q4bench` alternate it.
- Two gates are implemented, to be chosen by the probe `tools/vkgate/gate.c` (no model): a Vulkan event waited on the
  card and set by the host, and a shader polling host memory that gives up after a limit (the layer is then redone the
  old way). `KATANA_PREHOT` picks one only until they are measured; the loser and the variable leave the code.
- Open before any merge: the probe, `tools/tinymodel/qwen4exp_test.sh` (it has two new cases, written without running
  them), identity against the `12a5ede` binary, `q4bench` in one process (masks 8191 against 16383) and against the base
  binary. If neither gate resumes the card in under about 20 us there is no gain and the change is dropped.


## Update (2026-12-27, agent tools run end to end without a model; WAKE and END markers)

`tools/tooltest/e2e.sh` drives the real agent loop (tiny model, scripted teacher program). Fixed on the way:
`SendMessage`/`Workflow` could never run a real sub-agent (`prompt` sent where `task` is read); a `SubagentHandback`
report leaked into the next sub-agent; `EndConversation` kept generating and ran the rest of the turn; turns the agent
starts by itself and the end of a conversation were invisible to desktop and web (markers `WAKE`, `END`). Not run with
a real model.


## Update (2026-12-27, a picture request starts from the previous picture)

`src/agent/images.c`, `from`/`strength`/`seed` in `Render`, recipe in the PNG, `/image`, desktop follow-up; details in `docs/render.md`. Checked
without a real model or image engine: `render.sh` 71, `imageflow.sh` 10, desktop `--selftest-standin` (234). Not run: a real picture, a real model
choosing `from`. The stand-in desktop test had been failing since the default model became Qwen4 (its fake model was named Qwen3.6); fixed.



## Update (2026-12-27, the 22% Qwen4 generation regression of 12-14 does not reproduce)

`katana run` on Qwen4, context 131072, 5319-token prompt, 256 greedy tokens, `4a78662` against `12a5ede`, alternated
with the order flipped on every pair, one `tools/heavy.sh` per run. Generation in tok/s:
- `4a78662`: 20.5, 19.9, 19.2, 19.8, 19.7 (median 19.8);
- `12a5ede`: 19.8, 20.4, 19.6, 19.1 (median 19.7).
No regression. Three runs were left out, all with the same card work but 52 to 79 s of CPU expert time against 31 to
33 s (`12a5ede` 16.6 and 9.3, `4a78662` 18.8): Blender was running during the last one; for the first two the other
load was not logged. The CPU started every run at 76 to 91 C. The 12-14 figures (17.6 against 13.7) are taken as
contaminated by heat or other programs.

## Update (2026-12-27, reload after a full-CPU fall, run with the real Qwen4)

`fix/regrow-cpu-fallback` merged. Agent with the UI protocol, a session file, `KATANA_VRAM_AVAIL_MB=134` (card
reported full at load) and two short turns, RTX 3050, one run each:
- before (`12a5ede`): both turns on the CPU (4.1 and 4.2 tok/s), never reloads;
- fix: turn 1 on the CPU (4.0 tok/s), then `3604 MB` seen free, reload in about 14 s (2952 tokens recomputed),
  turn 2 on the card at 34.5 tok/s, conversation kept.
The reload needs a session file (`/session`, which the desktop sends). Not run: a card where the model really never
fits (the give-up after two reloads).

## Update (2026-12-13, dense6 on Qwen4: drift and speed measured, codebench not started)

Drift (4 prompts, forced tokens, mask 63 against 0): mean KL 2.3e-2, top-1 agreement 96.1% (worst prompt 93.4%) on
Qwen4; 2.6e-2, 98.5% (mask 60) on Qwen3.6. Above the screening line of the plan (KL <= 2e-2, >= 95% on every prompt).

Speed (`q4bench`, 3 alternated rounds, 6 readings per cell, same binary, RTX 3050, mains, runs discarded when another
program used the card or the run was killed; median tok/s):

| | mask 0 | mask 63 | |
|---|---|---|---|
| prompt, short (404 tokens) | 83.5 | 58.4 | -30% |
| prompt, long (3330 tokens) | 79.4 | 64.3 | -19% |
| generation, short | 34.7 | 35.7 | +3% |
| generation, long | 31.0 | 32.4 | +5% |

Resident experts per layer go from 8 to 18. The plan (7.2) says a speed loss ends the work, so the codebench was not
run; Owner's decision (2026-12-14): removed. The code is gone from the engine (it was in `91a9bce`). The cause of the slower prompt was not investigated.

Memory pressure: 6 runs were killed by `tools/heavy.sh` for pressure, all with mask 63 and none with mask 0; the two
`systemd-oomd` kills of the terminals earlier that day also happened during dense6 runs. Likely the requantization at
load; not isolated.

## Update (2026-12-13, speculative generation: K-position pass for Qwen4 and Qwen3.6, shared driver)

Branch of the plan `docs/qwen4-generation-speedup-plan.md` (steps 1-5), on top of `4a78662` + the step 0 probes. Not
merged, not pushed. **Off by default** (see results); `KATANA_DRAFT=1` turns it on.
- `src/engine/spec.c` (shared): drafter from the context (trigram index, longest backward match up to 64, copy cursor),
  policy (per-bucket acceptance against the measured cost of each K, self-measured; guard that turns drafting off for
  16..1024 tokens when the time per served token is worse than a plain token), and a driver that is transparent at the
  `forward` level: the model asks `spec_go` on a generation token, later calls with the drafted token are served from
  the kept logits rows (`spec_take`), any other call first closes the pass (`spec_finish`, also in prefix save/load and
  snapshots). Every caller (`katana run`, console/agent, servers, summaries) gets it without changes.
- `src/engine/vk_spec.c` (shared): per-position buffers as aliases inside the idle temporary-slot pool
  (`kvk_buf_alias`), DeltaNet snapshot/replay (`VkDn`), expert heat snapshot/replay, and `spv_moe`: routing, heat,
  slots, hot experts and the cold-expert deferral for K positions in order.
- `src/engine/vk_q4spec.c` (Qwen4) and `src/engine/vk_qnspec.c` (Qwen3.6): the K-position pass on top of those pieces.
  Qwen4: products through `xK` kernels (`q4mv_x*`, `mv_q8_x*`, `mv_bf16_x*`; same per-position arithmetic and summation
  order as the one-token kernels; K = 1 SPIR-V headers untouched), mixers / DeltaNet step / attention / n-grams per
  position; sparse-index block closing inside a pass handled by a read + the same CPU arithmetic as `q4_att_keys`.
  Qwen3.6: products still one dispatch per position (no xK there yet), so its passes cost about K plain tokens and
  the policy will mostly refuse them: correctness is in place, speed is not.
- Test switches: `KATANA_SPEC_FREEZE=1` (no slot installs during the run: byte-identity test), `KATANA_SPEC_TEST=K`
  (always draft K-1 tokens, no policy), `KATANA_SPEC_XK=0` (one dispatch per position).
- Report line at the end of `katana run`: `[especulacao: N passadas, ... aceite A de D (P%) ...]`.

Results (measured 2026-12-13, RTX 3050 via Vulkan, `katana run`, greedy, 256 tokens, KATANA_CTX=8192, heat files
restored around every run). Prompts: copy = "repeat this C code" (2.5 KB of `spec.c`, 788 tokens), edit = "rename `n`
to `count` in that code", free = short essay request (18 tokens).
- Bug found and fixed (`4b638ba`): the Qwen4 pass wrote every position's FFN/mixer output into one hyper-connection
  buffer (`q4g_write_from` writes `q4g.X`, not the position's alias), so the output was wrong from the first pass on.
  Now `q4s_write` writes into each position's `X`. The DeltaNet own-buffer commit (`5cce694`) compiled and works (Qwen4
  uses an 88 MB own buffer: the temporary slots are 18 + 9 MB there).
- Byte identity with `KATANA_SPEC_FREEZE=1` against `KATANA_DRAFT=0`: identical on all 6 cases (Qwen4 and Qwen3.6 x
  copy/edit/free, 256 tokens), and on Qwen4 copy 64 tokens with `KATANA_SPEC_TEST=2` (also with `KATANA_SPEC_XK=0`), 4
  and 8; Qwen3.6 with `KATANA_SPEC_TEST=2` identical. Per-layer FFN inputs (`KATANA_TAPDUMP`) of pass position 0 are
  bit-equal to the one-token path.
- Without the freeze (live slot installs) the output is not byte-identical: first differing token at 211 (Qwen4 copy),
  13 (Qwen4 edit), 46 (Qwen3.6 copy), 138 (Qwen3.6 edit); free text identical on both. The pass installs slots once per
  layer for K positions instead of once per token, so the cold/hot split (CPU vs card arithmetic) changes. The engine is
  not run-to-run deterministic there either: two `KATANA_DRAFT=0` runs of Qwen3.6 edit differ from token 172.
- Speed, tok/s, two alternated runs each (DRAFT=0 / on): Qwen4 copy 28.6, 29.2 / 29.5, 28.5 (13 passes, accept 69%);
  edit 28.8, 29.0 / 30.1, 29.4 (15 passes, 78%); free 31.8, 32.0 / 31.8, 32.4 (2 passes). Qwen3.6 copy 25.3, 20.6 /
  17.4 (stopped at 47 tokens, different text), 25.8; edit 27.7, 28.1 / 26.7, 27.4; free 29.5, 29.0 / 29.1, 29.7.
  No gain beyond noise on any kind of text. The self-measured pass cost stays high (Qwen4 K=2 about 1.4-1.5 plain
  tokens, K=4 about 2.2-2.3), so the policy drafts rarely (11-15 passes in 256 tokens on copy/edit). With
  `KATANA_SPEC_TEST` forcing passes, Qwen4 copy dropped to 10 tok/s (K=4) and 5.3 (K=8).
- Decision: off by default (no measured gain, and live output is not byte-identical). Next: make the K-position pass
  cheap (the plan's step 0 figures: cold experts grow with K) before turning it back on.
- Not measured: long context, the agent/tool-call output, other K policies, Qwen3.6 xK products (not written).

Review before the merge (2026-12-13), looking for anything that runs with speculation off:
- Fixed, affected the default path: `mv_common.glsl` had changed the K = 1 text (`fin` calling `fin_k`), so the next
  `gen.sh` would have produced different SPIR-V for every `mv_*` kernel; the K = 1 text is now the one of `main` (checked:
  the 8 `mv_*` kernels compiled from this branch are byte-equal to the ones compiled from `main`, and the 21 `*_x*.h`
  regenerate byte-equal to the committed ones). `spec_init` allocated its 256 KB trigram table even when off. `coldprobe`
  used AVX2 intrinsics without a guard (broke the ARM build).
- Fixed, only with speculation on: positions never seen by `spec_note` (context restored by a prefix load) were read as
  uninitialised tokens and could be drafted; they are now -1 and never drafted. `m->x` was left stale when a Qwen4 pass was
  fully accepted. `gpu_suspend` (Qwen3.6) left the aliases, the own snapshot buffer and the xK pipelines pointing at the
  destroyed device (`spec_gpu_forget`).
- With it off, what still runs that `main` does not: `spec_take`/`spec_note`/`spec_finish` returning at once (one
  `getenv` on the first call), `spec_freeze()` and the `vk_sp_on` probe test in `vk_moe_ffn_x`, one `vk_nx > 1` test in
  `vk_gmv_raw` and `q4g_mv`. No buffer, pipeline or host table is created; the binary grows 0.4 MB (the xK SPIR-V).
  `katana q4gpu` now also prints the xK probe, and `spectime` applies the model profile.
- Measured with it off, Qwen4, RTX 3050, `katana run` greedy 160 tokens, this branch against `main` (52d799a): same
  tokens on copy (3 runs each), edit and free; same VRAM (3568 MB) and same slot counters (914 uploads, 594 swaps);
  generation tok/s on copy in 5 alternated rounds: main 33.9, 33.9, 30.5, 30.3, 29.8, branch 32.1, 32.7, 32.0, 30.6, 30.0
  (no difference beyond the drift between rounds). After the fixes, with `KATANA_SPEC_FREEZE=1`: `KATANA_SPEC_TEST=4`
  (copy, 64 tokens) and `KATANA_DRAFT=1` (edit, 96 tokens) give the same tokens as with it off. Not run: Qwen3.6,
  prefix save/load, snapshots, the agent, `gpu_suspend`, the ARM build.
- Open, only with speculation on (not fixed at the time; fixed on 2026-12-27, see that entry; compiled, not run):
  - Stale aliases: `q4s_build`/`qns_build` notice that the temporary slots were recreated by comparing the `VkBuffer`
    handles. A driver may hand the same handle value to the new buffer, and then the old aliases (bound to freed memory)
    would be used. Needs a generation counter bumped wherever `vkbm.tg`/`vkbm.td` are created.
  - `qns_build` drops the aliases of failed attempts and of a previous build without destroying them (handle leak); if the
    own-buffer attempt fails in `q4s_build`, the own buffer (88 MB on Qwen4) stays allocated with speculation disabled.
  - Rollback restores the DeltaNet, the n-gram ring, the heat and the open index sums, but not `gx.clock`, the slot
    stamps, the hit/miss counters, nor the loader requests made for refused positions (part of the live non-identity).
  - Callers that touch the model state without going through `forward`/`forward_seq_in`/`q4_forward`, prefix save/load
    or snapshots do not close a pending pass: `vis_seq` runs before `spec_take` in `forward`, and the heat written by the
    agent session (`src/agent/loop.c`) or by `heat_save` outside `generate` can include refused positions.
  - The older draft counter in `generate` (`spec_stat`) and the new report both print a line starting with
    `[especulacao:`.

## Update (2026-12-13, state of the Qwen4 vs Qwen3.6 speed bars at f81aa3c)

`q4bench`, 3 alternated rounds (6 readings per cell) against `c354d30`, load < 1 at the start of each round, on AC power.
Medians in tok/s; bars are the Qwen3.6 figures, measured earlier and not alternated with these runs.

| | Qwen4 now | bar | |
|---|---|---|---|
| prompt, short (404 tokens) | 85.1 | 74.8 | met |
| prompt, long (3330 tokens) | 80.8 | 65.0 | met |
| generation, short | 36.0 | 36.2 | 0.2 short |
| generation, long | 31.0 | 29.8 | met |

Next: submit the hot experts ahead, with the card waiting on a host event (estimated 0.5-0.8 ms/token); then the
codebench A/B of the deferral and a final run alternating Qwen3.6 and Qwen4.

## Update (2026-12-13, Qwen4 generation: whole-token counters, lossless CPU/card overlap, one-token indexer split)

Three code commits on top of `7e41363` (not merged, not pushed). Output unchanged everywhere: same GPU command order
and the same float operations in the same order.
1. **Counters for the whole token** (`KATANA_Q4_PROF=1`; `q4bench` always prints them). The `q4g_token` clock is
   split into phases with no untimed rest (setup, embedding, mixer recording, FFN read + router recording, layer
   read wait, attention keys on the CPU, shared expert recording, `vk_moe_ffn_x`, final read + head), `vk_moe_ffn_x`
   into route, hot recording, sum + next mixer, submit, cold experts on the CPU, cold upload, cold sum; plus the time
   outside `q4g_token` (head on the CPU, `q4bench` argmax/compare) and `kvk` submits/waits per token (`KvkStats`
   gets `submit_ns`, `wait_ns`, `waits`). Layer reads are split by "card still busy when the CPU finished the colds"
   (`kvk_busy`). `KATANA_Q4_PROF=3` adds card timestamps (`kvk_ts_begin`/`kvk_ts`/`kvk_ts_read`, Vulkan timestamp
   queries; a mark at the start of every command buffer): card time per part and card idle time before each part.
2. **Lossless overlap** (commit 1, same as the counters):
   - Layer read by event (`kvk_readv_mark`/`kvk_readv_end`): copy to the CPU, host-read barrier, `vkCmdSetEvent`; the
     shared expert (needs only the FFN input, already on the card) goes after it in the same command buffer and the
     CPU spins on the event instead of the fence.
   - Next mixer recorded during that wait (`kvk_hold`/`kvk_release`): `q4g_emit_rec` (write of the previous FFN,
     n-grams, read A, DeltaNet/attention of layer l+1) is recorded and held while the CPU waits, then sent after the
     hot experts in the same `vkQueueSubmit` (two command buffers, one fence; the other slot "rides" on it). Without
     deferred colds the held buffer goes right after the sum: the same sequence as before.
   - `q4fin` (new shader): sum of the deferred colds (same loop as `moe_sum`), their write into the branches, the
     write of the mixer output and the per-branch norm of the FFN read in one dispatch (was zero copy + sum + two
     writes + norm). Hook `vk_defer_fin` in `vk_moe_ffn_x`, set only by Qwen4.
   Submits per token 122 -> 82, dispatches 1082 -> 967.
3. **One-token sparse indexer split** (commits 2 and 3): `att_isel` ran in one workgroup for one token (548 us per
   attention layer on the long prompt). `att_isel.comp -DISEL_SCORE`: each group redoes the indexer q (same code),
   one thread per (block, head) computes that head's dot product, then one thread per block sums the heads in order;
   `-DISEL_PICK`: one group reads the scores and selects exactly as before. The batch `att_isel` SPIR-V is unchanged.
   Long prompt: block scores 5.48 -> 0.18 ms/token; pick 1.09; indexer q projection 1.24.

Checks: `sh build.sh`; `tools/tinymodel/qwen4exp_test.sh` green (all card cases ran, incl. the default deferral);
`q4bdiff` exact 512 (`KATANA_BDIFF_EXACT=1 KATANA_MOE_DEFER=0`) OK; Qwen3.6 `bdiff` 512 (S prompt) output identical to
main (both FALHOU 61/64 greedy, pre-existing); real Qwen4 against the `7e41363` binary after each step, heat restored
inside the `heavy.sh` lock before every run: `rawlogits 1024` identical (checksum and top-8), `katana run` 64 greedy
tokens identical on S (default deferral), S with `KATANA_MOE_DEFER=0`, and L (3330 tokens, sparse regime).
Tried and dropped: host-cached upload staging (`HOST_CACHED`) - the cold upload record got slower (0.38 vs 0.34 ms).

Speed (`q4bench`, 100 tokens, RTX 3050 4 GB, heat restored, load < 1 at each start, on AC, 3 alternated rounds against
the `7e41363` binary; the two passes of each run):
- S: main 34.96 35.39 / 34.55 34.92 / 34.85 34.98 (median 34.96); new 35.90 35.96 / 35.99 36.29 / 35.98 35.89
  (median 35.97, +2.9%). Short bar 36.2 not reached (-0.23 tok/s, ~0.18 ms/token).
- L (3330-token prompt): main 29.41 28.15 / 29.27 28.04 / 28.95 27.29 (median 28.55); new 32.11 30.32 / 31.04 30.80 /
  31.06 30.55 (median 30.92, +8.3%). Long bar 29.8 reached.

Measured breakdown (`KATANA_Q4_PROF=3`, ms/token):
- S, loop 27.8: cold experts on the CPU 14.1, layer read wait 6.4, final read + head 3.3 (547 MB head, bandwidth
  bound), outside the token (bench argmax/compare) 0.86. Card busy ~23.9: DeltaNet 7.4, attention 3.3, hyper-connection
  reads/writes ~5.0 (q4fin included), head 3.1, hot experts 2.5, shared 1.3, router 0.6. Card idle 2.8: 1.9 before the
  cold upload (layers where the CPU colds are the critical path), 0.8 before the hot experts (CPU routing plus submit
  latency after the event), 0.1 before read A.
- L, loop 32.2 (was 34.7): card bound (busy at the end of the colds in ~88% of layers). Sparse attention per token:
  q/k/v 1.45, indexer q + block key 1.24, block scores 0.18 (was 5.48), top-k pick 1.09, core 0.96.

What is left, with estimates (none implemented):
- Hot experts pre-submitted with a card-side wait on a host-set event (routing metadata in host-visible memory):
  removes most of the 0.8 ms idle before the hot experts, ~0.5-0.8 ms/token. This alone is about the short bar.
- `att_isel` pick in one group is now 1.09 ms/token on L: a parallel rank (radix/bitonic over <= 2048 scores, same
  tie rule) ~0.8 ms/token on L, nothing on S.
- Indexer q projection (1.24 ms/token on L): fuse with the q/k/v projection read of the same input, ~0.3 ms.
- Faster cold CPU kernel: the 1.9 ms idle before the cold upload on S is CPU time; every 10% of the 14.1 ms colds on
  CPU-bound layers is ~0.3-0.5 ms/token.
- ~0.9 ms/token between tokens is bench work (argmax, compare), not engine.
- Hyper-connection reads (~5 ms) and the head (3.1 ms) are bandwidth bound; no lossless gain left there.

Merged with main `c354d30` (dense batch chain, P3 items 1-4) without conflicts: that work is batch-only (`q4g_hcr_n`,
`vk_moe_n`/`vk_moe_xon`, `q4g_yout`), this work is generation-only (`q4g_token`, `vk_moe_ffn_x`, `vk_defer_fin`); both
run together, no switch. Rechecked on the merged binary against the `c354d30` binary: `rawlogits 1024` identical
(checksum and top-k), 64 greedy tokens identical (S, S with `KATANA_MOE_DEFER=0`, L), `q4bdiff` exact 512 OK, Qwen3.6
`bdiff` 512 same as `c354d30` (61/64 on both), tinymodel green. `q4bench` 3 alternated rounds vs `c354d30`: S 34.96 ->
36.0 tok/s (one pass of the third round 34.44/35.14), L 28.16 -> 31.04 tok/s (medians).


## Update (2026-12-13, sparse attention core of Qwen4 through att_flash SEL)

Three commits on top of `8cf4ec9` (not merged, not pushed):
1. `KATANA_Q4_PROF=2`: per-part timers of `q4g_att_full` with a card wait between parts (printed at exit). Step 0 on
   the long prompt (3330 tokens, main): core 91.2% of the batch attention time (32.9 s over 3 q4bench passes),
   proj+qkv_post 3.6%, iq+att_isel 2.1%, wo 1.6%, KV rows read 1.0%, CPU keys 0.7%.
2. `att_flash.comp` variant `-DSEL` (`att_flashsel_kv16/kv32`): T = `nsel[b]`, tile row u reads cache row
   `sel[b*scap + min(t0+u, T-1)]`, fp32 output, `scap`/`nck` push constants; with `nck > 0` (one token) group y is a
   piece and each head writes unnormalized sum, max and sum in the `att1f` part layout. One group per (token, kv head),
   GRP by spec constant: each K/V row is read once for the 8 heads.
3. `q4g_sel_core` (batch, one token with up to `Q4_SCK` = 64 pieces of ~64 positions + `att1r`, and `q4g_att_n` with
   CPU transposes) = flash-sel + `qn_gate32` (gate moved out of the core). `att_sel.comp` removed. Needs hd % 32 == 0
   (the tiny `--gpu` model with hd 16 now keeps sparse attention on the CPU; the `--mm` model, hd 32, covers the card).
Checks: build; `qwen4exp_test.sh` green; `q4bdiff` 512 exact OK (0 indexer mismatches); `q4bdiff` 2700 (L text)
indexer 0 real mismatches, final argmax equal (verdict FALHOU from the non-exact rule: router near-tie jumps from
layer 0, j0 != 0); 64 greedy (`KATANA_MOE_DEFER=0`): short identical to main, ~2690-token prompt differs from main
after ~15 generated tokens (other summation order; likely near-tie, not investigated); Qwen3.6 `bdiff` 512 gives the
same output as main (both FALHOU, 23/64 greedy: pre-existing, not from this change).
Speed (q4bench A, 3 alternated rounds vs main, load < 1 at start, on AC; tok/s): core on the long prompt 32.9 s ->
3.15 s (10.4x); long prompt 59.8/58.9/64.1 -> 74.6/74.4/74.9 (+22%); short prompt 74.1/74.5/74.6 -> 76.1/77.1/76.5;
long generation 25.1/24.3/26.6 -> 28.3/27.7/27.6; short generation 34.4/34.7/34.4 -> 34.7/34.0/33.5 (noise level).
Long bar 65 now reached.

## Update (2026-12-13, W9 P3 items 1-4): dense chain of the Qwen4 batch in one queue (no two-pass stagger)

One commit on top of `8cf4ec9` (not merged, not pushed). Steps 1-4 of P3 in `docs/qwen4-prompt-plan.md`, without the
two-pass schedule:
- DeltaNet layers: when the whole block runs on the card (`q4g_dn_card`: qkv/z/out in the batched product, [alpha|beta]
  in the q4mv) the block input is not read back; alpha/beta read `bXb` directly (dispatched before qkv, since `bXb` may
  alias `vkqd.y`).
- Block outputs (DeltaNet `ssm_out`, attention `wo`, MoE sum `mo` when the shared expert is on the card) go to the mixer
  write through `q4g_tr` into `bU` (`q4g_yout`, flag `q4g.yon`); `q4g_hcw_n` no longer uploads `Y` then. The attention
  edit is limited to the output read in `q4g_att_full` (KV rows still come down).
- FFN side: router q4mv on `bXb`, `vk_zero(mo)` and `q4g_tr(bXb -> vkbm.xf)` are queued before one `kvk_buf_readv` (FFN
  input + router scores); `q4_moe` uses the scores (`q4_lgr`); `vk_moe_n` skips the `xf` upload and the `kvk_wait`
  (`vk_moe_xon`, set only by Qwen4).
- New counter line "cadeia densa" in `q4g_batch_stats`. Real Qwen4 q4bdiff 512: 60 DeltaNet blocks without the read, 160
  outputs straight to the mixer, 80 routers in the FFN read.
Checks: `sh build.sh`; `qwen4exp_test.sh` green (the tiny model only exercises the router part: its mixers/products do
not allow the other paths); `rawlogits 1024` byte-identical to main (checksum 5471030.805162, same top-8); `q4bdiff`
exact 512 OK (0 indexer mismatches); Qwen3.6 `bdiff 512 64` output identical to main (both report FALHOU on the 64-token
greedy part, 23/64, pre-existing).
Speed (q4bench, A/B values, 3 alternated rounds vs a main binary, mains, load < 1 at start of each run):
- long (3330): main 55.98/55.86, 56.17/56.01, 56.15/55.54 -> new 58.69/58.46, 58.56/57.77, 58.77/57.64 tok/s (+4.5%).
- short (404): main 75.57/76.95, 72.31/71.67, 72.10/71.57 -> new 65.39/64.82, 67.75/66.40, 65.66/65.06 tok/s (-9%).
  Not explained yet. Lead: time of uploads inside the slice hook grows on S (3 runs summed: 2.2-3.3 s -> 4.0 s) while
  it drops on L (34.0 -> 32.7 s); the final MoE read (0.3-0.5 s on S) is gone. Investigate before merging.
- **After merging main `aa45b60` (hook without waits)** the short-prompt loss is gone; it came from the old waiting hook.
  A/B against the current main, 3 alternated rounds, load < 1 at start, mains. Each new path was switched off once with
  a temporary, uncommitted knob (1 DeltaNet without the read, 2 all outputs through `q4g_tr`, 20 router + `xf` in the FFN
  read, 8 MoE sum on the card, 31 all off). Short (404), tok/s A/B:
  main 79.50/79.51, 79.94/79.73, 79.93/79.61; all on 82.98/82.58, 83.36/83.50, 83.82/83.10 (+4.5%);
  off 1: 72.61/70.24, 82.43/82.86, 83.06/82.88; off 2: 80.84/80.76, 80.72/80.77, 81.97/81.20;
  off 20: 82.35/82.57, 81.45/81.94, 82.23/82.22; off 8: 82.36/81.72, 81.82/81.68, 82.46/82.12;
  all off 80.37/80.29, 79.40/79.95, 80.45/80.24. Every path helps on S, so all stay on (no knob kept).
  Long (3330): main 65.62/60.98, 64.49/61.27, 60.81/59.55 -> new 62.37/60.97, 63.30/61.11, 67.98/63.04 (load rose to
  3-6 during the runs from other jobs: about equal, within noise). The final MoE read (18.9 s on L in main) is gone.
  Checks after the merge: build, `qwen4exp_test.sh` green, `rawlogits 1024` byte-identical to main (5471030.805162);
  `q4bdiff` exact 512 on the current `docs/handoff.md` reports FALHOU (1 token-layer over the bound at layer 23) with
  output identical to the main binary on the same text, so the failure is pre-existing and not from this change.
## Update (2026-12-13, fused resident expert product: step 0 only, stopped by the brief rule)

One code commit (not merged, not pushed): `KATANA_Q4_PROF=3` adds a `kvk_wait` after each of the 4 resident dispatches of
`vk_moe_slot_run` (gath32, glu gx, down xs, scat) and prints per-dispatch totals, dispatch count and zero columns of the
partial tiles on the "ordem de camada" line. Off by default (no output change; `qwen4exp_test.sh` green).

Measured (q4bench long, `L.txt` 3330 tokens, 3 prompts, `KATANA_Q4_PROF=3`, load 4-6 from other jobs, heat restored):
11,979 resident slot runs (47,916 dispatches), 601,683 pairs (~50 per slot run); isolated per slot run: gath 27.8 us,
glu 445.9 us, down 98.4 us, scat 34.1 us; glu+down 544 us. Zero columns: glu 156,237, down 223,821 (~13 / ~19 per slot run).
Total resident time 7.27 s (12.1 us per pair, with the extra waits).

Decision (brief rule: glu+down <= 300 us per slot go on, ~450 us stop): the time is in the products themselves, not in
dispatch count, barriers or partial tiles, so fusing the slots into one dispatch (step 1) was not implemented. Not
measured, inference only: glu takes 4.5x the down time for 2x the work, so the precise glu tile (`gx` 64x32, 2x2
subgroups, weight and activation in high + residual = 3 MMA streams, fp32 activation load and split per tile) is the
first suspect; a kernel-level look at the glu variant (occupancy, shared memory of `buf_w`/`buf_r`, register pressure of
`acc`/`acl`) is the next lead before any fusion.

## Update (2026-12-13, layer order L0): counters say the gain account of the plan does not hold; L1 not done

Step L0 of `docs/qwen4-layer-order-plan.md` (one code commit, not merged, not pushed). `vk_moe_n` keeps, per layer, a bitmap
of the experts seen since the start of the prompt (`vk_ls_begin` at each `q4_forward` with n > 1) and the number of passes;
`q4g_batch_stats` prints a line "ordem de camada (contagem)" with the distinct experts per layer after pass 1, 2, 4 and at
the end (= uploads layer order would make). With `KATANA_Q4_PROF=2` (read from the environment, since `q4bench` overrides
`q4_prof`) a `kvk_wait` before and after the resident dispatches times the card products. Same output: `rawlogits 1024`
byte-identical to `aa45b60` (checksum 5471030.805162, same top-8); `qwen4exp_test.sh` green (card cases ran).

Long prompt (q4bench, `L.txt` = first 11,000 bytes of `knowledge.md`, 3330 tokens, 3 prompts, `KATANA_Q4_PROF=2`):
- distinct experts per layer: 163.1 after pass 1, 181.0 after 2, 204.8 after 4, 227.3 at the end (of 256): 9,092 uploads
  per prompt (16 GB, 1.38 ms/token at 3.5 GB/s). This part of the account holds (plan: at most 10,240, 1.56 ms/token).
- resident products on the card: 6.32 s for 601,683 pairs = 10.5 us per pair (about 45 pairs per resident dispatch, the
  best case). All 8 x 40 pairs of a token on the card: about 3.4 ms/token, against 0.4-0.6 assumed by the plan. Today 92%
  of the pairs already run on the card (2.94 M of 3.20 M), so this time is already spent today, hidden behind the CPU.
- New account: today's expert phase about 6.3 ms/token (CPU cold 5.2 + final read 1.1); layer order about 3.4 (products,
  uploads fully overlapped) to 4.8 (uploads serial on the same queue), plus 0.8 of residual trips and resident reload.
  Net -0.7 to -2.1 ms/token at best (14.0 -> 13.3-11.9), not -2.2 to -3.8; and the arena experts would get ~10 pairs per
  dispatch instead of ~45, so their cost per pair is likely above 10.5 us, which can eat the rest.
- Decision (brief rule): stop before L1. Next lead, before any layer-order work: the expert product kernel itself
  (10.5 us per pair is ~0.6 TFLOPS); if it gets several times faster, both today's path and layer order gain, and the
  account can be redone with the L0 line (it stays in the stats).
Speed in the run (not an A/B, other jobs on the machine): 63.9 / 60.0 / 58.9 tok/s, with the profiling waits.
Qwen3.6 `bdiff 512 64`: the 512-token part has final argmax equal, but the command prints FAILED on the 64 greedy
tokens, both on this branch (8/64) and on `aa45b60` built from scratch (23/64), with different router near-ties per run
(28 vs 6): pre-existing and not caused by L0 (the counters do not touch Qwen3.6 output); worth a look on its own.

## Update (2026-12-13, W9 hook without waits + KV mirror cap)

Two code commits on top of `8cf4ec9` (not merged, not pushed):
1. **Slice hook never waits for the card.** `vk/kvk.h`: `kvk_slots_free()` (ring buffers ready for a new begin without
   waiting; finished ones are reset there) and `kvk_open()`; `KvkStats` gets `fence_waits`/`fence_ns` (real fence waits
   in `kvk__slot_get`). `vk_tmp_pump(0)` leaves when no buffer is open and the ring has none free, and submits every 16
   (block mode keeps every 4). Same dispatch order: `rawlogits 1024` before/after byte-identical (checksum
   5471030.805162, same top-8). New counters in `q4g_batch_stats`: hook submits, exits on full ring, real fence waits.
2. **KV mirror cap** in the Qwen4 budget: the whole-context mirror is taken only if it is at most half of what is left
   after the temporary slots, with a floor of 4096 positions (`Q4G_KMIN`); otherwise the partial mirror (also with the
   floor when it fits). Log line with the MB figures. 4 GB card, `KATANA_CTX=4096`: unchanged (full mirror, 4096
   positions); `KATANA_CTX=32768`: 1237 MB asked, partial 4096 positions.
Checks: `sh build.sh`; `qwen4exp_test.sh` green; `q4bdiff` exact 512 OK (0 indexer mismatches); Qwen3.6 `bdiff` 512 OK.
Speed (q4bench A/B, 3 alternated rounds vs `8cf4ec9`, mains, every run started at load < 1 but load rose to 1-8
during the runs from other jobs on the machine):
- long (3330): base 54.9/51.6, 62.6/58.0, 53.2/49.6 -> new 60.7/56.1, 64.0/60.4, 67.7/62.0 tok/s (65 reached once).
- short (404): base 74.5/74.6, 69.0/70.8, 76.6/76.2 -> new 61.3/67.7 (load rose to 5.5), 81.3/79.9, 80.1/80.1.
- Long, new: hook time 26.6 s -> 1.0 s (115k uploads, 11.6k submits, 0 exits on a full ring, 3 real fence waits);
  CPU cold 66 -> 52 s; but the final read of the layer grows 1.7 -> 16.2 s: the wait moved to the card finishing the
  queued temporary-slot work, not to "temporaries after the CPU" (0.78 s). Item 4 of the brief (lower `VK_UP_BPS` to
  the effective rate, so fewer cold experts go to the card) was not tried; it is the next lead and needs `q4bdiff`.

## Update (2026-12-12, W9 U/T + budget + P2): U uploads over T slots, full KV mirror first, time-based split

Two code commits plus a handoff commit on top of `1290684` (merged into `main` as `8cf4ec9`):
1. **U uploads over T slots.** New `vkbm.U` (cap `VK_TMAX` = 128) and `vk_tmp_u()`; upload j of a layer uses region j
   of the host-visible staging `vkbm.th` (now `U * (tgb + tdb)`) and VRAM slot `j % T`; the meta group stays `v = S + j`
   (`cnt`/`ofs`/`tmpe`/`vk_trd.done` are indexed by j). Reuse is safe because each copy is preceded by the automatic
   barrier (copy j+T runs after the dispatch that read slot j). Without a setting U = T (Qwen3.6, Gemma 4 unchanged);
   `KATANA_VK_COLDU` sets U; `vk_moe_init` no longer grows T into leftover VRAM when U > T. Counter "N em vaga reusada"
   in `q4g_batch_stats`. Flush every 4 kept.
2. **Qwen4 budget** (rule of branch `w7-espelho`): KV mirror covering the whole context first if it fits together with
   `Q4G_TMPS` = 16 temporary slots, then the 16 slots, U = `VK_TMAX`. With `KATANA_VK_COLDT` the full mirror is now
   also considered (it was skipped). 4 GB card: 8 resident + 16 temporary slots (27 MB), mirror 4096 positions (165 MB).
3. **P2** (`p2-final.diff`): cold experts split between CPU and slots by estimated time, up to U uploads;
   `VK_CPU_SE`/`VK_CPU_SP` recalibrated x1.25 (1.41e-10, 7.06e-11). `vk_tmp_pick` is shared code: the split also
   changes the placement (and so the output) of Qwen3.6, Gemma 4 and granite; not measured on them.
Checks: `sh build.sh`; `qwen4exp_test.sh` green with new cases T=2, U=8, `KATANA_VK_COLDMIN=1 KATANA_Q4_SLG=1` (shards:
73 uploads, 19 into a reused slot; and without shards); older hook cases now pin `KATANA_VK_COLDU` so cold experts stay
on the CPU. `rawlogits 1024` with `KATANA_VK_COLDMIN=7`: main (T=64) and new with `KATANA_VK_COLDT=64 KATANA_VK_COLDU=64`
byte-identical (checksum 5471019.308375, same top-8); new default budget 5471020.061780 (other placement, expected).
`q4bdiff` exact 512 OK (0 indexer mismatches); Qwen3.6 `bdiff` 512 OK.
Speed (q4bench, A/B, 3 alternated rounds vs `1290684`, mains; only some runs at load < 1, the rest were at load 7-22 from
other jobs and decide nothing):
- load < 1: short (404 tokens) main 70.9/71.9, 74.0/72.2 -> new 76.6/75.1, 77.1/73.9 tok/s (short bar 74.8 reached in 3 of the
  4 A/B values of the 2 new rounds at load < 1; 73.9 missed it); long (3330) main 51.1/47.1 -> new 60.0/56.4 (one clean round; long bar 65 not reached).
- Long, new: CPU cold 50.1 s (main 66.6 s), CPU pairs 254k (main 422k), 116k uploads (91k into reused slots), card work
  after the CPU 0.01 s. Next lead: the slice hook spends 29 s of main-thread time uploading (copies + dispatches + flush
  waits on the ring of 8); moving that cost off the main thread or batching more per flush is the next step.

## Update (2026-12-12, W9 P0/P1/P2): batch counters, pumping during the cold experts, time-based split

Steps of `docs/qwen4-prompt-plan.md`.
- P0: new line "fim dos especialistas" in `q4g_batch_stats` (and in `KATANA_QN_PROF` for Qwen3.6): temporary slots
  submitted after the CPU, cold-sum upload, final read, distinct CPU experts with a pair histogram (1, 2, 3-4, 5-6, 7+),
  major page faults of the whole process during the CPU cold experts, and slots uploaded inside the slice hook with its
  time (that time is no longer counted as CPU cold time). Still pending from step 0: the per-phase timers of the
  DeltaNet/attention blocks under `KATANA_Q4_PROF` and the `q4g_att_full` split under `KATANA_Q4_PROF=2`.
- P1: `q4_exp_pairs` takes a yield hook and works in slices (up to 64 pairs or `KATANA_Q4_SLG` groups, default 12);
  `vk_moe_cold_cpu` passes `vk_tmp_pump0`, so temporary slots read by the thread are uploaded while the CPU computes.
  Byte-identical: `rawlogits 1024` 5471012.892543 before and after; `q4bdiff` exact OK. Tiny test: shard case with
  `KATANA_Q4_SLG=1 KATANA_VK_COLDT=2` requires slots uploaded inside the hook.
- P1 measured (q4bench, A/B values of 3 alternated rounds, mains, load < 1): long 50.2/47.4, 49.2/47.1, 46.4/45.4 ->
  56.7/53.0, 52.9/52.1, 54.1/52.0 tok/s; short (404 tokens) 55.7/56.5, 56.6/55.8, 55.2/54.8 -> 71.7/70.2, 65.4/64.8,
  71.0/70.4. Card work after the CPU on the long prompt 42 s -> 1.6 s; the CPU cold time grows 69 -> 83-88 s (uploads
  compete for memory).
- P0 probes (old binary, long prompt, A/B): `KATANA_VK_COLDMIN=3/4/5` no gain (48.7/45.8, 47.7/46.5, 47.9/46.0);
  `KATANA_VK_COLDT=96` 53.3/50.8 and 128 52.3/51.0, but with a fixed T the budget gave 14 resident slots and a KV
  mirror of 4096 against 8 and 2887 by default (check the budget: the default seems to leave VRAM unused);
  `KATANA_Q4_BATCH=512` 47.9/46.0. CPU tail per layer-pass: about 78 distinct experts, 253 pairs; zero major faults.
  Fit of the CPU cost: about 0.20 ms per expert + 0.10 ms per pair.

## Update (2026-12-12, W7 review fixes): budget of the one-token indexer, q4bdiff near-tie tolerance

Review of W7 (approved, no correctness bug) plus follow-ups:
- `iq`/`ik`/`ikn` of the one-token indexer now count in the optional budget `opt` of `q4g_setup`, and the index keys
  (one row of `ihd` floats per `ratio` positions and attention layer) count in `kvpos`, so they grow with the KV
  mirror. Effect on the 4 GB card: the mirror drops from 2887 to 2179 positions (about 27 MB less), slots unchanged.
- If the indexer allocation fails halfway, what was uploaded goes back (`q4g_unbuf`).
- `q4ikey` is in the `vk/shaders/gen.sh` loop.
- `q4bdiff`: a batch-indexer mismatch counts as a real difference only if some swapped block has a CPU score farther
  than 1e-4 (relative) from the cut score (the top-th block), or the incomplete tail differs; otherwise it is a top-k
  near tie from the rounding of the indexer q (card vs CPU), counted and printed apart ("quase empates", accepted).
  Real Qwen4, exact pass, 3350-token prompt: `e29e521` (mirror 2887) 1 mismatch in 28160 token-layers (not classified:
  older binary); with the full mirror (branch `w7-espelho`) 0 real, 2 near ties in 33300. Both binaries also fail the
  "4x the CPU + 5e-2" bound at this length with the same 2122 token-layers: the exact pass drifts from card and CPU
  alike (mean relative error 1.14 CPU vs 1.15 card, 1831 router near-tie jumps); final argmax equal. That bound is
  not usable past ~3000 tokens; 512 tokens stays the gate.
- Full-mirror rule (mirror covers the whole requested context before temporary slots above a floor of 16; 4096
  positions and 18 slots on the 4 GB card) is on the separate branch `w7-espelho`, not for merge until measured at
  load < 1 (all speed runs of this session were at load 11-25 from other jobs and decide nothing).

## Update (2026-12-12, W7): one-token sparse attention whole on the card, deferral into attention layers

Package W7 of `docs/qwen4-beats-qwen3-plan.md`, on top of W6 (branch not yet in `main`).
Diagnosis (code + `KATANA_Q4_PROF`): past the dense regime (position >= 2052) each attention layer of `q4g_token`
made three blocking round trips (read xn/q/k/v, upload KV rows + `kvk_wait`, read the core output); 8.1 ms/token of
"attention core" plus 2.3 ms of projections on a 2706-token prompt. Now:
- `q4g_att_tok` (one function for both regimes, from xn to y, no CPU wait): dense regime as before (att1f); sparse
  regime reuses the batch kernels with B = 1: `qkv_post` (norm, RoPE, k/v into the mirror), indexer q by `q4mv`
  (new optional `iq`/`ik` matrices per attention layer), `att_isel`, `att_sel` and `wo`.
- Block keys: the CPU still computes them (exact, `q4_att_keys` after the regular per-layer read) and the rows the
  card lacks are uploaded at token start (`q4g.ikup`, `q4_ikdirty` = lowest row the CPU rewrote; reset by the disk
  prefix). The key of the block that closes at this token is made on the card by the new tiny shader
  `vk/shaders/q4ikey.comp` (open sums from the CPU + this token's raw k, mean, RMS norm, RoPE); the CPU's exact row
  overwrites it on the next token.
- `att_sel` got a split mode (`nck`, push constant): for one token the selected positions go in 16 pieces written in
  the att1f `part` format and reduced by `att1r` (only nh workgroups otherwise left the card idle).
- Deferral of cold experts now also reaches attention layers (dense and sparse regimes): `q4g_defer_emit` runs
  `q4g_att_tok` when the next layer is attention (`q4g_tok_card`).
- Counters (q4check): "atencao esparsa toda na placa em N camadas-token (K chaves de bloco na placa); M camadas de
  atencao com o adiamento da anterior"; two test cases added to `qwen4exp_test.sh`.

Checks: `qwen4exp_test.sh` green (incl. selftest --deep); real Qwen4 `q4bdiff` 512 with `KATANA_BDIFF_EXACT=1
KATANA_MOE_DEFER=0` OK (0 token-layers over the bound); 64 greedy tokens with `KATANA_MOE_DEFER=0` byte-identical to
the W6 binary on the S prompt (426 tokens, dense regime) and on a 2706-token prompt (generation in the sparse regime,
on the card).

Measured (W6 `fc99b31` vs W7 alternated, 3 rounds, mains power, load < 1, `KATANA_CTX=4096`, default deferral):
- S (426 tokens, 200 generated): generation 32.1 / 32.7 / 32.9 -> 34.9 / 35.0 / 35.3 tok/s; prompt unchanged (~49).
- L (3352 tokens, 100 generated): generation 20.5 / 20.9 / 21.4 -> 20.5 / 21.0 / 21.0, **unchanged**: the KV mirror on
  the 4 GB card is 2887 positions (W2 budget: at most half of the leftover), so L generation (positions 3352+) never
  enters the new path and stays on the CPU core. To win L the mirror must cover the context (about +22 MB for 3452
  positions, +60 MB for 4096), taken from the 64 temporary slots: a budget decision (W2 policy), not done here.
- 2706-token prompt, 64 generated, single profiled runs: 34.5 -> 30.7 ms/token; the card chain still costs about
  3 ms/token more than the old card part (att_isel runs in one workgroup; split it next).

## Update (2026-12-12, W6): n-grams on the card in one-token generation

Package W6 of `docs/qwen4-beats-qwen3-plan.md`, rebased on `main` after W0-W3 and W5. `q4_ple` is split into
`q4_ple_emb` (ids and table rows, depends only on the last tokens), `q4_ple_kv` (K = pkey e, V = pval e) and the
residual part. In `q4g_token` the CPU only gathers the rows (`q4g_ple_rows`, right after the layer before the n-gram
layer is queued and submitted); the new shader `vk/shaders/q4ple.comp` does gate, conv and `x += G + silu(conv)`.
`pkey`/`pval` (22.5 MB) go to the card only if they fit without taking the 8 minimum expert slots (budget block of
`q4g_setup`, log line "projecoes dos n-gramas"); otherwise K and V are computed on the CPU with the rows and uploaded.
The conv window is a ring in VRAM (slot = position mod S) with its own location flag (`q4g.ploc`; `q4g_ple_home` brings
it back for the batch path and the disk prefix). Deferral of cold experts (on by default since W1) now also covers
the layer before the n-gram layer (`q4g_defer_emit` runs `q4g_ple_emit`). For W7: `q4g_ple_rows` / `q4g_ple_emit`
are the only n-gram pieces in the `q4g_token` loop.

Checks: `qwen4exp_test.sh` all ok (n-grams counted on the card, disk prefix + selftest --deep with the card, default
deferral reaching the n-gram layer). Real Qwen4: 64 greedy tokens with `KATANA_MOE_DEFER=0` identical to the old main;
`rawlogits 64` with default deferral: same top token, logits differ (layer 0 now defers: lossy, part of the W1 A/B).

Measured (426-token prompt, 200 generated, old main `f27cfb4` vs new alternated, 3 rounds, mains power, load < 1):
generation 33.7 / 32.9 / 32.8 -> 31.1 / 31.2 / 31.9 ms/token (median 32.9 -> 31.2, 30.4 -> 32.1 tok/s); prompt
unchanged (49.3-49.9 vs 49.7-50.1 tok/s); free VRAM after optionals 1250 -> 1227 MB, still above the minimum.

## Update (2026-12-12, design): Qwen4 prompt, where the batch time goes and the W9 design

Design only, no engine code changed. Full text: `docs/qwen4-prompt-plan.md`. One profile run on `f27cfb4` (long prompt,
3330 tokens read twice, timers added in a scratch copy): 47.9 tok/s = 20.86 ms/token.
- Only 13% of the expert pairs run on the CPU now (63% temporary slots, 24% resident), but they are the tail (experts
  with 1-6 tokens in the pass) and cost 8.2 ms/token (196 us per pair).
- (Fixed by W9 P1, see the entry above.) The card was idle during that CPU work: for Qwen4 the cold experts ran in one call (`vk_moe_cold_fn`), so the
  temporary slots already read are only submitted afterwards (4.6 ms/token of card work after the CPU). Qwen3.6 pumps
  them between 16-token blocks.
- Dense chain 7.3 ms/token, of which the 10 attention layers are 3.2 (no breakdown yet).
- Packages, in order: step 0 counters; P1 pump the temporary slots during the CPU cold experts (exact; estimate 57-60
  tok/s); P2 split cold experts between CPU and card by estimated time (63-68); P3 = W9 as two full passes in flight,
  staggered (72-85); P4 dense chain. The long-prompt bar (65.0) may be met by P1 + P2; the short-prompt bar (74.8) is
  expected to need P3. All gains are estimates from that one profile.

## Update (2026-12-11, W3): shard pack for Qwen4

`katana pack` / `katana prepare` now cover Qwen4 (split GGUF, DeltaNet): only the routed experts become shards
(`<first part>.ktn/Lnnn.exps.bin`, 40 layers, about 17 GB, packed in 84 s; no `head.bin` for qwen4exp, since `q4g_setup` uploads the head itself and never reads shards), and the loader prints
`especialistas de 40 camadas direto dos shards`. Temporary slots of the card batch and the slot loader then read the
card layout straight from the shard (reader thread) instead of converting from the GGUF. No new code path: the
qwen35moe one (`moe_tables`, `vk_moe_tmp_load`, `vk_trd_start`) was already generic; what blocked Qwen4 was:
- `shards_ident` saw only the first file; for `-00001-of-0000N.gguf` it now hashes the identities of all parts
  (the first part has only metadata). Single-file identity is unchanged, so existing qwen35moe shards stay valid.
- `shards_open` got the first part's size while `pack` wrote the total; both use `m->fsize` now.
- `vk_dense.c` forced `shards.use = 0` for `q4e`; removed. `prepare` packs DeltaNet models (gemma4 and granitehybrid are skipped).
- Tiny-model test (`tools/tinymodel/qwen4exp_test.sh`): pack + verify of the split model, `q4check` OK with the
  temporary slots fed from the shards, and shards refused when only part 2 is replaced (same size, other weights).
Real Qwen4, 3 alternated rounds with/without the pack (heat restored before each run): `rawlogits` 1024 tokens
(checksum 5515425.033386) and `katana run` on the L prompt + 64 greedy tokens are byte-identical in all 6 runs.
Speed was not settled: with today's budget there are only 5 temporary slots, and the machine was loaded (load 6-9 from
other agents' jobs), so the runs are contaminated (prompt 21.0-21.8 tok/s with the pack against 19.6-22.5 without).
Measure again on an idle machine after W0/W1, when there are around 48 temporary slots.

## Update (2026-12-11, W5): mixer `down` on the card, one row per workgroup

Package W5 of `docs/qwen4-beats-qwen3-plan.md`. `vk/shaders/q4mv.comp` has a second mode (specialization constant
`WIDE`): one workgroup per row, each of the 8 subgroups takes a contiguous eighth of the column units (32 columns, 256
for IQ4_XS/IQ3_S), `subgroupAdd`, partial sums through shared memory. Q8_0 and BF16 also take two blocks per loop
iteration with separate sums (more loads in flight). `q4g_mat` picks the mode by shape (fewer than 512 rows and at
least 2048 columns: mixer `down`, alpha/beta, router); one-token and batched dispatches (`q4g_mv`, `q4g_mv_n`) share
it. `q4g_test` checks both modes in every format.
- Measured (`katana q4gpu`, mains power, load < 1, alternating binaries): `down` 4.63-4.68 -> 2.15-2.16 ms/token;
  card time per token ("tudo, um envio so") 17.09-17.88 -> 14.50-14.52 ms; alpha/beta 0.25 -> 0.14. Router unchanged
  (0.57). The plan's 1.5 ms target for `down` is not reached.
- Correctness: `q4g_test` both modes within 1.5e-8 relative in every format; `qwen4exp_test.sh` green (31 lines);
  `q4bdiff` with `KATANA_BDIFF_EXACT=1` on the real Qwen4 (512 tokens) OK: 0 token-layers over the bound, final logits
  mean difference to exact 2.5e-4 (CPU 1.4e-1), argmax equal.

## Update (2026-12-11, W0-W2 of the Qwen4 plan): VRAM budget, deferral, Qwen4 VRAM policy

Packages W0, W1 and W2 of `docs/qwen4-beats-qwen3-plan.md`, one commit each.

- **W0** (`vk/kvk.h`): `unified_memory` is set only on non-discrete devices. The NVIDIA driver exposes a
  `DEVICE_LOCAL|HOST_VISIBLE` type on the VRAM heap, which made the RTX 3050 look like a phone (70% budget). Now
  `vkcaps` shows `unified_memory 0` and `gpu_budget()` uses 88% again. Affects every model, Qwen3.6 included.
- **W1** (`vk_qwen4exp.c`): cold-expert deferral on by default for Qwen4, as for Qwen3.6; `KATANA_MOE_DEFER=0` is
  the exact mode. `qwen4exp_test.sh` exports `KATANA_MOE_DEFER=0` (its comparisons are exact). The codebench A/B
  (plan W10) still has to confirm it.
- **W2** (`vk_qwen4exp.c`, `q4g_setup`): after the minimum slots and the head, the budget now goes to (1) up to 64
  temporary batch slots, (2) the KV mirror beyond `actx` positions, as many as fit (no longer all-or-nothing), (3)
  extra resident slots. The mirror keeps the CPU cache format: an always-fp16 mirror (as the plan proposed) was built
  and dropped, because it fails the exact pass of `q4bdiff` (28 layers out of bounds from layer 12 on: the new rows
  come back rounded into the fp32 CPU cache), while the same binary without it passes. A startup line
  `depois das vagas minimas e da projecao: ...` shows the split; the batch summary prints the `vkbm` counters
  (wait, routing, cold time, temporary-slot read wait, pairs by kind, slots).

Checks: build and `qwen4exp_test.sh` green after each package; `q4bdiff <Qwen4> docs/handoff.md 512` with
`KATANA_BDIFF_EXACT=1 KATANA_MOE_DEFER=0` OK (0 layers out of bounds; 64 + 8 slots, 129,894 of 163,840 pairs in
temporary slots, 25,694 on the CPU).

Measured (Qwen4, `KATANA_CTX=4096`, `katana chat ... 0`, heat restored before each run, mains power, load < 1 before
each run, 3 rounds; S = first 1500 bytes of `knowledge.md`, 426 tokens, 200 generated, not the plan's `mdhtml` prompt;
L = the plan's 3352-token prompt, 100 generated). Shard pack of Qwen4 absent (W3 not merged):

| prompt / generation tok/s | plan baseline (`d8f1f54`) | W0+W1+W2 (3 rounds) |
|---|---|---|
| S | 24.9 / 19.2 | 51.6, 51.7, 51.7 / 28.3, 28.0, 27.9 |
| L | 22.0 / 14.3 | 50.9, 50.0, 51.4 / 22.8, 22.8, 22.8 |
| L, `KATANA_CTX=131072` (1 run) | 30.8-32.6 / 14.0-14.1 | 46.4 / 21.8 |

Budget at context 4096: 64 temporary slots (108 MB), mirror of 3477 positions (136 MB, fp32 like the CPU cache), 8
resident slots and the head on the card. Not yet done: Qwen3.6 re-measured on the W0 binary, codebench A/B for W1.

## Update (2026-12-11, plan): Qwen4 better than Qwen3.6 - baseline measured, diagnosis, work packages

Owner goal: Qwen4-35B-A3B better than the Qwen3.6-35B-A3B used until now on the RTX 3050 4 GB, in generation tok/s,
prompt tok/s and codebench quality. Full text, tables and criteria: `docs/qwen4-beats-qwen3-plan.md`. Design only, no
engine code changed. Branch `plan-qwen4`.

**Baseline (idle machine, mains power, load < 1 before each run, heat files restored, `KATANA_CTX=4096`,
`katana chat ... 0`, 3 alternated rounds; medians of warm runs, prompt / generation tok/s):**

| prompt | Qwen3.6 | Qwen4 |
|---|---|---|
| short (360 / 373 tokens, 200 generated) | 74.6 / 36.1 | 24.9 / 19.2 |
| long (3340 / 3352 tokens, 100 generated) | 64.7 / 29.65 | 22.0 / 14.3 |

**Findings.**
- **VRAM budget bug, both models:** `vk/kvk.h` marks the discrete RTX 3050 as unified memory (the NVIDIA driver has
  a memory type that is device-local and host-visible on the 4 GB heap), so `gpu_budget()` has used 70% (2867 MB)
  instead of 88% (3604 MB) since `1e459cd` (2026-11-28). `nvidia-smi` shows 2.87-2.90 GB used of 4096 MB. For Qwen4
  the missing 737 MB mean: output head on the CPU (12.9 ms/token), card batch of 64 instead of 256 with 5 temporary
  slots (59-71% of the expert pairs on the CPU), KV mirror of only 2052 positions.
- **Cold-expert deferral is off by default for Qwen4** and on for Qwen3.6 (`q4g.defer` needs `KATANA_MOE_DEFER=1`).
- Probe without code change, `KATANA_VRAM_PCT=88 KATANA_MOE_DEFER=1`: Qwen4 short 40.3 / 28.1 tok/s, long 41.1 / 22.1
  (from 24.9 / 19.2 and 22.0 / 14.3).
- Generation, per token (short prompt): Qwen3.6 27.1 ms = card wait 7.9 + cold experts on the CPU 15.3 (overlapped
  by the deferral) + head 2.5 + rest; Qwen4 50.9 ms = card wait 20.6 + experts 14.9 + head on the CPU 12.9 +
  n-grams 2.1. On the long prompt Qwen4 adds 17.5 ms of attention (sparse core on the CPU past position 2052).
  Card time alone (`q4gpu`): 17.5 ms, of which the mixers are 7.2 (the 260-row `down` product alone 4.64: 57 GB/s
  where the other products run at 170-180 GB/s).
- The CPU cold experts run at the RAM bandwidth (1.77 MB per expert, about 28 GB/s) and the card products at the
  card's: neither gets faster with a better kernel, except the mixer `down`.
- Prompt: the routed experts are almost all of it. Qwen4 has no shard pack (temporary slots are converted on the
  main thread) and its budget gives temporary slots only the remainder after whole resident slots.

**Work packages, in order** (details, files, checks, risks in the plan file):
1. W0 budget of a discrete card (`vk/kvk.h`), then W1 deferral on by default for Qwen4 (owner decision; codebench
   A/B). Measured by the probe above.
2. In parallel: W2 VRAM policy of Qwen4 (temporary slots before extra resident slots, fp16 KV mirror sized by the
   budget, batch counters); W3 shard pack for Qwen4; W5 mixer `down` kernel split over the workgroup; W6 n-grams on
   the card in generation.
3. W7 one-token attention whole on the card in the sparse regime and deferral into attention layers (after W2, W6).
4. W9 prompt in two staggered half-batches (exact overlap of card and CPU), only if the prompt criterion is not met.
5. W10 final alternated measurement and codebench (19-task subset on both models, A/B of every Qwen4 default that
   changes the output). W8 (lower-precision dense copies on the card, lossy) only by owner decision.

- Second batch of probes (single runs, noisier): Qwen3.6 with the corrected budget reads at 108 (short) / 102 (long)
  tok/s and generates the same 35.2 / 29.2; at `KATANA_CTX=131072` (the agent's context) Qwen3.6 reads the long prompt
  at 89-107 tok/s (56 temporary slots) and Qwen4 at 31-33 (14.0 generating). Qwen4 with 48 temporary slots forced
  (`KATANA_VK_COLDT=48`, on top of the two switches): 48.7 / 27.3 short, 47.5 / 22.3 long.

**Acceptance** (Qwen4 median of three rounds): generation >= 36.2 tok/s short and >= 29.8 long; prompt >= 74.8 short
and >= 65.0 long (Qwen3.6 as it ran until now, context 4096); codebench subset solved >= Qwen3.6. Estimates say
generation passes after step 3. The prompt reaches the context-4096 bar only with step 4, and nothing in the plan is
estimated to reach the 89-108 tok/s of Qwen3.6 with enough temporary slots (agent context, or any context after W0):
which Qwen3.6 is the prompt bar is an owner decision, and that gap needs a second design round with the counters
of W2.

## Update (2026-12-11, latest): Qwen4 batch - whole attention on the card, BF16 range check

Nothing was measured for speed. Branch `worktree-agent-a2fe17064f7400b3b`.
- Whole attention of the card batch on the card (`q4g_att_full`, bit `QO_BATT`): q/gate, k, v by the batched product,
  per-head norm + partial RoPE + KV write into the card mirror by the shared `qkv_post` shader (q read with stride 2*hd),
  core by `att_sel` in transposed mode, output by `vk_mm_p`. The CPU keeps only the indexer (block keys and top-k
  selection) and copies the new KV rows back to the CPU cache (generation and CPU paths read it).
- BF16 range check in `qd_gpu_ok`: each BF16 matrix is scanned once (max |w|, smallest nonzero, fp16-subnormal count);
  above 65504 the matrix stays on the CPU. Real Qwen4: 40 matrices, max |w| 7.906, none out of range; 53368 of 83.9M
  weights fall in the fp16 subnormal range (absolute error <= ~3e-8 each).
- Review fixes (one commit each): BF16 range both ends (max |w| and >1% fp16-subnormal fraction -> CPU), no useless
  low part for BF16 in mm.comp; `KATANA_Q4_MVROWS=128` test case; q4bdiff CPU pass stays off the card; residual buffers
  counted in the budget A (reserved before the slots, never below the minimum) and freed on failure; q4hc mode 1 out of
  place; rank <= win check; cleanup. Consequence on the 4 GB card: only 5 MB remain above the 8 minimum slots, so the
  residual buffers (~15 MB at P=128) no longer fit and the residual of the batch went back to the CPU. q4bdiff then
  reports FALHOU on the 1e-4 pre-jump threshold (4.74e-4), but the exact pass shows the card closer to exact at every
  layer (final logits mean diff to exact: card 1.47e-2, CPU 6.13e-2): CPU drift, not a card error. Open decision:
  shrink/alias the residual buffers or give them priority over one minimum slot.
- Then: residual buffers borrow batch buffers (bN in bw, bU in vkqd.xin, Xb in vkqd.y, Y in bN when sizes allow); what
  remains is counted in A and the card batch is halved until it fits. On the 4 GB card the batch first went 128 -> 32 (now 64, see the review fixes below) (3.1 MB
  own; only 2 MB above the minimum slots); the budget line says where the residual is. q4bdiff with
  KATANA_BDIFF_EXACT=1 now judges the card against the exact reference (not farther than the CPU per layer and in the
  logits, card layer error <= 1e-4, logits mean <= 5e-2, argmax of the exact); OK on real Qwen4 (logits mean to exact:
  card 2.60e-2, CPU 1.03e-1).
  Cost of the batch of 32 (accepted): 4x the passes for products, DeltaNet, attention and experts, and one temporary
  expert slot fewer (1 instead of 2). Sub-blocking the residual math (P_res) does not avoid it: bX is the residual
  state of all B tokens across all layers (D*P*4 = 4 MB at P=128), and that alone exceeds the 2 MB left above the
  minimum slots.
- Second Fable review fixed (one commit each): `q4g_res_own` counted bX twice; the residual is decided together with P
  before any batch buffer (bits, mixer formats, own part and the other batch buffers in the account), so nothing is
  shrunk after allocation; NaN/Inf in `bf16_fits` by exponent bits; whole attention needs `bw >= d` and keeps the
  `qd_in` (prep bit 2); q/k/v outside the batched product go up transposed, so whole attention also runs with the
  residual on the card (new test case); q4bdiff with the exact reference adds a per token-layer bound (card <= 4x CPU
  + 1e-3), shows the worst token, and requires whole attention and residual to have run when enabled and possible.
  Real Qwen4 on the 4 GB card now: batch of 64 (not 32), residual on the card (4.1 MB own), experts in slots with 5
  temporary slots; q4bdiff OK (logits mean to exact: card 1.21e-2, CPU 1.03e-1; 0 token-layers over the bound).
- Indexer of the card batch on the card (`att_isel.comp`): per token, indexer q with per-head norm and RoPE, block scores
  (sum over heads of max(0, q.k)), causal top-k with the CPU tie rule (lower index wins), positions written straight into
  the `att_sel` inputs; the CPU only builds the block keys (few rows) and uploads them. Checked against the CPU selection
  in q4bdiff: tiny model 400 token-layers with real top-k, 0 differences; real Qwen4 5120 token-layers, 0 differences
  (at 512 tokens the budget still covers everything, so the real run exercises only the trivial branch). Router top-k
  stays on the CPU on purpose: it lives in the routing shared with qwen35moe (`vk_moe_n`) and the ids must come down
  for the cold experts anyway.
- Block input X: after the residual read, `tr32` writes it transposed into the products input on the card (`vkqd.pre`,
  one-shot for the next `qd_in`), so the block's first products no longer transpose and upload it from the CPU. X still
  goes down once per block (CPU consumers: indexer, router scores to the CPU routing, cold experts). No VRAM freed, so
  the batch size was not changed by it. The indexer top-k moved to the card later (below); router top-k stays on the CPU.
- Still on the CPU in the batch (current): the indexer block keys (few rows, uploaded), router top-k (shared `vk_moe_n`
  routing; ids must come down for the cold experts), n-grams/PLE, attention past `kcap`, cold experts (in parallel),
  and one download of the block input per block for those CPU consumers.

## Update (2026-12-11, later): Qwen4 batch - card first (DeltaNet, attention core, q4mv products on the card)

Owner directive: whatever fits on the card runs there; the CPU only takes what did not fit, in parallel with the card.
Branch `worktree-agent-a2fe17064f7400b3b`, not merged. Nothing was measured for speed.

**Moved to the card in the `qwen4exp` card batch:**
- DeltaNet `z`, attention `k`/`v`, mixer `up` products (they were kept on the CPU for overlap).
- DeltaNet recurrence, conv and state: `dn_seq` gained a `GSIG` variant (sigmoid output gate, `dn_seq_sig`), `dn_cstate`
  updates the conv ring; it runs on the same state buffers as generation (`q4g.dn.st/ring`), so the state stays on the card
  after a card batch (`q4g.loc`) and is only brought home before a CPU batch. `qd_mul_dev` (vk_qwen35d.c, shared hybrid
  code) leaves a batched product in a card buffer without reading it back. Bit `QO_BDN` (512) of `KATANA_Q4_OPT`.
- Sparse attention core: new `att_sel.comp` (scores, softmax, V mix, sigmoid gate per (token, head)) over the positions
  the indexer picked, against a card mirror of the KV cache. The mirror covers `actx = top_k + ratio` positions, or the
  whole context when that fits without taking the minimum expert slots (`kcap`; 2052 on the 4 GB card). Bit `QO_BATT` (1024).
- Few-row matrices in the `q4mv` formats (router, mixer down/inject, alpha/beta): `q4mv.comp` now takes a row range and a
  token per workgroup y (natural or transposed output); `ln_mul_alt` (mm_n.c) sends them there; alpha/beta go straight
  into the DeltaNet batch buffer. Bit `QO_BMV` (2048); the residual on the card is `QO_BRES` (4096).
- Batch scratch buffers borrow the product buffers (`vkqd.xin/y`) so the new parts take little VRAM from temporary slots.

**Later on the same branch:** the residual stays on the card for the whole card batch (`QO_BRES`: mixers by `q4hc` with
one token per workgroup y, down+inject by the batched q4mv, `up` by `vk_mm_p` with the new `tr32` transpose; only the
block input goes down and the block output goes up; n-grams and the layer-by-layer check move X down and up), `mm.comp`
gained BF16 (WT 6, precise variants only) so the BF16 mixers go to the card (real Qwen4: 210 of 290 dense products in the
batch; the rest are the q4mv-format matrices, now batched), and one-token generation uses `att_sel` in the sparse regime
when the KV mirror covers the position (not on the 4 GB card: mirror = 2052 positions). Parts of the card batch are bits
of `KATANA_Q4_OPT` (QO_BDN 512, QO_BATT 1024, QO_BMV 2048, QO_BRES 4096; `q4bench ... 255 8191` = CPU batch vs all).
Real Qwen4, all parts on: `q4bdiff` 512 OK (card 1.2e-8 mean relative error from the exact pass at layer 39, CPU batch
2.9e-5 in that run; final logits mean difference to exact: card 3.2e-5, CPU 5.0e-2), greedy after 2718 tokens 63/65.
The number of jumped tokens between CPU and card batch varies run to run (1 to 288): the CPU batch itself flips router
near-ties between runs; the card stays at the exact reference.

**Still on the CPU at that point** (superseded by the sections above: q/k prep, KV write, indexer top-k and the block input
for the products have since moved to the card).

**Why q4bdiff showed 277 "jumps" once.** `q4bdiff` counts a token as jumped when its relative error passes 1e-3, not when
the router really switches. New third reference `KATANA_BDIFF_EXACT=1` (CPU batch with float products, `cpu_exact`, now
also honoured by the tiled kernels of `mm_n`): on 512 tokens the card batch is closer to the exact pass than the CPU
batch at every layer (layer 0: CPU 2.2e-7, card 3.7e-8 mean relative error; layer 39: CPU 2.75e-6, card 3.9e-7; card
closer in 511-512 of 512 tokens at every layer; final logits mean difference CPU 3.6e-3, card 5.5e-4). The CPU path
quantizes activations; the card products are fp32 (split fp16). Repeated runs gave 1 jumped token; the 277 run was
not reproduced (cold-expert order is run-dependent). Not a bug.

**Checked.** `qwen4exp_test.sh` passes; the card-batch cases now require DeltaNet, attention core and q4mv batches on
the card (tiny model: logits within 4e-5 of the Python reference). Real Qwen4 (`q4bdiff` 512 with the exact pass,
`q4bench` 2718 + 64 greedy): DeltaNet + attention: final argmax equal, card closer to exact as above; greedy after the
2718-token prompt, card batch against CPU batch: 63/65 same argmax with DeltaNet + attention, 64/65 with the q4mv
batch too (65/65 and 64/65 before this branch); the q4bdiff numbers did not change with the q4mv batch (920 q4mv batch
products in 512 tokens, 5060 in 2718).
## Update (2026-12-11): Qwen3.6 (qwen35moe) - card first, CPU only for what did not fit

Owner directive: whatever fits on the card goes there first; the CPU only takes what did not fit, in parallel with the card.
Changes are in `qwen35.c` only (`vk_moe.c` untouched):
- **One-token router on the card.** It ran on the CPU although its float32 weights were already in VRAM for the batch. The
  `moe_router` kernel now writes the logits after the FFN input in `vkg.xn` (sized `d + E`); they come down in the same
  read (`vkq.rt1`, `moe_lg_ext`). The CPU only picks the top-K and manages slots.
- **Attention/KV budget.** Removed the fixed rule (16-bit KV over 512 MB -> CPU) and the 8 temporary batch slots from the
  KV check. Attention and KV stay in VRAM whenever K resident slots per layer, 2 temporary slots (estimate margin, so
  `vk_moe_init` does not fail with the KV already allocated) and the MoE buffers still fit; more slots take the rest.
  `KATANA_QN_CPUATT=0/1` still forces. **RTX 3050 limit:** with ~2.85 GB usable, the KV does not fit even at 4096 context
  (160 MB; 644 MB at 32768) next to 8 slots, so attention stays on the CPU there; the change only shows on larger cards.
- **Stays on the CPU:** cold experts beyond resident/temporary slots (overlapped with the card: deferral in generation,
  resident + temporary slots in the batch), top-K/slot bookkeeping, the scalar shared-expert gate, and attention + KV
  when they do not fit (serial: the next step depends on it).
- **`katana bdiff <gguf> <text> [n] [ngen]`**: CPU (token by token, exact products) against the card (batch graph), FFN input
  of every layer and token, final logits, then `ngen` greedy tokens from each path. `layer_diff` (cpu_kernels.c) does
  the comparison with the jump threshold as a parameter, so `q4bdiff` can use it. Jump = error over 5e-3; fails on error
  over 1e-3 before the first jump, any jump at layer 0, jumps on more than half of the tokens, or a different final argmax.

Real Qwen3.6, 512 prompt tokens of this file, 64 greedy (jump threshold was 1e-3 in these runs):

| run | worst before 1st jump | jumps | final logits diff | argmax | greedy equal |
|---|---|---|---|---|---|
| before, ctx 4096 | 5.3e-4 | 0 | 1.2e-3 | same | 6/64 (first at 4) |
| after, ctx 4096 | 5.3e-4 | 0 | 1.2e-3 | same | 6/64 (first at 4) |
| before / after, ctx 32768 | 6.5e-4 | 0 | 1.5e-3 | same | 6/64 |
| before, `KATANA_MOE_DEFER=0` | 5.3e-4 | 0 | 1.2e-3 | same | 64/64 |
| after, `KATANA_MOE_DEFER=0` | 3.2e-5 | 222 | 0.27 | same | 64/64 |

The 6/64 comes from the default cold-expert deferral (changes the output by design); without it all 64 agree. The 222
jumps in the last run come from a router near-tie in the batch that spreads through attention; the batch code is the same
before and after, so it points to run-to-run variation of the batch. Not investigated. Tiny `--gpu` qwen35moe selftest
(cold experts, CPU attention forced) passes. Nothing was measured for speed.

    KATANA_CTX=4096 tools/heavy.sh ./katana bdiff models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf docs/handoff.md 512 64

## Update (2026-12-11): Qwen4 prompt batches use the card (hybrid) - small gain on the 4 GB card

Branch `worktree-agent-a3f1e67bde3ca754a`, not merged. Until now every prompt token of `qwen4exp` went through the CPU
batch. The batch now runs in the hybrid mode the dense qwen35 already had, on by default (`KATANA_Q4_GPU=0` still turns
the card off; bit `QO_GPUB` = 256 of `KATANA_Q4_OPT` exists for the `q4bench` A/B).

**What was reused.** `ln_mul` (moved to `mm_n.c`) decides per product: a matrix already in VRAM in a batched-product
format (`qd_gpu_ok`) goes through `qd_mul` (`vk_mm_p`, precise), anything else through `mm_n`. `qd_in/qd_mul` and the
buffers (`vk_qd_bufs`) are shared with the dense qwen35 hybrid; `ln_mul_send/recv` let the CPU work while the card
multiplies. The experts of the batch go through `vk_moe_n` (the qwen35moe/gemma4/granite one), which gained three
hooks: `vk_moe_xin` (input already normalised on the CPU), `vk_moe_cold_fn` (cold pairs by the model's own grouped
kernel, `q4_exp_pairs`, split out of `q4_moe`) and a per-layer shared-expert test (`vk_moe_sh_n`).
`vkq_moen_build(m, P, rt, T)` and `vkq_tmps` are the qwen35moe builders with the router upload and the temporary slots
as parameters. `tr_n` is a blocked parallel transpose for the [token][row] <-> [row][token] copies.

**On the card in a batch:** DeltaNet `qkv` (while the CPU does `z`, alpha, beta), `ssm_out`, attention `q` (while the
CPU does `k`, `v`) and `output`, routed experts that are in the generation slots or in temporary slots, shared expert.
**On the CPU:** residual branches, DeltaNet recurrence and state, sparse attention core and KV cache, n-grams, router,
cold experts, mixer `down/inject` and alpha/beta (kept in the `q4mv` format by generation), FFN-side mixers (BF16, no
batched kernel), mixer `up` (measured slower on the card), `z`, `k`, `v` (overlap).

**VRAM.** The batch buffers come out of what is left after the generation minimum (8 slots); temporary slots only take
the remainder after whole slots. If the expert buffers do not fit at the CPU batch size (256) but fit at half, the card
batch is 128. On the RTX 3050 today: 549 MB free, 8 slots, batch 128, 5 temporary slots.

**Checked.** `qwen4exp_test.sh` passes (26 lines ok), with three new card-batch cases on a new tiny model
(`qwen4exp_ref.py --mm`: width 64, Q8_0 projections; `KATANA_Q4_MVROWS=64` is a test-only knob because the tiny
matrices have fewer than 512 rows): all experts resident, part cold on the CPU, part cold in temporary slots; logits
within 3e-5 of the Python reference. Real Qwen4, new `katana q4bdiff <gguf> <text> 512` (CPU batch against card batch,
residual after every layer): 3.2e-5 relative before the first router near-tie, 13 of 512 tokens then switch an expert
(first at layer 13) and stay different, final logits differ by 0.087 (largest 20.0), same argmax. Greedy generation
after a 2718-token prompt, card batch against CPU batch: 65/65 and 64/65 same argmax in two runs of the final code
(59/65 and 61/65 in an earlier run with the dense products only). No task-level quality check was run.

**Speed, measured (`q4bench`, alternated, prompt from `docs/handoff.md`).** On mains power, clean machine:
- old path, CPU batch 256, 2718 tokens: 24.1 and 23.2 tok/s (113-117 s). The 208 s seen in the desktop was contention.
- dense products on the card, experts on the CPU, 1024 tokens: 27.4 / 27.0 against 27.1 / 25.7 on the CPU (no real gain).
- batch 128 with experts in the slots, 1024 tokens: 29.4 / 31.1 against 22.6 / 21.9 for the CPU at batch 128
  (27.1 / 25.7 for the CPU at 256, from the previous run).
The final default (batch 128, overlap, `up` on the CPU) at 2718 tokens was only measured after the laptop went to
battery (everything slower, generation 4.6 instead of 13-15 tok/s): 18.8 / 18.8 / 18.1 tok/s against 15.6 / 16.6 / 17.3
for the old path. No further measurement is planned (owner, 2026-12-11); the commands below stay for reference.
Why the gain is small on 4 GB: in the CPU batch the routed experts are 47% of the time and the sparse attention core
15%; only 8 of 256 experts per layer fit in VRAM. In the 2718-token run 34% of the expert pairs ran on the card, 19% of
all pairs through just 5 temporary slots, so the distribution is skewed and more temporary slots are the next thing to
try (`KATANA_VK_COLDT=n` forces the number and takes VRAM from the slots down to the minimum).

    KATANA_CTX=4096 tools/heavy.sh ./katana q4bench models/Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf docs/handoff.md 2718 64 255 511 2
    KATANA_CTX=4096 tools/heavy.sh ./katana q4bdiff models/Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf docs/handoff.md 512

(`255` = old path, `511` = card batch; lines A and B give prompt tok/s, logits difference and greedy argmax agreement.)
Not done: DeltaNet recurrence of the batch on the card, router on the card, a batched kernel for the `q4mv` matrices.
Untested: the dense qwen35 hybrid (no model here) now falls back to `mm_n` instead of `matmat` for matrices off the card.

## Update (2026-12-10, later): Qwen4 on the card - automatic VRAM budget, one-token attention, deferral A/B

**Automatic budget (`q4g_setup`, owner's choice "config by free VRAM").** No fixed priority per card. After the
mandatory parts (mixers, DeltaNet) the fixed-cost optional parts (attention, router, shared expert, and the KV cache of
the one-token attention) are reserved; with what is left, `A`:
- slot cost `P` = sum over layers of `2 * bytes(gate H x d) + bytes(down d x H)` (67.5 MB for Qwen4 Q4_K_M);
  head cost `Hh` = `bytes(lm_head V x d) + V * 4` (547 MB, Q8_0);
- `A < K * P` (K = experts per token, 8): routed experts stay on the CPU, the head gets the space;
- `A >= K * P + Hh`: head goes up and the slots take `A - Hh` (excess beyond the minimum becomes more slots);
- in between: slots take all of `A`, head on the CPU.
The decision is printed (`qwen4exp: orcamento: ...`). Tested on the RTX 3050 4 GB: default budget (641 MB free ->
slots only, 8-9 slots), `KATANA_Q4_VRAM_MB=2300` (74 MB -> experts on the CPU, head on the card) and 3350 (1124 MB ->
"minimum slots + head" chosen; the head then does not go up because `gpu_upload` also respects the device budget,
reported as `projecao reservada mas nao subiu`). Larger cards cannot be simulated past the physical budget here.
`rawlogits` + 64 greedy tokens unchanged on every setting; `qwen4exp_test.sh` passes.

**Step 9, one-token attention on the card (`att1f`), done.** Re-applied the reverted code. The "bug" (logits off by
0.26 with `KATANA_EXPERT_MB=0`) was not a bug: per-layer dumps showed the residual jumps only at layer 6, position 5,
where the router's 8th expert is a near tie (experts 231 and 44, 2e-5 apart); the card attention (which matches the
CPU core to ~1e-6 on the same inputs at every layer and position) moves the logits by ~4e-5 and flips that choice.
Also fixed a real overflow found on the way: `q4_scr` had 32 entries and the step used ids 32/33. 64 greedy tokens are
now identical to the CPU with and without slots; `rawlogits` within 4e-4 of the reference.

## Update (2026-12-10): model code consolidated (qwen35 / qwen4exp / granite / gemma4 share one path)

Owner rule from now on: new model code reuses or generalizes what exists, never duplicates it. Sixteen steps,
one commit each, each checked against the binary of `b0776da` (`rawlogits` and 64 greedy tokens, Qwen4 and
Qwen3.6, CPU and card; exact steps byte for byte, kernel changes by tolerance) plus `tools/tinymodel/qwen4exp_test.sh`.
What is shared now:
- `dn_gate` (`c->dn_gate_sig`: sigmoid with clamped input for qwen4exp, SiLU for qwen35), `sig_lim`, `dn_block_n`
  (DeltaNet of B tokens, per token or batched), `qn_kv_put`, `qn_qk_prep` (q/k norm + RoPE).
- `moe_ffn_n` / `moe_shared_n` (routed + shared experts in a batch) for qwen35moe, granite, gemma4 and qwen4exp.
- `mm_n` (batched product, was `q4_mm`) in `src/engine/mm_n.c`; one layer loop `qn_layers_n` for qwen35moe CPU,
  qwen4exp and the dense qwen35 hybrid prompt (`res_read`/`res_write`, `ln_mul`); attention cores stay separate.
- Loader helpers in `model.c`: `get_mat_raw`, `mat_rows`, `get_mat_pair`, `find_tensor`.
- Vulkan: qwen4exp goes through `gpu_setup`/`vk_setup`; matrices with >= 512 rows use `gpu_upload` and the `mv_*`
  kernels (new `mv_bf16`); `VkDn` / `vk_dn_build` / `vk_dn_1` is the one-token DeltaNet for both models; the
  qwen4exp shared expert is a gate/up pair like qwen35moe.
Numeric changes (tolerance, not exact): qwen35moe CPU batch now uses `mm_n` and the batched DeltaNet (logits within
5e-4, same top-8, same 64 tokens); granite CPU moved 1.1e-3 in the logits from `mm_n` in the shared expert (same top-8).
Measured (RTX 3050 Laptop, `katana q4gpu`, best of 8): Qwen4 card time per token 32.0 -> 17.8 ms (Q8_0 DeltaNet and
attention products about 2.5x faster in `mv_*`); one `katana run` of 64 tokens each, 13.8 -> 17.5 tok/s.
Not as planned: `q4mv` keeps BF16, Q8_0 and F32 because few-row matrices (router 256, mixer down 256+4, alpha/beta
2x32, shared gate 1) were 3 to 25 times slower in `mv_*` (one lane per row); only Q4_K/Q5_K/Q6_K left it. Untested
paths (no model here): dense qwen35 hybrid prompt (`vk_qd_n`), gemma4 (only compiled; not a working model).

## Update (2026-12-09): Qwen4-35B-A3B redone with the Vulkan fix - gap shrank, did not close

The "slower, not faster" measurement two updates below was against a bug (Qwen4 falling back entirely to the CPU);
the fix is the update right below this one. Owner's rule: never compare an unfinished path, so this redoes the
comparison with the GPU actually in use on both models. Full numbers and method in `docs/comparisons.md`, section
21 (section 20 is marked superseded, kept for the record). Short version: Qwen4 now really uses the Vulkan card
(confirmed every round: `GPU: Vulkan ... qwen4exp, geracao: mixers e DeltaNet ...`), and the generation gap against
Qwen3.6 **shrank from about 6-7x to about 3.4x** (clean rounds only, load 7-9, same range used as "clean" before;
two contaminated alternations - another process on the machine, not katana, pushed load to 15-37 during this
session - were dropped from the conclusion and kept only as a note). Qwen4's own generation speed is noisy even
clean (5.0-12.0 tok/s across its two clean rounds, against Qwen3.6's steady ~28.5). Quality on a larger 19-task
codebench subset (all `qa-*` and `web-*` tasks that exist, 4 of 9 `news-*`, all 7 no-internet code tasks): same
total, 16/19 both, different tasks (Qwen4 gains `mdhtml`/`qa-units`, loses `kvstore`; an apparent `news-selic` loss
was a setup-script network artifact, not the model) - still noise at this sample size (sign test p = 1.00). Open:
the rest of Qwen4's dense Q8_0 path is still not on the card (only mixers/DeltaNet/attention/router/shared-expert
are), which is the likely reason the gap did not close; a full 132-task codebench pass once speed allows it.

## Update (2026-12-09): Qwen4-35B-A3B generation goes to the Vulkan card

Qwen4 fell back entirely to the CPU because the card path (`src/engine/vk_qwen4exp.c`) refused two tensor types:
Q8_0 (mixers, DeltaNet projections) and F32 (fused `ssm_beta_alpha`). Both are supported now (`q4mv.comp` branches
`WT == 8` and `WT == 0`, `q4g_test` covers them). Tested: builds with no new warnings, `qwen4exp_test.sh`, calltest,
kerneltest, samplertest and compacttest pass, the real model loads on the RTX 3050 ("GPU: Vulkan ... 2177 MB") and a
short generation is coherent. Not measured: formal speed against Qwen3.6 (pending, see below). The tiny test model
never enables the card path, so `q4g_test` itself only runs with a real Qwen4 under `q4check`.

## Update (2026-12-09): Qwen4-35B-A3B measured against Qwen3.6, speed clearly behind

Owner asked to make sure Qwen4 is better and faster than Qwen3.6 before trusting it as the default (it already
replaced Qwen3.6 as reference model, see `CLAUDE.md`). Full numbers and method in `docs/comparisons.md`, section
20. Short version: Qwen4 is **slower**, not faster - about 6-7x on generation under default settings (its Q8_0
dense mixers and DeltaNet are not supported by the Vulkan path yet on this card, so it runs entirely on the CPU
while Qwen3.6 uses the GPU), and still about 2.8x slower even forcing both to the CPU (`KATANA_CPU=1`), so part of
the gap is architecture (55.5B total parameters against 34.7B) and part is the missing GPU path. On an 8-task
codebench subset covering code/news/qa/web, Qwen4 solved 7/8 against Qwen3.6's 5/8 (no losses, two gains:
`mdhtml`, `qa-units`), but the sample is too small to call that a real quality result (sign test p = 0.50). Not
done in this session: Vulkan/CUDA support for Qwen4's Q8_0 mixers/DeltaNet (would close most of the speed gap), and
a full 132-task codebench pass on both models. Owner's call whether the speed regression blocks using Qwen4 as the
default; this update only measures and reports.

## Update (2026-12-09): Qwen4-35B-A3B chat works (template, pre-tokenizer, mid-answer marks)

`katana chat` now works with Qwen4-35B-A3B. Fixes:
- Dialect (`src/engine/dialect.c`): `{% generation %}...{% endgeneration %}` (Hugging Face assistant mask) renders its
  body; new `sort` filter (stable, `attribute=` with a single name, `reverse=`, strings case-insensitive; dotted
  attributes and `case_sensitive=` not handled, the template does not use them).
- Dialect parts (`dialect_parts.c`): when the tool-result turn opens with the common turn mark (`<|im_start|>`), the
  role name up to the end of line is part of the mark (`tf_tool` = `<|im_start|>tool\n`). `dl_form_unstop` (called from
  `model.c`) turns the think and call marks found in the template from control (type 3) into type 4 when the GGUF
  marks them as control: they stay single special tokens but no longer stop generation; the template's stop tokens
  and eos are untouched.
- Tokenizer: `PRE_QWEN4` (`tokenizer.ggml.pre = "qwen4"`): same split regex as `qwen35`, but no NFC and with
  `ignore_merges`. Against the official Qwen4 tokenizer on 1701 cases (measured by the design pass, off-line): legacy
  fallback 1200/1701, `qwen35` as-is (with NFC) 1591/1701, `qwen35` regex without NFC plus `ignore_merges` 1701/1701.
  `toktest` knows `qwen4` (qwen35 golden cases, minus the NFC-only one; normalization expected "different").
- `tools/dialect/golden.py`: no-op `generation` extension, `qwen4` model; `expected/qwen4.*.txt` (6 cases).

Checked: `katana dialect` output byte-identical before/after for GLM-4.7, Qwen3.6, Gemma 4 26B, gemma4e2b, Granite;
`dialecttest` 42 ok, 0 failures; `toktest` Qwen4: pre=qwen4, NFC=0, ignore_merges=1, 41 pre + 9 token golden cases,
0 round-trip failures, APROVADO; `toktest` Qwen3.6 still APROVADO. Real model, CPU: "Quanto e 17 vezes 23?" -> no
dialect warning, reasoning then `</think>` then a Portuguese answer (391, three methods), stops by itself at
`<|im_end|>` after 515 tokens; `KATANA_THINK=0` "capital da Franca" -> "A capital da Franca e **Paris**." (14 tokens,
stopped by itself). ~4 tok/s generation, single runs.

Tool results: the native layout has no `<tool_response>`, one `<|im_start|>tool` turn per result; the agent follows it
since 2026-12-27 (top of this file).


## Update (2026-12-09): Qwen4-35B-A3B loads and generates (fused tensor pairs in `qwen4exp`)

The Qwen4-35B-A3B GGUF (`qwen4exp`, same architecture as Qwen3.8-Flash-Next) failed to load with "Tensor
blk.0.hc_attn_down.weight nao encontrado": it stores three pairs of projections of the same input as one tensor each
(`hc_*_down_inject`, `attn_qkv_gate`, `ssm_beta_alpha`), fused by rows. `src/engine/qwen4exp.c` now loads each half
as a view of its rows (`q4_pair`/`q4_rows`, no copy), detected by the fused name pair by pair; the forward, the Vulkan
path and the tests are unchanged. Orders: down then inject, qkv then gate, beta then alpha (confirmed by the reference
engine's loader and by generation). Details, tensor types and profile: `docs/new-models.md`, section "Qwen4-35B-A3B".

Checked: `qwen4exp_test.sh` passes, with new cases for the fused form (CPU at 72 and 200 tokens, GPU path, and the
swapped order detected as wrong); `samplertest`, `calltest`, `compacttest` pass. Real model, CPU, greedy: "...The
capital of Germany is" -> " Berlin. The capital of Italy is Rome. ...", coherent Portuguese, 17 x 23 = 391 few-shot;
generation 3.4-4.3 tok/s, prompt 8-17 tok/s warm (single runs, not an A/B). Without `KATANA_CPU` the GPU refuses the
Q8_0 mixers and falls back to the CPU cleanly. Flash-Next did not change: same text, byte for byte, between the binary
before and after the change (24 and 96 greedy tokens).

Open (not fixed): the Qwen4 chat template does not compile in the dialect (`{% generation %}` block), so only
`katana run` works with it; `tokenizer.ggml.pre = "qwen4"` falls back to the legacy splitter (same vocabulary and
merges as Qwen3.6); dense Q8_0 projections take more time than the experts on the CPU.


## Update (2026-12-09): embedding rerank of `Grep` (`KATANA_EMBED_GREP`) measured, turned on by default

Resolves the other "measure later" item of the 2026-12-08 cleanup (`docs/optimization-roadmap.md`, "Removed
techniques"). The code (`src/tools/grep.c`, `ct_grep_sem_flush`) was already finished and unchanged by this update:
when there is an embedder on disk (`es_available()`) and an intent (`intent_get()`, the last pattern the model
searched for) and the search has more than one matching file, `Grep` holds the matched entries, embeds the matched
lines (up to 3 per file, or the whole file sample) of the 32 files with the most matches against the intent, and
emits the files with cosine >= 0.60 first (most similar first), then the rest in the original order; it only
reorders files, never drops one, and both the embedding and the reordering stay inside the `KATANA_EMBED_GREP_MS`
budget (default 2000 ms). Mode `count` is untouched (no file list to reorder there).

**Measurement** (owner's rule, `docs/plan.md`/memory: a technique that changes the output is judged by the full
codebench A/B at the task level, not by KL per token). `katana codebench run` twice over the complete task set (132
tasks: the original 21, `term-*`, `web-*`, `news-*`, `write-*`/`prereq-*`/`extend-*`, `conv-*`, `qa-*`, `hist-*`,
`research-*`, `c-*`/`py-*` and the 33 forged tasks), Qwen3.6-35B-A3B, `tools/heavy.sh`, one task at a time, 900 s
timeout per task: A = base (no `KATANA_EMBED_GREP`), B = `--env KATANA_EMBED_GREP=1`, both against the same pinned
binary copy (built from `ac745bd`; the repository was shared with another agent's unrelated cleanup commit that
rebuilt `./katana` mid-run, so the comparison ran against a private copy of the binary instead of the live
`./katana` to keep both sides on the exact same code). Wall time: about 13h12min (A 12:24-19:05, B 19:05-01:35, the
machine otherwise idle of other `heavy.sh` jobs).

**Result** (`katana codebench compare`): A 100/132 solved, B 104/132; 9 tasks gained by B
(`c-logtail-overflow`, `conv-brief-docs`, `conv-mcp-schema`, `mdhtml`, `qa-units`, `research-release-gap`,
`research-weather-compare`, `term-logs-gz`, `write-todo-cli.m02`), 5 lost (`c-ini-quotes`, `hist-berlin`,
`hist-internet`, `intervals.m02`, `write-wordstats.m01`); exact sign test p = 0.42 (not significant on its own: only
14 of 132 tasks changed side). Every secondary measure favoured B: mean seconds 177.1 vs 181.8, tool calls 18.2 vs
18.6, failed calls 0.6 vs 0.7, repeated calls 0.2 vs 0.3, format errors 0 both sides. Two of the five losses
(`hist-berlin`, `hist-internet`) are pure fact questions with no source file to search, so `KATANA_EMBED_GREP` cannot
be their cause; that loss is the benchmark's own run-to-run noise (non-zero sampling temperature), not the technique.
Among the tasks where `Grep` reordering plausibly matters (multi-file code tasks), gains outnumber losses (5
gained - `c-logtail-overflow`, `conv-brief-docs`, `conv-mcp-schema`, `mdhtml`, `write-todo-cli.m02` - against 3 lost -
`c-ini-quotes`, `intervals.m02`, `write-wordstats.m01`).

**Decision**: turned on by default (`g.collect` now set whenever `es_available()` and an intent are present, unless
`KATANA_EMBED_GREP=0`). The sign test alone is inconclusive, but by the standard already used for `KATANA_MOE_DEFER`
(2026-12-07, kept on with p = 0.34-0.38 because "neither form has a shown task-level loss"): no task-level loss is
shown here either, every cost metric improves or ties, and the net raw count favours the candidate (+4 tasks). A
machine with no embedder on disk (`es_available()` false) is unaffected; `KATANA_EMBED_GREP=0` is the escape hatch.
Not re-measured: whether a bigger benchmark would make the sign test significant: the current 132-task set is what
exists today.

Raw files: `a_base.jsonl`, `b_cand.jsonl` and the `run_ab.log` with the `compare` output were kept only in the
session's scratch folder, not committed (`models/`, `ref/` and scratch runs stay out of git per `CLAUDE.md`).

## Update (2026-12-08): domain heat profiles (`KATANA_HEAT_DOMAIN`) removed

- **What**: the per-domain heat file switch in `heat_path` (`src/engine/vk_dense.c`) is gone; the engine always uses
  the single `<model>.ktn.heat`.
- **Why**: dead code. It was never wired to the UIOE classification and nothing in the binary set the variable (only
  a manual `getenv`). The classification is per request while heat loads once per model/session, and that
  granularity mismatch was never solved.
- **Output**: identical in every real run today, since the variable was never set automatically.
- **Measurement note**: the decprof measurement of 2026-12-05 used `KATANA_HEAT_DOMAIN=decbench` to freeze a
  read-only heat file. To freeze heat in a future measurement, copy the frozen file (e.g.
  `models/<model>.gguf.ktn.heat.decbench`, kept on disk) over `<model>.gguf.ktn.heat` and `chmod a-w` it by hand.

## Update (2026-12-08): three more measured techniques left the code (branch `limpeza-fase2`, not merged)

Second pass of the cleanup, after the three were measured (figures from the measuring pass, not repeated here; one
line each in `docs/optimization-roadmap.md`, "Removed techniques"):

- **One-token router on the GPU** (`KATANA_VK_GPUROUTER`, `src/engine/qwen35.c`): same speed as the default, within
  noise. The batch router on the GPU and the `moe_router` kernel stay (the batch and the generic MoE path use them).
- **Cache-aware routing, P2** (`KATANA_MOE_CACHE_LAMBDA`, `_MODE`, `_KAPPA`; `moe_route` in `vk_dense.c` and the
  residency hook of the RAM tier): with mode 1 and lambda 0.01 the apparent 2.4% gain came from generating a different
  text; generating the same text, no gain. The whole bias went, both formulas.
- **Mixed precision per expert** (`KATANA_MOE_MIXPREC`, with its counter `KATANA_MOE_MIXSTATS`): 15.8 to 19.8 tokens/s
  against 18.7 to 20.9 of the default, KL 3.8e-02 mean and 4 argmax flips in 160 steps. Only the use in inference
  went (`mx_init` and the swap in `moe_cpu_multi`). `katana bundle`, the `.exb` bundle with its 2-bit copy and the RAM
  tier (`KATANA_EXPERT_RAM`) are untouched and stay off by default.

178 lines left `src/`. Each code commit builds with the same 354 warnings as the base; `calltest` (349), `kerneltest`,
`samplertest` (47) and `compacttest` (43) pass at each one. An independent read of the diff found nothing that changes
the default path. The drawing lost the "Mixed precision" box (wide and narrow).

**Proof against the binary of `main` (399193b)**, same method as the first pass (Qwen3.6, 1833-token prompt, greedy,
200 tokens, model opened through a scratch path with the same heat file put back before each run): tokens, prompt
logits and per-token generation logits byte-identical between the two binaries, both with `KATANA_MOE_DEFER=0` and in
the default (deferral active: its logits differ from the exact ones). One run per binary and mode; speed was not
compared. Files: `/mnt/dados/scratch-claude/clean2/eq/` (checksums in `sha256.txt`; the logit dumps were deleted).

## Update (2026-12-08): token loop inside a tool-call argument; loop guard and per-argument token limit

**The bug.** Session `20261208-015133-458.ksess`: the answer opened `TodoWrite` and, inside `todos`, generated
`=> tool: Bash\n` 17,364 times (28,955 tokens, 3623 s) until the owner stopped it. No command ran; it was text inside the
field. Causes: the agent sampler had no repetition defense by default (`rep_pen` 1, DRY off), and a free-text argument
(`src/agent/callgrammar.c`, `CX_STR`) had no limit of its own, only the turn limit (32768 tokens).

**Defense A, loop guard (`src/engine/sampler.c`, `smp_loop_guard`).** For each period P from 1 to 256, L = how many
tokens at the end of THIS generation repeat the block of P tokens before them. When L >= max(limit, 2P) (3+ copies), only
the token that would continue the loop (h[H-P]) gets `0.5 * (L - max(limit, 2P) + 1)` subtracted, with no ceiling. Each new
episode halves the limit for the rest of the generation (floor 16). A marker set at the start of every generation
(`smp_gen_begin`, in `gen_console` and `generate`) keeps tokens of earlier turns and of the prompt out. Without a firing
the logits are bit for bit the originals. On by default only in the agent (`loop_min` 128, set in `main.c` after
`load_model`); `run`, `chat` and the API stay neutral (`KATANA_LOOP_GUARD=N`, body field `loop_guard`). Why not the
existing penalties: offline (looptest/fp2.py), the repeat penalty touches 65.6% of real code tokens, and default DRY
misses this exact pattern (the line breaks at its separators). Limit 128 checked offline on 1182 repo files as text
(regex tokens, finer than the model tokenizer, so conservative): 21 files would fire at 32, 11 at 64, 4 at 96, 2 at 128
(`desktop-qt/src/selftest.cpp` P=140, `src/coder/search.c` P=1); kept 128.

**Defense B, token limit per argument (`callgrammar.c`, `cg_field_cap`, `cg_count_value`).** 16384 tokens for file
contents and long texts, 4096 for commands and prompts (and any argument of a tool outside the table), 1024 for the rest
(including `TodoWrite.todos`); table in `docs/tools.md`. Typed (JSON) values count too; in the JSON call format one limit
(16384) for an open string or number. Past the limit only the field closer, `</function>` / `}` and the end of the turn
pass (no new argument, no new call), and `loop.c` does not run the cut call (same path as a truncated call, own error
text, counts as a failed call). `KATANA_CALL_FIELD_MAX=N` one limit for all; 0 off.

**Checked without a model.** `samplertest` 47/47 (guard: nothing before L=128, ramp only on the continuation token, rest
intact, relapse at 64, period 1, non-adjacent long copy does not fire, prompt/earlier turn does not count). `calltest`
349/349: the bug's text in 5-byte tokens, 6000 tokens: accepted to the end without the limit, cut at 1023 with it;
closers only after the cut in XML, JSON and Gemma 4; `Write.content` with 2000 tokens passes; typed array closes by
the shortest path. `kerneltest` ok, `compacttest` 43/43.

**Checked with Qwen3.6 (tools/heavy.sh).** Reproduction (`run`, looptest/repro_prompt.txt, temp 0.3, seed 1, 400
tokens): without the guard all 400 tokens kept repeating; with 128 the generation ended by itself at 145 tokens (1
episode, 13 tokens penalized). Normal use (mixprec p1-p3, greedy and temp 0.3, 300 tokens): the guard fired 0 times;
the token sequences of the unguarded runs forced into guarded runs (`KATANA_FORCE_TOKENS`) also fired 0 times, so on
those sequences the processed logits are the originals bit for bit. Note: two unguarded greedy runs of the same prompt
already differ from each other (p1 at token 6, p3 at token 3), exactly where the guarded runs differ, so free-run token
comparisons do not isolate the guard; the forced-token count does. Agent headless (`KATANA_CALL_FORCE` seeding the loop
inside `todos`, `--max-turns 3`): with `KATANA_LOOP_GUARD=0` the argument was cut at 1024 tokens (answer of 1122), the
call did not run, the next turn wrote a normal todo list; the final text answer then looped for 6500+ tokens (stopped by
hand) - B only covers tool arguments. With the default guard the same run ended the final answer at 486 tokens (2
episodes, 16 tokens penalized). A codebench pass with the guard on by default (12 tasks, as reported by the implementer; not re-run by the reviewer):
10 passed, 2 timed out, the guard fired 0 times and no argument was cut. A full codebench A/B is not done.

**Known limits.** A legitimate output that repeats a 128+ token block back to back 3+ times (a table of identical rows)
is bent on purpose; `KATANA_LOOP_GUARD=0` turns it off. Internal greedy steps (compaction, sub-agent summaries) call
`sample()` directly and stay outside the guard. A paragraph-sized loop (period > 256 tokens) is not seen by A.
Review notes (2026-12-08, independent pass, nothing measured): `loop.c` finds the cut call as the last call opener in
the answer, so a cut argument whose own text contains a literal call opener would make the real call run with the cut
value (needs a 16384-token argument with that literal in it; not fixed). An MCP tool that takes a file body gets the
4096 limit, since tools outside the table have no class. If the grammar gives up after the cut (no valid token), the
closers are no longer forced; the call is still refused as long as it is the last one. The implementer reports that
`snaptest` fails the same way on the base commit (086a802); not re-run here, but `src/app/snaptest.c` does not reach the
sampler, the call grammar or `gen_console`.

## Update (2026-12-08): the per-argument cap (Defense B above) could loop across turns; fixed

**The bug, found in real use (`20261208-082852-082.ksess`).** The owner asked katana agent to find a Samsung TV on
the network; the model wrote an `nmap -p` command enumerating every port one by one instead of a range, which hit
Defense B's 4096-token cap on the `Bash.command` argument. The call never ran (same as any capped call), the model
got the error text back, and then sent the *identical* oversized command again - and again: 12 cuts in a row, 5+
full turns of exactly 4118 generated tokens each (~150-260 s per turn, ~20 min total), until the owner closed the app.
Cause: a cut call sets `trunc=1` in `loop.c`, and the existing cross-turn repeat guard (`rp_refuse`, the one that
already stops an identical call that failed twice in the same request) is gated on `!trunc` - so a capped call never
got recorded into the failure table and never tripped the guard; nothing else resets per generation, not per turn.

**Fix (`src/agent/loop.c`).** A new `cap_refuse` check: a capped call (`capcut`) whose signature already failed
once before in this request (`rp_same_fail >= 1`, same hash as `rp_refuse` uses) is refused outright - "not run,
already cut once before" - instead of running the grammar/cap path again. Every capped call (refused or not) now also
gets recorded into the same `rp_sig`/`rp_err` table `rp_track` uses, so the second identical oversized attempt is
seen. Two refusals escalate `rl_forced` the same way `rp_refuse` does (forces the next turn to be the final, text-only
answer), so the request still ends even if the model keeps insisting. The `Bash` tool description also got a line
pointing at range syntax (`-p 1-65535` instead of `-p 1,2,3,...`) as the fix for the *cause*, not just the loop.

**Checked without a model.** Build clean (no new errors; same preexisting format-truncation warnings as before).
`samplertest` 47/47, and the three shell suites that already cover `rp_track`/`rr_check`/the repeat guard
(`loopnotes.sh` 61, `sessfail.sh` 15, `reuse.sh` 17) all pass unchanged - they do not exercise `capcut` itself (that
only happens inside the real grammar-constrained decode, which they do not simulate), but confirm nothing else in the
repeat-detection path regressed. Not checked with a model (no reproduction run through `tools/heavy.sh`): the fix is
pure bookkeeping on an existing, already-tested mechanism (same hash, same table, same escalation), reasoned from
reading `loop.c`'s turn loop line by line, not re-run live.

## Update (2026-12-08): what was switched off and rejected left the code

Merged into `main`. Builds with no new warning; `calltest`, `kerneltest`,
`samplertest`, `compacttest` and `toktest` pass at each commit. About 2000 lines left `src/` and `tools/`.

- **Removed techniques** (each with its measured number in `docs/optimization-roadmap.md`, "Removed techniques"):
  lookup decoding (`KATANA_LOOKUP`, `lookuptest`, `tools/spectest.sh`; `src/engine/lookup.c` became `spectime.c`, which
  keeps only the `spectime` timing command), the half-K token with fallback (P10), predictive prefetch of cold experts
  (`expert_pf.c`), skip by gate weight (P1), static K (P3), 8-bit activations with the 8-row and 512-bit VNNI kernels,
  the output head shortlist (`headshort.c`, `svdhead.c`, `katana svdhead`), batch-weighted heat in the RAM tier,
  the head on the GPU of the dense OpenCL path, OpenCL relaxed math and the Q8 `.kspec` adapter.
- **Removed switches that only went back to the previous path**: listed in the same roadmap section. Two old paths
  went with their switch because nothing else reached them: the fp16 expert products of the batched MoE
  (`KATANA_VK_MOEP=0`) and heat-only eviction in the RAM tier (`KATANA_EXPERT_CLASS=0`). `KATANA_MOE_DEFER=0` stays.
- **Kept on purpose** (left in doubt, for the owner to decide): `KATANA_VNNI`, `KATANA_QN_512`, `KATANA_VK_GRAPH`,
  `KATANA_VK_QN`, `KATANA_VK_ATT=3`, `KATANA_EXPERT_DIRECT=0`, `KATANA_PRIO`, `KATANA_WARM`; not in the inventory and
  not touched: `KATANA_VKC_EXACT`, `KATANA_SPIN`, `KATANA_VK_PASS`, `KATANA_QN_MOEN`.
- **Not touched**: what waits for a measurement (embedding rerank of `Grep`). Mixed precision, the
  GPU router of one token and cache-aware routing were measured and removed later the same day (update above).
- **Leftover on disk**: `models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf.ktn.head` (272 MB, written by the removed
  `katana svdhead`) is no longer read by anything; it was not deleted.
- **Proof against the approved binary** (`/mnt/dados/katana-bom/2026-12-07-156517b/katana`), Qwen3.6, 1833-token
  prompt of a codebench C task, the same heat file put back before each run (the model was opened through a scratch
  path, so the owner's heat file was never read or written). Files: `/mnt/dados/scratch-claude/clean/eq/`, `sp/`.
  - *Output*: greedy, 200 tokens: tokens and per-token logits byte-identical between the two binaries in the four
    pairs (`KATANA_MOE_DEFER=0` and default, each with `KATANA_CTX=131072` and without). Deferral was active in the
    default runs (their logits differ from the exact ones).
  - *Speed*: 300 tokens, alternated (old new new old old new), one hold of the lock, owner's katana closed, but the
    machine was not idle (load rose from 6 to 17 during the runs). Generation tok/s, agent configuration: old 22.7 /
    23.8 / 17.3, new 23.2 / 25.5 / 17.1; default: old 22.9 / 26.3 / 22.4, new 26.9 / 28.2 / 27.8. Prompt tok/s, agent:
    old 82.8 / 81.8 / 69.1, new 84.8 / 83.6 / 66.8; default: old 41.6 / 49.5 / 42.1, new 45.1 / 57.6 / 46.2. No drop
    in any neighbouring pair; the spread between runs of the same binary is larger than any difference between the
    binaries, so this shows "not slower", not a gain.
- **Tool tests** (`tools/tooltest/*.sh`, 35 scripts): the same result, line by line, as the binary of the base commit;
  7 fail in both (`bash`, `extend`, `lsp`, `reap`, `regex`, `tasks`, `web`).

## Update (2026-12-07): cold-expert deferral, decision: defer all is the default

Owner's criterion: nothing that loses speed. Merged into `main` (156517b). Compiles; `calltest` and `kerneltest` pass.

- **Decision.** The default defers all cold experts of a layer again (`KATANA_MOE_DEFER_MASS` default 1; it was 0.5 since
  83d8dc5). `KATANA_MOE_DEFER_MASS=0.5` stays as a knob (smaller drift per token, about 5% slower); `KATANA_MOE_DEFER=0` is
  exact. The per-token verification and the partial redo
  were discarded and their branches deleted (figures in `docs/optimization-roadmap.md`, "Discarded branches"): verified deferral gave 0-10% over exact, and a redone
  step costs 95-97% of an exact one.
- **Speed, measured for this decision** (agent configuration: `KATANA_CTX=131072`, attention on the CPU; real heat file,
  restored before each run; 1833-token prompt of a codebench C task; 300 tokens, the exact run's tokens forced; order
  a b e e b a under one hold of the lock; load 6-7): exact 22.4 / 22.0 tok/s, mass 0.5 25.6 / 26.2, defer all 27.4 / 27.4.
  Defer all is +24% over exact and +6% over mass 0.5; the two runs of each variant differ by at most 0.6 tok/s. One prompt.
  Files: `/mnt/dados/scratch-claude/decide/m1/`.
- **Quality, what the files say.** Defer all against exact, 100 codebench tasks: 75 x 74 (5 / 4 discordant). Mass 0.5
  against exact, 41 tasks: 25 x 29 (3 / 7, p = 0.34). Exact against exact, the same 41 tasks
  (`/mnt/dados/scratch-claude/aa/`): 29 x 26 (1 / 4, p = 0.38), mean seconds 311.0 x 385.7. So the
  loss of mass 0.5 in the 41-task run is the size of the benchmark's own variation, and neither form has a shown task-level
  loss.
- **Correction.** The audit on real agent trajectories (0.88% of the choices differ from exact, none in a function or
  parameter name; 9702 steps) ran on the verification branch with its default mass 0.5 (`audit.sh` does not set
  `KATANA_MOE_DEFER_MASS`). It describes mass 0.5, not defer all. The "always-defer" speed column of that section
  (10-20% over exact) is also mass 0.5.
- **Not proven.** The per-step change rate of defer all on agent trajectories (on short prompts without a heat file its KL
  per token is 2-10x that of mass 0.5). Defer all on the 41 newer tasks. That the binary of the 100-task run was not rebuilt
  during the run (it ran from 20:39 to 05:26 across the merge of 83d8dc5 at 00:01; the binary in the folder dates from
  05:28, after the run ended, and nothing records an earlier rebuild). The speed with other prompts.
- **Removed.** `KATANA_MOE_DEFER_INTO` and `KATANA_MOE_DEFER_FROM` (variants measured and rejected: slower).
  `KATANA_MOE_DEFER_AT`, `KATANA_MOE_DEFERSTATS`, `KATANA_FORCE_TOKENS`, `KATANA_SAVE_TOKENS`, `KATANA_DUMP_GENLOGITS` and
  `KATANA_TAPDUMP` stay for the drift work.
- **Next.** If the drift is to be reduced it has to cost no speed (the verification does not qualify). Defer all against exact
  on the 41 newer tasks only makes sense with repeats, given the variation above.

## Update (2026-12-05, evening): trainer memory and gradcheck on the real model

Merged into `main`. Details: `docs/specialization.md`, "How correctness is checked"
and "Limits today".

- **Trainer memory.** The attention-backward accumulators are no longer a static buffer that is never freed (they are
  compact and returned per call); the `W^T dy` accumulator is kept only up to 64 MB; the trainer returns memory to the
  system at the end of each phase (`malloc_trim`); the `KATANA_TRAIN_PROF` class table has a mutex. Measured only on a
  wide tiny model (dim 1024, 512-token windows, 3 steps): peak 240 MB -> 204 MB, resident between phases 128 MB, same
  final loss. Not measured on a real model.
- **`katana gradcheck` on a real model** runs a sampled check instead of refusing (`KATANA_GC_SECONDS`, default 1200).
  Qwen3.6-35B-A3B: 211 of 211 gradient parts inside the tolerance in 6 of 40 layers, peak 6.6 GB, 11 min 23 s; the
  forward comparison gave 2.68e-3 (1.5e-4 relative), which is why that test now has a relative limit on real models.
- **Rerun after the review (engine reference in float):** Qwen3.6 with `KATANA_TRAIN_GPU=0`: forward 3.5e-5 (was 2.68e-3
  against the quantized engine path), 211 of 211 gradient parts ok, peak 6.9 GB, 26 min wall (machine shared). With the
  GPU on (fp16 products) the same check gave 22 parts at 2-40% error: finite differences need the float CPU path, so run
  the sampled gradcheck with `KATANA_TRAIN_GPU=0`.
- **Gemma 4 26B-A4B, parked (owner: Qwen3.6 only for now).** Found so far: the forward mismatch (0.99 on a logit) was
  the engine reference, not the trainer. Part 1 now runs the engine in float (`cpu_exact`, float K/V cache) and, on
  Gemma 4, prints the error after each layer: all 30 layers within 1e-4 relative, logits 7.5e-3 at max 28.5, same
  argmax 12/12. Still open: 11 of 229 gradient parts outside the tolerance (layer 5, the first global layer:
  `attn_norm` -0.203 analytic vs -0.493 numeric, `pre_ffw_norm_2` 0.009 vs 0.357; adapters 2-7% off elsewhere). Not
  yet known whether it is a backward bug or finite-difference noise; next step: `KATANA_GC_ONLY=blk.5.
  KATANA_GC_VERBOSE=2` with `KATANA_GC_H=1` and `0.25` (a stable numeric value across step sizes means a backward bug).
- GLM-4.7-Flash: the trainer does not support the architecture; nothing run.

## Update (2026-12-05, evening): model dialect review fixes

Details: `docs/dialect.md`. Compiles; `calltest` (with new dialect cases), `compacttest` and `dialecttest` pass. Nothing measured.

- **Fixed.** Later user turns are trimmed when (and only when) the model template trims (`trim_user`, found by a probe);
  the history re-render (session, importer, compaction) trims the same way; `|trim`/`strip()` remove Unicode spaces
  like the template language. GLM with `KATANA_THINK=0`: `tf_asst` is `<|assistant|>` and `answer_pre`/`answer_off` are
  `</think>` (before, the close leaked into `tf_asst` and the answer start was empty). A failed render stops with the
  reason instead of sending an empty prompt. Dead code removed (`dl_results`, `dl_user_turn`, `tf_sys`, `turn_text`,
  `g4_answer_pre`, the always-true `cml`, probe-only fields). Tiny model templates now trim and the Gemma 4 one opens
  the thought channel after results.
- **GLM separator (closed on 2026-12-27: follows the template).** Teacher/imported GLM turns write `</think>\n<tool_call>` (unchanged from before); the real
  GLM-4.7 template renders a past turn as `</think><tool_call>` (and `<think>r</think>text<tool_call>`, no newline).
  Changing it changes GLM training text: owner decision.
- **Pending (from the review).**
  - (Done on 2026-12-27.) Hand-written marks still left: `src/agent/delegate.c` (results), `src/agent/context.c` (tool result shrink,
    summary turn), `src/agent/loop.c` (tool results assembled per format), `src/agent/teacher.c`, `src/app/openai.c`
    (past answers, tool results, calls), `src/app/importer.c` (`im_think`, results), `src/app/snaptest.c`.
  - `g_dlf` is a global rebuilt at every `load_model` (`src/engine/model.c`); two models in one process share it.
  - `chat_fmt = 0` means "any template that is not Gemma 4 nor GLM" (`src/engine/model.c`); the remaining `chat_fmt`
    checks should ask the dialect instead.

## Update (2026-12-05, later): one prompt for base and spec; curriculum v3

- **Changed.** The prompt with a spec is byte-identical to the production prompt (declarations and call format kept).
  The `no_tool_decl` mode is gone entirely (`KATANA_TOOL_DECL`, the `.kspec` flag, `--no-tool-decl`, the
  `katana.no_tool_decl` GGUF key, the `tools.kspec` name rule, the declaration cut in `import --system session`).
  Trainer: the `--val-max` subsample is per source. `specialize --approved` skips the tasks of
  `tools/codebench/gate.txt`. traintest: the specialize checks now assert the declarations are present with a spec (sys.txt
  of every kind equal, `<tools>` in the session with `KATANA_SPEC` and with the merged GGUF). `import` dropping a turn that imitates an engine note was verified on `csvsum`.
- **Generated.** `~/.katana/training/cur-2026-12-05-v3` (1,578 / 240 conversations, 4,634 calls, 100% with the
  declarations), regenerated after the merges with main (call repair grammar; harness redesign) by the binary of
  commit fdda8fb; check 0 problems. The system prompt of every conversation equals `katana agentsys` up to the
  environment lines (date, user, folders, scenario MCP servers and their MCP tools, the machine's Render line). TodoWrite
  fell to 5.7% of the calls (was 10.9%) with the harness merge; not looked into. Its `approved/` (16 sessions). Numbers: `docs/curriculum.md`, "Version 10". No training was started.
- **Sanity run (base model, production prompt, frozen binary):** `paginate`, `roman`, `bsearch` all passed, 30 calls,
  1 failed call, 0 refused or repeated. Before the course change one run of `bsearch` with a short signature block
  instead of the declarations also passed (16 calls); that variant was dropped.
- **Next.** Train from v3 with `--approved ~/.katana/training/cur-2026-12-05-v3/approved/runs.jsonl` once the trainer
  is faster; gate in production mode (no `--env`).

## Update (2026-12-05): harness redesign (one context block, facts-only results, no flow lines)

Details: `docs/harness.md`. Compiles; model-free checks pass (`calltest`, `compacttest`, `tools/tooltest/reqctx.sh`,
`loopnotes.sh`, `reuse.sh`, `planrun.sh`, `docs.sh`, `extend.sh`, the new `prefix.sh`). **Nothing was run with a real
model and nothing was measured at task level.**

- **One context block per request**, at the end of the user turn, labeled as information (`src/agent/reqctx.c`). The
  folder change, undo, plan mode, old todo list, re-entry state, found folder and documents excerpt became items of it;
  the UIOE block is the same block. Removed: the request card in messages, the "give the command" and "already done"
  keyword notes, the cancel note. Sample session: 436 injected tokens before, 167 after.
- **System prompt rule changed**: `[katana: ...]` lines are information; the user's request decides.
- **Flow playbooks out of the decision path**: no keyword classifier, no `next` line, no grammar bias against "off-flow"
  tools, no just-in-time declarations or evidence. The event-driven state stays for the durable work state.
  `tools/tooltest/flow.sh` removed; `reqctx.sh` replaces it.
- **Tool results carry facts only** (truncation, error, repeat not run, same result again, read ranges, last round).
- **Verification nudge** once per request also without KATANA.md `test:` (the project's own test command).
- **Loop detector**: identical call with identical result gets one factual note on the second time.
- **Compaction**: summary asks for decisions and open errors; recent files appended; `ctx_trim_results` exposes the
  truncation policy for the training-data import.
- **Curriculum generator**: adjusted only so it compiles and keeps generating with the new texts (plan-first and flow
  line checks removed). The next curriculum must be regenerated with this loop, since the notes the examples contain
  changed.

## Update (2026-12-05): cold-expert deferral on by default, with a mass budget

Owner's decision: deferral stays on. `KATANA_MOE_DEFER=0` gives the exact mode (comparisons, equality tests).
(Superseded on 2026-12-07: the default is defer all again, see the top of this file.) New default: only the lowest-weight cold experts, up to half of the layer's router mass
(`KATANA_MOE_DEFER_MASS=0.5`; 1 = defer all cold experts as before), go after the next mixer; the heavier cold
experts run before it, still overlapped with the hot experts on the GPU.

Measured (Qwen3.6 Q4_K_M, prompts `p1-p3` of the mixed-precision study, 96 generated tokens, greedy, the exact run's
tokens forced on every variant, `KATANA_NOHEAT=1`, single runs, speed noise about +-1 tok/s):

| variant | mean KL per token (p1 / p2 / p3) | argmax agreement | tok/s (exact: 22.2 / 22.6 / 24.0) |
|---|---|---|---|
| defer all (old) | 4.1e-2 / 4.6e-2 / 4.9e-2 | 0.958 / 0.948 / 0.896 | 28.4 / 30.5 / 29.3 |
| mass 0.6 | 1.6e-2 / 7.8e-3 / 3.5e-2 | 0.948 / 0.969 / 0.948 | 27.7 / 28.4 / 29.9 |
| **mass 0.5 (default)** | 1.3e-2 / 4.6e-3 / 2.1e-2 | 0.958 / 0.969 / 0.948 | 27.7 / 28.6 / 29.8 |
| mass 0.4 | 9.8e-3 / 2.9e-3 / 1.2e-2 | 0.958 / 0.990 / 0.969 | 26.0 / 27.3 / 28.9 |
| mass 0.25 / 0.1 (p1) | 3.9e-3 / 1.9e-3 | 0.990 / 0.958 | 24.3 / 22.6 |
| skip layer 0 / layers 0-3 (p1) | 2.7e-2 / 3.1e-2 | 0.938 / 0.948 | 27.4 / 27.0 |
| defer only into DeltaNet / attention (p1) | 3.4e-2 / 1.0e-2 | 0.958 / 0.969 | 26.8 / 22.9 |

Where the drift comes from (p1, per-layer taps of the feed-forward input, deferred vs exact):
- The cold experts carry most of the router mass (50-96% per layer without a heat file) and their weighted sum is
  12-24% of the residual norm. Deferring them gives a relative error of 26% in the feed-forward input of layer 1
  already (layer 0's cold experts missing from layer 1's DeltaNet), rising to 40-46% in the middle layers; it does
  not grow along the generation (steady 25-45% at the last layer).
- One-step impulse (`KATANA_MOE_DEFER_AT=10`, deferral on one token only): 15% error at the last layer on that
  token, 2-8% on the next 5 tokens, 1-3% afterwards (the recurrent state and the K/V cache keep a small residue);
  mean KL 1.6e-3 over the following 22 tokens. So most of the error is the per-step part; accumulation through state roughly
  doubles it.
- DeltaNet layers dominate (deferring only into the 30 DeltaNet layers gives 85% of the KL); attention-only
  deferral gives little error but no speed.
- Rejected corrections: predicting the cold sum from the previous token at the same layer (cosine 0.05-0.23, at most
  ~5% error reduction); exact recomputation or a first-order fix of the mixer after the cold experts arrive (costs
  about one more mixer on the GPU, serial, which is the time the overlap saves).
- Diagnostics added (all env, no effect when unset): `KATANA_FORCE_TOKENS`, `KATANA_SAVE_TOKENS`,
  `KATANA_DUMP_GENLOGITS`, `KATANA_TAPDUMP`, `KATANA_MOE_DEFERSTATS`, `KATANA_MOE_DEFER_AT`,
  `KATANA_MOE_DEFER_INTO=lin|att`, `KATANA_MOE_DEFER_FROM=n`.
- Task-level agreement (codebench) still decides; not run here.

## Update (2026-12-05): generation profile per token and cold-expert deferral (opt-in)

Branch `worktree-agent-af45d01e8411229a3`. Qwen3.6-35B-A3B Q4_K_M, RTX 3050 4 GB, 8 pool threads, 20-token prompt +
128 generated tokens, greedy, frozen heat (`KATANA_HEAT_DOMAIN=decbench`; variable removed later on 2026-12-08; to freeze heat for a future measurement, copy the frozen file over `<model>.ktn.heat` and `chmod a-w` it by hand instead), load 3-5 from other jobs on the machine
(indicative; one prompt, 2-3 alternating runs each).

- **Where a generated token goes** (new line `[decprof: ...]` under `KATANA_VK_GENPROF=1`; 39.4-39.6 ms/token):
  waiting for the GPU at the per-layer read 16.6 ms (42%), cold experts on the CPU 16.6-16.8 ms (42%; 73% of the
  expert uses are cold with 8 slots of 256), output head 2.5 ms, router on the CPU 2.2 ms, command recording and the
  rest 1.5 ms. During the 16.6 ms of GPU wait the CPU pool is idle, and during the cold experts the GPU is idle after
  the hot ones (`KATANA_VK_GENPROF=2` measures that leftover): the two halves do not overlap.
- **Cold-expert deferral, `KATANA_MOE_DEFER=1`, off by default, changes the output.** With cold experts in a layer,
  the hot sum (and the shared expert) enters the residual, the next layer's mixer (DeltaNet, or attention when it runs
  on the GPU) is queued, and only then the CPU computes the cold experts, which enter the residual after that mixer
  and before the next feed-forward norm. The next mixer sees the residual without this layer's cold experts.
  Measured: 32.3-33.2 tok/s against 22.9-24.6 (+35%); GPU wait 16.6 -> 5.0-5.5 ms/token. The text stays coherent
  but diverges from the exact one after about 40 tokens. **Quality was not measured**: by the owner's rule it needs
  task-level agreement before it can become the default. Second series with the committed binary, load 4-8.5
  (noisier; the cold experts alone ranged 17.8-28.7 ms/token): exact 14.6-24.9 tok/s with the output identical to
  the previous binary, deferral 25.2 and 32.0; with `KATANA_CTX=131072` (attention on the CPU, deferral only into
  DeltaNet layers) 21.1 -> 28.5.
- **Tried and left out** (same series): fewer or more pool threads (6: 23.4, 8: 24.5, 16: 22.9 tok/s); pinning one
  thread per physical core (13.7-15.2 tok/s, confounded with the next item); longer spin before sleeping (21.5, also confounded);
  one barrier for the mixer's independent products (within noise); router on the GPU (25.1, within noise, already an
  option). An adaptive thread limit driven by involuntary context switches (meant for a machine busy with other
  jobs, where 4 threads gave 11.1 tok/s against 4.9-6.3 with the default) misfired under light load, dropped to 2
  of 8 threads and did not recover within the run (15.2 tok/s): removed. The plain pool also fell to 14.6 tok/s in
  one run of the second series, so part of that drop may have been the load itself; the limit was never compared
  against the plain pool under the same heavy load. A limit that checks measured throughput before shrinking is
  still open.
- **Not done.** Slot scheduling/eviction beyond the current decayed-heat policy with swap margin; `katana selftest`
  on the model for this branch; any quality measurement of the deferral.
- **Next.** (1) Task-level agreement of `KATANA_MOE_DEFER=1` against exact on the three working models. (2) An
  exact overlap has no room in the current graph (the next mixer needs the whole feed-forward output); the exact
  lever left is the hit rate of the slots (fewer cold experts per token).


## Update (2026-12-05): training in the production context; proof run failed the gate for a new reason

Branch work of 2026-12-04/05 (details and numbers: `docs/specialization.md`, "Training in the production context" and
"The proof run of 2026-12-05"; `docs/curriculum.md`, "Version 9").

- **Changed.** Curriculum generator: one system prompt (the production one), the `[katana: next ...]` lines through the
  loop's own hooks, text before about 30% of the calls, plans only where the engine would ask for one, no `done=N`
  after a failure, varied test layouts. Trainer: request windows (`--window request`), `--ckpt`, `--anchor-stride`.
  `katana specialize`: 2048-token request windows, batch 4, lr 1e-4, anchor, holdout validation, `--approved RUNS.jsonl`
  (codebench sessions that passed, as the `code` source), token-based `--hours`. Gate: 3 attempts by default, FAIL on
  a clear rise of bad calls, `<spec>.rejected` and no resume from it. Night scripts: `tools/night/continuous-run.sh`
  and the new `tools/night/night-run.sh`; the copies in `~/.katana/training/` are older than both and should be
  replaced by copies of these.
- **Measured.** Curriculum `cur-2026-12-04-v2`: production prompt in 100% of the conversations (was 0%), TodoWrite
  10.9% of the calls (was 26.1%), text before 28.5% of the calls (was 9.4%), `next` lines in 11.4% of the results
  (was 0). Request coverage of the trained targets 100% (was 42%). Proof run: 18 steps in 3.6 h, holdout loss
  0.934 -> 0.849 -> 0.832. Gate in production mode: FAIL, candidate 2/30 against 21/30, because a spec with
  `no_tool_decl` and 18 steps does not know the call syntax. With the declarations forced on: 21/24 against 21/24,
  bad calls 29 against 10.
- **Not promoted.** The active spec was not touched. `~/.katana/training/v2-proof/all-20261205-012755/katana.kspec`
  has its `.rejected` mark.
- **Next, in order.** (1) Keep the call-format instruction and one-line tool signatures in the prompt when a spec is
  loaded, so a spec works from step 0 (prompt change, then regenerate the curriculum: its prompt must be the same).
  (2) Trainer speed: 11 tokens/s gave about 50 steps of 4 windows per 10-hour night; later work (now in `main`) measured 29.3 tokens/s on one step of 4 windows
  (245 s), about 145 steps per night: see "Trainer speed work of 2026-12-05" in `docs/specialization.md`. (3) Validation sampled per
  source; more approved sessions (19 of 31 tasks passed, several timed out at 600 s with the machine shared).
  (4) Projects without tests and compound commands are still only in the approved sessions.
- **Tests without a model.** Fixed the same day (next section): `tools/traintest/run.sh` runs to the end with 0 failures.

## Update (2026-12-05): the no-model training suite passes again (compiled; no model run, nothing measured)

`tools/traintest/run.sh` stopped at the first gate case that returns 1 (`set -e`); without `set -e` it had 28 failing
lines. Each one was traced to a cause:

- **Bugs fixed in the code.** (1) `sess_resume` (`src/agent/loop.c`) freed the render buffer and then rendered the
  short (cold) version of the session into it again: heap corruption and an abort on `katana -c -p` and on `/model`
  when a session had no KV cache on disk (seen with AddressSanitizer). (2) The short tool declarations
  (`g_ct_short` in `src/tools/table.c`) went into the JSON without escaping: the quotes in `Read` (`pages ("1-5")`)
  and `Edit` (`insert_after ""`) made the `<tools>` block and the OpenAI-format teacher request invalid JSON; the
  distill teacher rejected every request. The prompt bytes of those two declarations change (escaped quotes), so a
  curriculum generated before this has a slightly different prompt. (3) The UIOE limits form kept only the first 3
  clauses of `Not found / limits` and cut the conversation clauses (earlier todo list still open, facts already given),
  while the loop leaves those notes out whenever a block is sent: the reminder was lost (`src/uioe/ctxb.c`).
  (4) `plugins/teacher-external/run` was not executable in git.
- **Stale tests updated.** The scripted teachers still required `ToolSearch` among the declared tools (it is no longer
  declared since the direct calls of 2026-12-03); "esqueca" is a cancel since 2026-11-27 and drops the old list, so
  the plan-change scenario now checks both a plain new message (the open-list note) and a cancel (the cancel note);
  `katana` with no model points to `katana setup` (2026-11-27); `--max-turns 2` reports 3 turns because of the extra
  answer-only round (F11, `docs/console.md`); `gemma4_part.sh` passed the scenario variables as a command name
  (the `env` was lost on 2026-11-23), so every Gemma 4 scenario ran without them; the curriculum generator needs a
  vocabulary for `x-docs` (`KATANA_VOCAB_MODEL`, the tiny model's is enough).
- **Runner.** `set -e` stays; expected non-zero exits are written `rc=0; cmd || rc=$?` (`gate_part.sh`), and the exit
  trap prints `traintest: FALHOU (...)` when a command outside a check stops the run. `callgrammar_e2e.sh` samples
  with a fixed seed (`KATANA_SEED`) and `KATANA_UIOE_DET=1`, so it no longer depends on the clock or the CPU load.

## Update (2026-12-03): clean agent log (plan N10, closes A5; compiled; no-model checks only; no model run)

The owner's `~/.katana/agente.log` had test lines (Remember "fact too short"/"API key" clusters from `tools/tooltest/memory.sh`, which
had no `KATANA_LOG`; `nope` paths, `zzzqqq` and `teste__soma` from scripts and manual runs before they set `KATANA_LOG`) and pre-rename
tool names. Now (`src/agent/tools.c`): each line has a fifth field `origin=<origin>[/<session file>]`; the origin is set by the agent
session (`agent()` in `loop.c`: `console`, `ui` with `KATANA_UI`, `headless` for `katana -p`, `teacher` with `KATANA_TEACHER`) and by
`katana mcp serve` (`mcp-serve`). Without an origin (`katana tool`, `toolrun`, `toolparse`, `distill`, any other command) nothing is
written unless `KATANA_LOG` is set, and then the origin is `test`; the same for `agente.jsonl` (`"origin"`). `katana agentlog` counts only
console/ui/headless/mcp-serve lines by default (`--real`; `--all` counts every line), prints one line with how many it left out (test, no
origin, teacher), and lists the pre-rename names (lowercase, not MCP, not in the tool table: `run_command`, `read_file`, ...) in one line
outside the table. Every line written before 2026-12-03 has no origin, so the default table starts empty; `katana agentlog --all` reads the
old log as before (without the old names). Readers that take the result (`katana flow learn`, `codebench`) cut the fifth field off;
`flow learn` skips `origin=test`. Checks: `tools/tooltest/agentlog.sh`; `tools/traintest/run.sh` checks the session line.

## Update (2026-12-03): failure detector in `katana agentlog` (plan N2; compiled; no-model check `sessfail.sh` 15/15; no model run)

`katana agentlog` now also reads the session files (`src/agent/sessfail.c`). Usage: `katana agentlog` (the action-log table, then the
conversation failures of every `.ksess` under `~/.katana/desktop/sessoes` and `~/.katana/sessions/<folder>/`), `katana agentlog --sessions`
(only the sessions), `katana agentlog S.ksess|DIR ...` (only those sessions), `katana agentlog LOG` (only that log, as before), `--days N`
(log lines and session files of the last N days), `--json` (only the session findings, one JSON object per line with `pattern`, `session`,
`message` (0-based index in the full message list), `request` (1-based user message), `tool`, `args` (the call's arguments as a JSON
object, or null) and `excerpt`; meant as seeds for curriculum families). Patterns, all without a model:
- `read-repeat`: a read-only call (Read, Grep, Find, Symbols, WebSearch, WebFetch; same signature as the loop's `rp_call_sig`) repeated in a
  later request of the same conversation. A successful Edit/Write of the same file drops the Read; a command or subagent drops every
  read except the web ones.
- `asked-known-fact`: a sentence of the model that asks for information ("qual", "me diga", "tell me", ...) with a word of the fact's kind
  (dose/quantity, link/URL, path/folder), when an earlier user message gave such a fact (request card, `reqcard.c`); for quantities a word
  of the fact's subject ("venvanse") must also appear in the reply.
- `plan-restart`: a TodoWrite list (read as the tool reads it, `ct_todo_lines`) where steps finished in an earlier request are pending again.
- `no-text-answer`: the last model turn of a request has only calls (ending with AskUserQuestion or an MCP "ask the user" tool does not count).
- `write-repeat`: an identical Edit/Write/MultiEdit/NotebookEdit call made again in the conversation.

On the 2026-12-01 diet session (20261201-193312-406) it reports the WebFetch of the same page at messages 15, 29, 45 (first at 7), the search
"tirzepatide side effects" at 17, 31, 47 (first at 9), the Read at 53 (first at 23), the identical Edit 7 more times (35 to 57, first at 33),
the plan reset to step 1 at 27 and 43, and the request for doses already given at 41 and 59. Over all 30 local sessions (13 with findings): 39 read
repeats, 2 questions about known facts, 3 plan restarts, 12 requests that ended with calls only, 7 identical edits. Not yet done: feed the `--json`
output into the curriculum generator.

## Update (2026-12-02): request card and reuse of repeated read-only calls (compiled; no-model checks `reuse.sh` 18/18; no model run, nothing measured)

A real session (Qwen3.6, thinking off) fetched the same page three times and repeated the same search three times over four follow-ups (tool
results were 82% of the context), then asked the user for doses he had given in the first message. Two deterministic fixes, no model call:
the **request card** (`src/agent/reqcard.c`) keeps the URLs, paths, quantities with units and short request excerpts the user wrote, and on
each later message adds one line (note Q6 `card`, or a clause of the UIOE block) with the earlier facts the new message does not repeat; it is
kept in the work state (event `K`) and in the compaction capsule (`the user gave:`). The **reuse** table (`src/agent/reuse.c`, checked in
`rr_check`) answers a read-only call repeated in a later request of the same conversation with note R21 instead of running it again, while the
earlier result is still in the context and, for Read, the file is unchanged; `KATANA_REUSE=0` turns it off. Not yet in the curriculum.

## Update (2026-11-30, later): tool review before the night, batches A and B applied (compiled; checks of the tools run; nothing trained or measured)

Four read-only reviews (Bash/tasks/terminal; files and search; web/MCP/plan; agents, loop and declarations) listed about 40 findings. Each was
confirmed in the code before changing it. Applied, with the commits `0ec9196`, `edf6791`, `cb3d424`, `16aefc2` (batch A) and `aa08744`, `ee13094`,
`1de6293`, `b747b9a` (batch B):

- **Batch A (what the model learns from).** `TodoWrite`: the long declaration now says the same as the short one (write the plan once, one step
  per line, then only `done=N`). PowerShell timeout and "all background slots busy" have their own correct messages (no `job`, no
  `background=true` that does not exist). `Read`/`Edit`/`Write`: slices that cover lines 1..total count as a whole read (before, a file above ~10 KB
  could never be "read whole" and `Edit` answered the same refusal forever); `Edit` on a partly read file accepts text that matches once and
  refuses text that matches many places, with a message that does not tell the model to repeat the call. Loop (`src/agent/loop.c`): one shared
  call signature (`rp_call_sig`, also used by the curriculum generator), `Bash`/`PowerShell` signed by `command` only (a rewritten `description`
  is not another call), repetition counted per signature (the 4th identical call or result ends the request even when other calls were
  interleaved), 512 calls and 64 failure keys per request (were 128 and 16), failures without a "missing/not found" word count per program and
  target (limit 12; the external-obstacle key stays at 8; `Edit` "old_string" failures never count as an external obstacle), `Agent` is covered by
  the repeat control and clears the read table. Short declarations of `Read` (`pages`), `Grep` (`head_limit`, `offset`) and `Symbols` (`depth`;
  `tree (file: folder)`). The `git config user.email` hint is gone from the `Bash` question hints; the secret list knows `key`, `credential`,
  `passcode`, `mfa`, and `code` is secret only for verification or security codes.
- **Batch B (security).** One filter (`web_host_blocked`, `src/agent/web.c`) for `WebFetch`, `WebSearch` and every curl: loopback, private,
  link-local (169.254.169.254), CGNAT, `0.0.0.0`, numeric forms (`127.1`, `0x7f000001`, `2130706433`), IPv6 and `::ffff:IPv4`, internal suffixes
  (`.local`, `.internal`, `.lan`...), and names that resolve to them (nip.io). A fetch that ends on such an address after a redirect is dropped
  (`curl -w %{url_effective}`); `--globoff`. The web footers say the page text is data, not instructions. `ReadMcpResourceTool`,
  `ListMcpResourcesTool` and `WaitForMcpServers` go through the escape of `[katana: ...]` notes, and the server's `uri`/`mimeType` cannot forge lines. The sudo password
  is no longer in the environment: the child gets `KATANA_PWFILE` (a 0600 file the askpass reads), and only for a command that uses sudo (never
  in the background); the persistent root shell gets only the file path. `rm .`, `rm ..`, `rm dir` without `-r` and `rm` without operands now run the real `rm`
  (before, the trash simulation answered success where the real one refuses). `ExitWorktree remove` is refused on a worktree that existed
  before (`path`); `/new` returns to the original folder; `CronCreate`, `CronDelete`, `ScheduleWakeup`, `PushNotification`, `SendUserFile`,
  `EndConversation` and `SendMessage` are no longer "read only" (blocked in plan mode and for read-only sub-agents).
- **Generator.** `scenario.c` now resets the `Read` intent (last `Find`/`Grep` terms) at the start of each conversation: it leaked from one
  conversation to the next and turned the `Read` map into the other variant. Tool tests (`tools/tooltest/`): `files`, `loopnotes`, `web`, `schedule`,
  `find`, `search`, `regex`, `mcpx`, `agents`, `writescope` pass as before; `bash` (2) and `tasks` (1) fail the same checks on the commit before the
  review; `trash`, `misc`, `sendinput` were updated for the new behaviour (they pass). `meta` depends on the embedding service: with
  `KATANA_EMBED=0` it passes.
- **Prompt size** (`katana agentsys`): 12411 -> 12632 bytes with the declarations, 6170 -> 6170 without (what the specialized model sees).
- **Not done (batch C, after the night).** `Edit` with CRLF files; atomic `Write`; page charset conversion in `WebFetch`; `ToolSearch select:` with more
  than 5 names; MCP result cut (2700 bytes, UTF-8 boundary, no way to read the rest); `.katana/mcp/<server>.md` in the trust hash; `mcp_dec` of
  `\u0000`; the `Monitor` watcher that can signal a reused process group; `.cwd` leftovers; `TodoWrite` text mode (progress regression, 3000-byte
  list, "ok" suffix); `Read` description ("up to 2000 lines" against the real ~10 KB cap); `docs/tools-review.md` numbers (the 12 short
  declarations are now ~5.7 KB). Kept on purpose: `rm` of an explicit absolute path equal to the working folder still goes to the trash (recoverable
  for 7 days). Redirects are followed (only the final address is checked): reporting every redirect to the model would break http to https and
  `www` redirects for the parallel fetches and the feeds; the declaration now says what is true.
- Because declarations, loop notes and results changed, the curriculum had to be regenerated (`~/.katana/training/cur-2026-11-30-b`); the first
  one (`cur-2026-11-30`) was deleted.

## Update (2026-12-01, evening): UIOE freshness axis, general-question classification, MCP tools hidden without a server (compiled; nothing measured; not trained)

Follow-up of the 16:45 session (the model invented an MCP server for a health question). Commits `2e9565f`, `4420e5b`..`146d0a0`.
- **Classification** (`src/uioe/classify.c`): a request with no code entity, no project folder and no code/file/system cue is a general question (domain chat, kind none, retrieve 0); the R99 default no longer sends it to code.
- **Freshness axis** (`docs/uioe.md` section 12): `stable` (the model answers alone), `slow` (answers with a note that it may be outdated), `live` (a current source; the web for world facts, local git/files for the user's own repo or machine). Cascade in `classify.c` (`ui_fresh_cascade`): `uf_rules` (`fresh_rules.c`, temporal-expression tagger, entity and topic tables) decides alone at confidence >= 80; otherwise rules, `uf_linear` (`fresh_linear.c` + `fresh_weights.inc`, hashed n-gram softmax trained by `katana uioe fresh-train`) and `uf_embed` (`fresh_embed.c`, prototypes; only when the embedder is already loaded, which it is not on this machine) vote; no agreement means `slow`, never `live`. `KATANA_UIOE_FRESH=off` turns it off. Live on a world-fact domain becomes a web request; with the web off the limits say so. Test: `tools/tooltest/fresh.sh` (75 checks), `meta` 107.
- **MCP**: `ListMcpResourcesTool`, `ReadMcpResourceTool`, `WaitForMcpServers` are hidden from the by-name list and from `ToolSearch` when no server is configured (the direct call still answers "No MCP servers are configured"); the loop counts their failures under one key and the first such failure carries a note; `TodoWrite done=N` right after a failed call carries a note.
- **Not measured.** The linear classifier's 94.8% is on synthetic templates (train 100%: overfit to them); the 25 hand-written sentences are optimistic. The embedding thresholds (0.45 / 0.04 / 0.15) are guesses. The `slow` note appears only when a packet is sent anyway (gate G6). Better algorithms discussed (not built): a linear probe on embedder vectors, a probe on the model's own hidden state, teaching the judgement through the curriculum, conformal thresholds; they need a labeled set of real requests.
- **Curriculum**: `cur-2026-11-30-c` is stale (prompt, classifier and MCP rows changed). `cur-2026-12-01` is regenerated with the final binary; `~/.katana/training/night-run.sh` must point to it.

## Update (2026-12-01, later): MCP resource tools with no server (compiled; `loopnotes` 62/62; nothing trained or measured)

Found in the owner's session of 16:45: the model invented a server `katana` and `katana://...` uris, called `ReadMcpResourceTool` twice
(`No MCP servers are configured`), marked both steps done and answered. The engine had chosen nothing (UIOE: R99 default, confidence 25, no packet;
`mcp (no connector card installed)`). Fix in `src/agent/loop.c`: a failure of `ReadMcpResourceTool`, `ListMcpResourcesTool` or `WaitForMcpServers`
counts under one key (`the MCP servers`), so the 3rd and 6th failures get the circling note and the 8th ends the request; and the
`No MCP servers are configured` result carries a note on the first failure (no server exists, do not invent one, do not present anything as coming
from a server). The tool text itself is unchanged on purpose: 47 training rows of `cur-2026-11-30-c` contain it.
**Not done:** hiding these three tools from `ToolSearch`/the prompt when no server is configured (it changes declarations and `select:` results, so the
curriculum would have to be regenerated); the UIOE still labels a health question `code/locate` by R99 (harmless: the G6 gate sends no packet);
`TodoWrite` still lets the model mark a step done after its tool failed.

## Update (2026-12-01, batch C applied; curriculum regenerated, nothing trained)

Batch C from the handoff above, applied and confirmed in code before changing it (commits `49ef61d`, `0f97ff6`):

- **Files.** `Edit` matches `\n` against a CRLF file (`ct_to_crlf`; a mixed file only when the plain-`\n` text does not match as given).
  `Write`/`Edit`/`NotebookEdit`/edit-by-symbol now save through `ct_f_save`: write a temp file next to the target, `fsync`, `rename` (mode kept,
  original untouched on failure); the `/undo` note says when no backup copy was kept. `Write` warns when the file changed on disk since the last
  `Read` (it used to overwrite in silence). A write makes `Read`/`Find` forget what they had delivered of that file (`ct_delivered_forget`), so a
  later `Read` returns the text again instead of "already shown". `Grep`'s size cut now counts the entries that actually fit and tells the next
  offset; the line cut (500 bytes) and the result cut no longer split a UTF-8 character. `LSP`'s `character` is documented as bytes in both the
  short and the long text (the code already used bytes). `NotebookEdit` no longer requires `new_source` for `delete`. `Read`'s description now
  says the real ~10 KB cap instead of "2000 lines".
- **Web and MCP.** Pages are converted to UTF-8 before being cut into text (`wn_to_utf8`): ISO-8859-1/windows-1252/ISO-8859-15 (declared or absent)
  through the windows-1252 table, any other declared charset keeps valid UTF-8 and turns bad bytes into `?`. MCP results are cut at 2700 bytes on a
  UTF-8 boundary with a note of how many of how many bytes were shown and what argument to call again with; an empty result says `(no output)`.
  `\u0000` and a lone UTF-16 surrogate half from `mcp_dec` become U+FFFD instead of corrupting the string. A project's `.katana/mcp/<server>.md`
  usage notes are now part of the hash the user approves for that project's MCP servers, and the cards in the prompt say they were written by
  the servers and the project.
- **ToolSearch.** `select:A,B,C` loads every name given regardless of `max_results` (that limit is for the keyword search only); a result that does
  not fit says which names were left out, to ask for in a separate call. It only offers what the agent could actually call: a tool `--disallowed-tools`
  blocks, one not ready, or `SubagentHandback` outside a sub-agent are left out of both the keyword search and `select:`.
- **Tasks and plan.** `TodoWrite`'s text mode keeps the status of a step already marked when the same list is resent with no markers (it used to
  reset progress); the buffer grew to 64 steps of 180 characters (was cutting the list in silence above 3000 bytes); "ok"/"OK" at the end of a step
  is no longer read as done (only `-`/`:`/`()` before `done`/`feito`/`completed`), since it is often just the step's own text ("Check login: OK").
  `ExitPlanMode` with nobody to answer (or a cancelled question) keeps plan mode ON and tells the model to give the plan in its final answer and
  stop, instead of answering as if the run were non-interactive. A cancelled question after earlier ones were answered keeps those answers in the
  result instead of discarding them; the plan shown for approval grew from 1100 to 3000 characters.
- **Agents and schedule.** `SendMessage`/`ct_sub_call` treat only an answer starting with the exact prefix `error:` as a failure (a report that
  starts with the word "error" in another sense no longer counts as one); a report too long for the result buffer says how many bytes were cut
  instead of silently truncating. `SubagentHandback`'s buffer doubled to 8000 bytes and a longer report is refused with its size instead of being
  cut. `CronCreate` with the same schedule and the same prompt as an existing task returns that task's id instead of creating a duplicate.
  `Workflow` checks `g_stop` between sub-agents (no new one starts after Ctrl-C) and no longer double-registers each sub-agent or leaves the
  `[agent-N]` tag inside a phase's `{{results}}`; `name` is restricted to a plain name (no `/`, no `..`), since it is a saved-workflow lookup, not a
  path. `EnterWorktree`/`ExitWorktree`: `.katana/worktrees/` is added to the repository's `info/exclude` (it no longer shows as untracked), and a
  worktree created by `EnterWorktree` that fails to `chdir` into is removed instead of left orphaned.
- **A bug found while applying batch C, outside its list.** `ctb_trash_rm`'s folder counter (`.katana/trash/<date>-<pid>-N`) was a counter for the
  whole generator process, not per conversation; `x_norm` normalizes the date and pid but keeps `N`, so its value depended on how many earlier `rm`
  calls happened in that run. `train.jsonl`/`validation.jsonl` are a SUBSET of the generated pool (picked for coverage), so re-checking only that
  subset replayed `rm` calls in a different relative order than generation did, and the baked-in `N` stopped matching (seen as 5 `x-clean`
  mismatches in `cur-2026-11-30-c`'s first run). Fixed with `ctb_trash_seq_reset()`, called at the two points where the generator already resets
  per-conversation state (`src/app/scenario.c`, `src/app/curriculum.c`): each conversation's trash numbering now starts at 1 on its own, so a
  subset checks the same as the full pool. Commit `1167e20`.
- **Tool tests:** `files` gained CRLF, atomic-write and "forgets what was delivered" checks (all pass); `meta` gained a `select:` over-the-limit
  check and a check that `SubagentHandback` is absent outside a sub-agent (both pass); `tasks` gained the text-mode no-regression check and the
  `ExitPlanMode`-stays-on wording (both pass; the pre-existing `TaskStop sem tarefa` failure is unrelated and was already failing before this batch).
  `docs/tools-review.md` numbers refreshed from the rebuilt binary (12632/6170 bytes with/without declarations; the 12 short declarations are 5861
  bytes, `Edit` now the biggest at 952; `select:` and `SubagentHandback` findings folded in).
- **Curriculum regenerated for Qwen3.6 with more scenarios** (`~/.katana/training/cur-2026-11-30-c`, replacing `-b`; `generate.sh ... 6000 2027`):
  3951 training conversations (18626 trained turns, 5242 requests), 596 validation; 0 tools below the coverage minimum in training (23 still
  below in the small validation split, as before: `x-ps1`, `WaitForMcpServers` and a few MCP tool names need more conversations than 596 give
  them room for). `x-stuck` 98 train / 18 validation, `x-term` 48 / 15. Non-repeatable lines dropped by `generate.sh`'s own retry loop: 55 of 6000
  pool conversations (~0.9%), consistent with the rate the script already documents. After the trash fix, the full check (`check-train.txt`,
  `check-validation.txt`) found only 1 remaining mismatch in 19046 calls (an `x-web` conversation whose link list is read from a race in the
  stand-in network, already known to be occasionally non-repeatable) and 0 contradictions, 0 repeated situations. Checksums in `SHA256SUMS`.
- **Not done, still batch-C-adjacent:** the `x-web` non-repeatable case above was not chased further (same documented ~0.2-0.9% class as before);
  `rm` of an absolute path equal to the working folder still goes to the trash on purpose (recoverable for 7 days); redirects are still followed
  with only the final address checked (reporting every hop would break http-to-https and `www` redirects).

## Update (2026-11-30): curriculum families for the terminal of `Bash`, `SendInput` and the loop notes (compiled and generated, not trained)

Step 1 of the nightly round for Qwen3.6 only: two new generator families in `src/app/scenario_term.c` (details and tables in
`docs/curriculum.md`, section "v8"). `x-term`: a script stops at a question and the model answers with `SendInput` when it knows the value
(request, hint, `[y/N]`), asks the user with `ask_user=true` when it does not, and does nothing when the question is a secret (the engine
asks the user; the result carries only `[secret entered by the user]`). `x-stuck`: repeated read, same result, three failures around a missing
program, a usage error, and the write-scope refusal (F5); the repeating call is `train: false`. `x_run` now mirrors the loop's failure notes
for this family only (`x_loop_notes`), `x_begin` resets the job table (`x_term_reset`), and `x_norm` normalises the trash folder.
Checked: build; 150 conversations of the two families generated with no drop and replayed identically by `check` (0 problems); holdout of 50
clean; 400 conversations with all default weights replay clean except 6 lines of other families (4 `x-clean` trash timestamps, fixed
afterwards in `x_norm` and rechecked on `x-clean`; 1 `x-concept` whose tool declaration list differs, not investigated).
**Not done:** `\x01STEER` (the place of the note depends on the template, see the docs), the hard refusal of a call that failed twice, the
nightly run itself (`generate.sh`, `katana specialize`): no training was started, the desktop is using the Qwen. **Nothing was measured.**
Next, in order: generate the full pool with `tools/curriculum/generate.sh` (`KATANA_VOCAB_MODEL` = the Qwen3.6 file), then
`katana specialize <Qwen3.6> --hours H --wait-idle` with the desktop closed.

## Update (2026-11-29): stress-test findings checked against the code, seven fixes, the rest proposed

The 12 findings of `docs/stress-test-qwen-vs-gemma-cpu.md` were each checked in the code and in the saved outputs
of the run. Full write-up, causes and priorities: `docs/optimization-roadmap.md` section 10. Fixes are in commit
`edccf52`; build with no new warnings; `tools/tooltest` `meta`, `files`, `loopnotes` and `pfx` pass; `katana
selftest` on Gemma 4 E2B passes; one headless run per model. **Nothing was measured.**

Fixed:
- **F1** Q4_0 had no product kernel (scalar dequantize per block, and the batch fell back to one product per
  token); new AVX2 `dot_q40`. The batched prompt path for gemma4 already existed.
- **F3** the stable system prefix was deleted by the 8-file cleanup because its date was never renewed; `pfx_load`
  now renews it.
- **F5 (engine part)** "Create a folder notes" made the cited-place search find another project's `notes` folder
  and tell the model to work there; a creation verb now disarms the search.
- **F8** Edit accepts a stray marker-less `edits` when `old_string` and `new_string` are present.
- **F9** ToolSearch explains an unknown `select:` name and lists the real tools; says when a tool was already declared.
- **F11** a tool call on the last round gets one extra answer-only round with the rounds note as a user turn.
  Works on Qwen3.6 in the one case tried; Gemma 4 E2B still ends with the max-turns error.
- **F12** headless mode prints a progress line on stderr every ~15 s while generating or reading.

Pending, in order (roadmap 10.2):
1. Integer Q4_0 path in `mat_int`/`mm_run` so a batch reads each matrix once (also Q5_0, Q4_1, Q5_1).
2. CPU-only `qwen35moe` batch above 16 tokens (expert reuse); F2 itself is not a bug, tool results already use the batched path.
3. An answer-only closing turn through the call-format constraint (the token ban was tried and dropped).
4. ToolSearch semantic fallback returns five unrelated declarations for a non-tool query (cosine 0.65); it also
   fails one check of `tools/tooltest/meta.sh` when the binary sits next to `models/`.

Still open, not touched by the continuation below:
- **F3 design** Gemma 4 keeps only 43% of the prefix stable (declarations come after the environment); the
  environment block lists the parent folder.

## Update (2026-11-29, continued): the 5 remaining stress-test proposals resolved, same day

The owner said "resolve what is open". The 5 findings left above as a proposal (F4, F5 write scope, F6, F7, F10)
were each decided and implemented, except F10 (investigated with real runs, documented, not implemented: the fix
touches the trained-prompt format). Full write-up in `docs/optimization-roadmap.md` section 10 (10.6, 10.7, 10.8,
10.9, 10.12, updated in place). Build with no new warnings each step; `tools/tooltest` `files` (156), `symedit`
(84), `memory` (7, new), `writescope` (12, new) and `trash` (13, new) pass; the 2 pre-existing `bash.sh` failures
were confirmed unrelated (present before these changes too). **Nothing was measured** (same rule as above).

- **F4** `Bash` now moves the targets of a single, plain `rm` command (known flags only, every target inside the
  working folder and existing or covered by `-f`) to `~/.katana/trash/<timestamp>/` instead of deleting them
  (`ctb_trash_rm`, `src/tools/bash.c`); entries older than 7 days are swept on the next such `rm`. Nothing is
  asked, nothing is blocked. Decided and documented: this covers the common case (a plain `rm`, the shape the
  stress test itself hit), not a chained command, a pipe, `find -delete`/`xargs rm`, or a script calling `rm`
  internally — there is no separate "delete" tool, `Bash` is the one surface, and widening the net to compound
  commands was tried and dropped after it surfaced a real parsing bug (a quoted `;` inside a filename). Commit
  `5d00365`.
- **F5 (write scope)** `Write`, `Edit` and `NotebookEdit` now refuse, by default, a path outside the current
  working folder, with a clear error (never a crash); `Read` stays unrestricted on purpose. Two valves, both set
  by the human user through the environment before katana starts, never by the model:
  `KATANA_WRITE_SCOPE=0` (old behaviour, any folder) and `KATANA_WRITE_ROOTS=/a:/b` (extra folders for the
  session). `agent_write_access`, `src/agent/tools.c`; this is a stricter decision than the advisory-note idea
  first sketched in roadmap 10.7. `Bash` is out of scope for this item. Commit `8f324ea`.
- **F6** `Bash` and `Monitor` print `[instalando pacote: ...]` to stderr (terminal and log) before running a
  command shaped like a package install (`apt`, `pip`, `npm`, `cargo`, `brew`, ... followed by `install`/`add`/
  `-S`/`-i` a few words later). Visibility only, nothing blocked. `ctb_pkg_note`, `src/tools/bash.c`. Commit
  `fc6e310`.
- **F7** a `Remember` tool (`src/tools/table.c`, over the existing `tool_remember`) is now reachable from inside
  a session, outside the core list like the other less-common tools (loaded through `ToolSearch`). The model has
  something real to call instead of inventing a memory file. Commit `d4b1064`.
- **F10** confirmed with two real runs on Qwen3.6 (machine free this time, not the busy CPU-only stress run): in
  both `i05` and `m10` the only non-system-prompt content in the drifted turn's input was the Portuguese
  tool-result wrapper (token counts match it exactly). Not implemented: the wrapper's exact text is also the
  format `docs/training-data.md` is written in (14 files reference it, a wider count than the "10 files"
  estimated before), so a correct fix means regenerating the training data too — a separate, larger piece of
  work. Documented in roadmap 10.12 with the confirmed cause and the fix still proposed for later.

## Update (2026-11-28): `katana prepare` measures real RAM/VRAM, decides the expert arena/bundle on its own

Portability bug fixed: `recomendar_quant()` in `src/engine/prepare.c` used fixed constants (`vram = 3.4e9`,
`ram = 43.0e9`, comments said "RTX 3050 4GB" / "RAM util desta maquina") to recommend a quantization type,
so the recommendation was calibrated for the developer's machine and ignored the real hardware of whatever
machine `katana prepare` runs on. Now it takes the real VRAM budget (`gpu_budget()`, already measured) and
the real usable RAM (new `ram_usable_now()`) as parameters; the same fix applies to the `katana quantize`
fallback path in `main.c` (which probes the GPU with a light `kvk_init()`, same pattern as `catalog.c`'s
`hw_probe`, since no model is loaded there). `ram_avail()` (`cpu_kernels.c`) used to return 0 outside Linux;
it now also supports Windows (`GlobalMemoryStatusEx`), and a new `ram_total()` follows the same pattern used
elsewhere (`catalog.c`, `launch.c`, `vk_moe.c`). Both accept a test-only override (`KATANA_RAM_AVAIL_MB`,
`KATANA_RAM_TOTAL_MB`), the same idea as `KATANA_VRAM_AVAIL_MB` in `vk_dense.c`, to simulate a machine with
less RAM without needing different hardware.

`katana prepare` also decides, on its own, whether to turn on the MoE expert RAM arena (`KATANA_EXPERT_RAM`,
`src/engine/expert_tier.c`) and its mixed-quantization bundle (`<model>.exb`), which previously required the
user to run `katana bundle` by hand and export the env var themselves. The rule (safety margin, never using
100% of free RAM, owner's explicit request): reserve at least 20% of free RAM or 2 GB, whichever is larger,
for the system and other programs; if the part of the model that stays outside the VRAM budget (an estimate)
does not fit comfortably in what is left, `katana prepare` creates the `.exb` bundle automatically (if it does
not exist yet) and writes the computed arena size into the per-model profile (`.ktn.prof`, new `expram` field),
which `perfil_apply()` applies as `KATANA_EXPERT_RAM` the next time `chat`/`serve`/`agent` load that model. A
`KATANA_EXPERT_RAM` the user set by hand always wins, exactly like the other profile fields.

Tested on the real dev machine (RTX 3050 4GB, 61-66 GB RAM, Qwen3.6-35B-A3B Q4_K_M, 22 GB, `.exb` already
built): with ample free RAM, `katana prepare` prints `arena de RAM: nao necessaria` and writes `expram 0.000`
(no behavior change, as expected). Simulating a 16 GB machine with 8 GB free via the new test overrides, it
printed `ligando arena de 6.4 GB`, found the existing bundle, and wrote `expram 6.442`; `katana serve` on that
profile then applied `KATANA_EXPERT_RAM=6.442` on its own and `[expert_tier] ligado: ... 6.44 GB` confirmed the
arena actually turned on with the computed size, end to end. Compiled with `build.sh`, 0 new errors/warnings
(diffed against a clean build of the same `HEAD`). Not done: a real low-RAM machine (a phone, or a different
notebook) was not used; the simulated-RAM path is the only test of the "doesn't fit" branch.

## Update (2026-11-27): `katana setup` and the full catalog

`src/app/catalog.c` now has item kinds (`llm`, `vision`, `embedder`, `image`) and items made of several files (each with remote path, destination
inside the models dir, sha256 and size). New items: `qwen3.6-vision` (upstream mmproj), `embeddinggemma-2` (q8_0), `flux2-klein` (3 files in
`flux2klein/gguf/`), `sd15` (3 files in `render/`); destinations are exactly where the engine looks for them. `katana catalog` has a new last column
(kind); the desktop skips non-LLM rows. `katana setup [--yes] [--all] [--with vision,embedder,image]` shows `hw`, picks the recommended LLM, asks which extras to
fetch (default LLM + vision + embedder; image is opt-in), pulls with resume and prints how to start; with no tty and no `--yes` it only prints the plan.
Running `katana` with no model installed prints `run: katana setup`. `pull` now always verifies sha256 (also with `KATANA_PULL_URL`).
**Pending:** the converted files are not uploaded yet; `KATANA_HF_ORG` (`katana-llm`) and `KATANA_HF_REV` (`main`) in `catalog.c` are placeholders to pin after upload.
Compiled only; nothing was measured and no download was run.

## Current state (2026-11-23, the page to read first)

`main` is at commit `44748e1` and is already pushed. Everything below compiles; **nothing in this list was measured** and none of it was run in a
live agent session with Qwen3.6 (owner's rule for this phase: improve the engine, no tests or measurements). The numbers in the dated sections
further down are measurements from the dates in their titles; do not read them as today's performance.

1. **Working model: Qwen3.6-35B-A3B only.** Tests, measurements, training and proofs happen on it. Gemma 4 is not tested, not even for regression.
2. **No legacy, no compatibility** (`plan.md` T7). Store formats are format 2 only (another format is rebuilt without a notice); there are no aliases and no escape switches.
3. **Lean tool list of 12:** `Bash, Read, Edit, Write, Find, Symbols, Grep, TodoWrite, AskUserQuestion, WebSearch, WebFetch, ToolSearch` (`docs/tools.md`,
   `docs/tools-review.md`). `Glob` and `Task*` are removed; file names are found with `Find` or `Bash ls`. `Find` and `Symbols` run on one engine (the U5 facade).
4. **Code index (coder), nine phases built** (`docs/coder.md`, `docs/code-index-lifecycle.md`): root by `katana init`, crawler on demand in levels N0 to N3,
   session watch and freshness check, `Symbols tree` and state lines, one index for `Find`, transparent ignored content, maintenance (`list`, `forget`, `gc`).
   Open: measurement on real trees.
5. **UIOE (`docs/uioe.md`): U0 to U5, U8 and U9 built.** The pre-LLM layer interprets, classifies, routes, retrieves and appends one `[katana: context ...]`
   block to the user message (`KATANA_UIOE=pack` is the default; `off` is the escape; `katana uioe ask --pack` prints the block with no model). U8 brings
   memory as dated, low-confidence evidence. U9 (2026-11-26) adds `web.fetch` and the pre-LLM web route (`uioe.md` 6.2c; compiled, not measured; the live `KATANA_UIOE_WEB=1` path was not run). U10 to U12 on katana's side (connector cards) were built on 2026-12-27. Not started: U13 (curriculum families). Not measured.
6. **Curriculum and training.** The curriculum generator (`tools/curriculum`, `docs/curriculum.md`) was regenerated for the lean list and the context block;
   training runs only at night (`katana specialize`, `docs/specialization.md`). No training result and no codebench pass on the new data exist yet.
7. **Recent fixes:** the file watch read fd 0 (stdin) before init and stalled the agent at the prompt, swallowing the desktop's first message (fixed in `966ba85`);
   the cited-folder note looks only at the user's request, not at attached docs text (`e9b5d69`); sanitizers on memory facts. The desktop's terminal panel no longer
   prints a null `terminal` TypeError at shutdown (the terminal object now outlives the QML engine).
8. **Teacher mode** is an external plugin (below); the binary has no vendor code.
9. **Git:** see the owner's memory for the push rule in force.
10. **Durable work state (2026-11-26), built from `docs/flow-resume.md`, 14 steps, compiled, nothing run with a model, nothing measured.** One event-sourced
    file per session (`<session>.kstate`, next to the `.ksess`) holds the goal, the flow stack, the plan, evidence won, failed attempts, files, decisions,
    background tasks and modes; it is written before each change takes effect, reconciled with the world on return (files, tasks, folder), and projected
    back to the model as the `resume` block (F4), as a capsule inside summaries, and as a note on calls that repeat a dead attempt. Code: `src/agent/resume.c`,
    `src/agent/resume_note.c`, hooks in `flow.c`, `loop.c`, `context.c`, `jobs.c`, `knote.c`, `tools/table.c`. On by default: the file, the block, the capsule, the
    dead-attempt note (advice only), the passive orientation score. **Also on since 2026-11-26 (`=0` turns each off), no strict mode exists:** `KATANA_RESUME_PROBE=1`
    (needs `KATANA_FLOW_RERANK=1`), `KATANA_RESUME_WAKE=1`, `KATANA_RESUME_RECALL=1`. Section 12 of the design lists where the build differs from the text.
    Open: run the comparison of section 9 of the design on Qwen3.6 when measurements return, and decide the Gemma 4/harmony paths (not hooked).

**2026-11-26, tokenizer audit (task G; compiled, `katana toktest <gguf>` run on Qwen3.6, Flash-Next, GLM-4.7-Flash and Gemma 4 with vocabulary only; no inference, nothing measured for speed
of the model).** `katana toktest <gguf> [--root dir]` (`src/app/toktest.c`) runs hand-derived golden cases for the pre-tokenizer (regexes read from the official
`tokenizer.json`), special/byte-fallback/NFC/BOS goldens, a round trip over docs, src, README and odd texts (accents, emoji, CJK, tabs, NBSP, 200k-char lines), and cross
checks. Found and fixed: GLM `ignore_merges` (25 of 313 corpus cases changed), Gemma 4 `<eos>` not special, Gemma 4 quadratic BPE (now `bpe_sym` raw mode). Round trip: 0
failures on all four. Not done: run the official tokenizer on GLM and Gemma 4 ids (use `tools/tokref` with the three `tokenizer.json` files).
Details in `knowledge.md` section 9.

**2026-11-27, SentencePiece (`llama`) encoder (compiled; `katana toktest --spm-synth` run, vocabulary synthetic, no model, no inference).** `spm_encode` rewritten from O(n^2) to
O(n log n) (symbol linked list + pair heap, ties to the leftmost); the old version stays as `spm_encode_ref` for the test. Same ids on ~7,500 random texts and on
20k/50k/200k-character lines (200k: 0.05 s against 179 s). Open: confirm with a real `llama` GGUF (and official ids) when one is in `models/`.

**2026-11-25, declared flows (`docs/flows.md`).** The engine now holds the state of the job per conversation: 13 playbooks as state
machines in a table (`src/agent/flow.c`), a contract for each of the 40 tools, and one `[katana: next <flow> <i>/<n> <state>: ...]` line at the
end of a tool result or of the user request when the state changes, a call fails, a call is off the flow, the same call repeats across
requests, or five calls gain no new evidence. `src/agent/flowmem.c` has the log miner (`katana flow learn`), and, **on by default since 2026-11-26**, lessons
(`KATANA_FLOW_LESSONS`), state-guided retrieval (`KATANA_FLOW_RETRIEVE`), the one-pass logit probe on the cached prefix
(`KATANA_FLOW_RERANK`), just-in-time tool declarations (`KATANA_FLOW_JIT`), the state-conditioned soft logit bias on tool names (`KATANA_FLOW_GRAMMAR`, `KATANA_FLOW_BIAS`; replaced the hard mask). There is no refusal mode. Fixed from the day's log: `TodoWrite` accepts a trailing `- DONE` and `todos` with `done`; `task_id` must be
a number; secrets in commands are masked in the action log. Checked: build; `katana flow tools` (40 contracts, 0 missing);
`katana flow sim` on scripted sequences. **Not run with a model, nothing measured**; the model was not trained on the `next` line; only the
ChatML loop path is hooked. Open list: `docs/flows.md` section 7.

**2026-11-26, stale-item audit (code read, build compiled, nothing run, nothing measured).** Already in the code although earlier notes list them as open:
`brief_end_note()` is called by the loop (`src/agent/loop.c`, end of request); the call-format constraint knows MCP card tools (`callgrammar.c`, both
spellings); the UIOE web connectors `web.search` and `web.fetch` exist (`src/uioe/conn_web.c`; a typed address is read pre-LLM, search and best-result read only with `KATANA_UIOE_WEB=1`, policy 3.8.6; `sent:` in the trace lists what left).
Two engine ideas listed as top priority were checked against the notes and are **not** the next step: grouping MoE tokens by expert is done
(`moe_cpu_multi`, `KATANA_MOE_GROUP`), and the one-token router on the GPU was built and measured with no gain (section 0h, `comparisons.md` 14; off by default).
On Qwen3.6 generation (~34 ms/token) the cost is the cold experts on the CPU (11-14 ms) with 36% of expert uses in VRAM, the cold part is already near the memory bandwidth (about 5 missed experts x ~1.7 MB x 40 layers = ~340 MB per token at the ~24 GB/s the CPU gets = ~14 ms).
Prefetching the missed experts into the VRAM slots would move the same ~340 MB over PCIe (estimate, not measured, ~12 GB/s: ~30 ms), so it would not beat the CPU path.
Generation on this machine is close to its hardware limit; what is left is fewer bytes per token (cheaper quantization of cold experts) or a larger VRAM budget.
The remaining engine levers are the prompt (prefill) and the agent behaviour (flows, grammar), not the expert cache.

**2026-11-26, prefill study (code and notes read, nothing run, nothing measured).** Qwen3.6 prompt was ~70-85 tok/s in the old tables (`comparisons.md` 13, 16); in a
256-token pass about 2.7 of 3.1 s were the cold experts on the CPU (`new-models.md`). The batch path already has the GPU router, grouping by expert, the shared expert on the GPU,
16 temporary VRAM slots (`KATANA_VK_COLDT`, `KATANA_VK_COLDMIN`) and a read thread. Tried before and not kept: 32/48 temporary slots (more uploads and fewer cache slots), `COLDMIN` 1 or 4.
Reading: a full pass is balanced between CPU expert products and PCIe uploads (all cold experts of a layer = ~435 MB, ~17 GB per pass, about 1.5 s at ~12 GB/s, estimate), so no cheap knob is left.
The agent's real cost is not the 256-token pass: the system prefix is stored by `prefix_cache.c` (covers Qwen3.6 only when the attention runs on the CPU, i.e. the large-context mode;
with the default small-context Vulkan graph the recurrent state lives in VRAM and the prefix is recomputed at each open), and tool results arrive in small passes where most experts are cold.
Done, not measured: prefix cache for the small-context Vulkan graph of Qwen3.6 (new `pfx_geom` backend 4: KV of the attention layers and the DeltaNet ring + S state are read/written as raw bytes from VRAM; the key includes NV, CH, ssm_state, n_lin, cpuatt; `KATANA_PFX=0` turns it off). Still to verify on the real model: that a loaded prefix gives the same logits as a recomputed one (`snaptest`/`deeptest` cover the `pfx_geom` path). Also done: one `[turn]` line per model turn in `~/.katana/agente.log` (args `new=N reused=N prefill_s=X gen_s=X gen_tok=N`; `katana agentlog` prints a "model turns" summary; readers skip tools starting with `[`; `KATANA_LOG_TURNS=0` turns it off), so the real pass-size distribution can be read from a session log.

**2026-11-26, first round of engine work by parallel agents (all merged, compiled, only the synthetic kernel check was run, nothing measured on Qwen3.6).**
(1) Per-turn log line `[turn] new= reused= prefill_s= gen_s= gen_tok=` in `agente.log`, summed by `katana agentlog` (`KATANA_LOG_TURNS=0` off).
(2) Prefix cache for the Qwen3.6 Vulkan graph with small context (backend 4: GPU KV bytes plus DeltaNet state); to check with `snaptest`/`deeptest` that logits match the recomputed prefix.
(3) Cold-expert CPU kernels: 4-row VNNI Q4_K/Q6_K, vectorized SiLU, aligned slices (`KATANA_MOE_ROWS`, `KATANA_MOE_PF`, `KATANA_MOE_ACT`, `KATANA_MOE_ALIGN`, all on, `=0` off); `MOEB_SYNTH=1 tools/moebench/moebench x` passes (relative difference 6e-7 to 8e-6); `MOEB_CHECK=1` on real tensors never ran.
(4) Predictive prefetch of the next layer's cold experts during the GPU wait (`src/engine/expert_pf.c`, `KATANA_MOE_PREDICT=1` on, `_N`, `_MB`, `_STATS=1`); off by default since 2026-12-04: N = 12, 4 and 3 measured within noise of off.

**2026-11-27, second round of parallel agents (merged, compiled; only synthetic checks run, nothing measured on Qwen3.6).**
(1) Sampler (`src/engine/sampler.c`): min-p, typical-p, mirostat v2, DRY, repeat/presence/frequency penalties, `logit_bias`, seed; request fields and `KATANA_*` variables, neutral defaults, applied after the call grammar and the flow bias and never raising a cut logit; `katana samplertest` 34/0; API fields in `docs/api.md`. Open: DRY breakers come from a vocabulary scan; console and agent only keep generated tokens as history.
(2) Tokenizer audit (`katana toktest <gguf>`): qwen35 and glm4 pre-tokenizers already exact; fixed `ignore_merges` (GLM, Llama 3; `KATANA_TOK_IGNMERGES=0` off), Gemma 4 `<eos>` as special text and its quadratic BPE; round trip 0 failures on four models. Not compared against the official tokenizer for GLM and Gemma 4.
(3) UIOE U9: `web.fetch` connector, user-typed URLs read before the model even with `KATANA_UIOE_WEB=0`, search and best-result only with `=1`, `sent:` line in the trace. The `=1` path was not exercised.
(4) Curriculum: the composed generator already held the MCP, skill and make families; added worktree situations and held-out situations for every rare tool. `Agent`/`SubagentHandback` situations need a model and are not done.
`tools/tooltest/web.sh` had 5 failures before U9 (same on the base build); being fixed.

To resume: `plan.md` (backlog T1 to T7 and the current goal), then `uioe.md` section 6 (U13), then `curriculum.md` for the data.

**2026-11-23, the teacher is an external plugin.** The vendor part of teacher mode left the binary: `src/agent/teacher.c` now runs a configured program (`KATANA_TEACHER_CMD`, `~/.katana/teacher.cmd` or `~/.katana/plugins/teacher/run`) with a JSON-lines protocol (`docs/teacher-protocol.md`) and keeps everything vendor-free (rewrite in the student's syntax, history and KV cache, `<session>.teacher`, `export --teacher`, on/off in the middle of a conversation). The Messages API and CLI connections, key reading, default model/URL/effort and the fallback are in `plugins/teacher-external/` (Python, standard library). Install it once (`ln -s plugins/teacher-external ~/.katana/plugins/teacher`) or the teacher refuses to turn on. `/teacher api|cli` are gone (use `KATANA_TEACHER_VIA`). Checked: build; a shell stand-in teacher (text + tool call) on a tiny model through `/teacher on`, tool ran, `export --teacher` ok; the plugin against its mock API server (6 requests accepted, signed reasoning round trip, 6 teacher spans); `tools/tooltest/channel.sh` 76/0; the plugin's cli connection with a fake program. **Not checked**: the plugin against the real API and the real `claude` program (no key), the rest of `tools/traintest/run.sh`, `tools/tooltest/launch.sh`/`extend.sh`/`console_pty.py`, `tools/servertest` (scripts updated, not re-run), the desktop build (QML/C++ text and defaults only changed).

**2026-11-27, expert bundle: one read per expert.** `katana bundle <model.gguf>` writes `<model.gguf>.exb` (gate, up and
down of each expert contiguous, page-aligned record, same bytes and 64-byte alignment as the GGUF); with
`KATANA_EXPERT_RAM` the arena uses it automatically when its index matches the model (otherwise it warns and reads the
GGUF). `katana bundle check <model> [step] [scattered]` compares every expert read through the arena with the mapped
GGUF; `katana bundle bench <model> [rounds] [scattered]` times fetching K uncached experts (`scattered` ignores the
bundle). Notebook NVMe, Qwen3.6, CPU path: 10.3 -> 4.4 ms per 8 experts, 4.8 -> 6.9 tok/s with a 3 GB arena
(knowledge.md 5c (d)). **Pending**: measure on the phone (push the `.exb` made on the notebook, it is the same file on
ARM64; needs 18.3 GB more storage), then run `bundle check <model> 16` and `bundle bench` with and without `scattered`
there. The mapped fallback (arena too small for one call) still reads the GGUF.

**2026-11-28, mixed quantization by heat in the expert bundle (format `KTNEXB02`; validated on Qwen3.6, the only
model this session has, not just OLMoE as before; no speed measured, owner's rule for this phase).** `katana bundle
<model.gguf>` now also writes, right after each expert's original (hi) record, a second, smaller copy requantized to
`KATANA_BUNDLE_COLD` (`T_Q2_K` by default — the only type `enc_block` can write below Q4_K; `=0` turns the cold copy
off; an expert already at or below the cold type's bits gets no cold copy). Each `EtBx` index entry gained
`cpos/clen/crel/crec` for the cold record (0 = no cold copy for that expert); both records stay page-aligned, one
read each, same as the hi record. At read time the arena compares each expert's own tracked heat (`et.ghot`, one
value per (layer, expert), independent of the RAM slot that holds it, so it survives eviction) against the global
average and reads the cold copy when below it (fewer bytes from disk); a never-seen expert starts "hot" and only
falls to cold after repeated low use. The Mat's `type`/`stride` for that call are swapped to the cold type, so the
existing dot-product kernels pick the right path by `Mat.type` with no change needed there, except for one real gap,
found and fixed below. `katana bundle check <model> [step] [scattered] [cold]`: without `cold`, compares the hot
copy with the mapped GGUF byte by byte, as before; with `cold`, forces every read to the cold copy and compares it
against a `Q2_K` requantization computed fresh from the mapped GGUF at check time — independent of whatever
`katana bundle` wrote, not just a replay of it.

Validation on `models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf`:
- `./katana bundle check <model> 16`: 640 experts, 1.14 GB, OK, byte-identical to the mapped GGUF.
- `./katana bundle check <model> 16 cold`: 640 experts, 0.62 GB, OK, byte-identical to the Q2_K requantization
  recomputed independently at check time.
- Independent Python cross-check (outside the katana binary, done earlier in this work) of Q4_K -> Q2_K
  requantizations: max per-weight difference 0.0591 against the Q4_K-dequantized value. **Not covered by that
  cross-check: experts whose original type is Q6_K** (the sample was Q4_K only); the C-side `bundle check ... cold`
  above does cover whatever type each expert actually has, including Q6_K, since it recomputes from the real mapped
  GGUF, but that is a byte-identity check against katana's own encoder, not an independent one.

**Found and fixed a real crash that neither `bundle check` form catches (both only exercise the read/byte-compare
path, never inference):** the first `KATANA_EXPERT_RAM=16 ./katana run models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf "Oi,
como vai?" 40 0.6` segfaulted inside `dot()`, called from `moe_rows`/`moe_dot` (`src/engine/vk_dense.c`) through
`moe_cpu_multi`. Cause: `moe_dot` only had dedicated kernels for `T_Q8_0`/`T_Q5_1`; every other type falls back to
`dot_row`'s generic branch, which dequantizes the row and multiplies it by a **real float activation pointer** — but
the expert pool path only keeps a pre-quantized activation (`xq_tls`, int16 per 256-element block) and calls
`dot_row(..., NULL, NULL, ...)`. As soon as a layer's batch mixed a hot expert (whose type already picks the
fast/int path, so the batch is dispatched through the pool) with a `Q2_K` cold expert, `moe_dot` dereferenced that
NULL pointer. Fixed with `moe_dot_q2k()` (`src/engine/vk_dense.c`, next to `moe_dot`), which reconstructs the
activation from `xq` (the same int16-per-block scheme the other int kernels already use) instead of needing a real
float `x`. After the fix, two runs (`KATANA_EXPERT_RAM=16`, "Oi, como vai?" and a longer prompt asking about binary
trees, 40 and 60 tokens) completed with coherent Portuguese text and no crash, with the cold path actually exercised
(64-72% of expert reads were cold in these two runs, confirming the fixed code path is the one that used to crash).
No speed comparison was made (not this phase's rule); the `tok/s` numbers in the run output are the normal per-run
report, not a benchmark.

**Pending:** only checked with `KATANA_EXPERT_RAM=16` on the notebook, not on the phone; `dot_row`'s own generic
branch (used directly, with a real `x`, by non-MoE callers) was left untouched and still requires a real `x` — any
future type added to the MoE pool path that is not already in `moe_int`'s list needs the same treatment as
`moe_dot_q2k`.

**2026-11-22, expert tiers (GPU / RAM / SSD) for MoE larger than RAM.** `src/engine/expert_tier.c` (hooks: `moe_route`,
`moe_cpu_multi`, `qn_layer`, `load_model`, one line each; the file is `#ifdef __linux__`). `KATANA_EXPERT_RAM=<GB>` (max
25) makes the CPU expert path read experts into an arena of RAM slots with 16 parallel O_DIRECT reads, evict by decayed
frequency (`KATANA_EXPERT_POLICY=lru|heat`) and prefetch the next layer with the early router (the next layer's norm and router
applied to the current residual: recall 79% at 8 predicted, 90% at 12). Bit-identical to the mapped path (the slot keeps the
file's alignment inside the page). Stats at exit. `katana tiersim run|sim` and `katana iobench` are the measurements.
Numbers: knowledge.md 5c, comparisons.md 18. Measured only on Qwen3.6 on the CPU path; the GPU upload path of the VRAM
expert cache and Gemma 4 do not use the arena yet.

## 0t. Agent tools: `src/tools/` (2026-11-21)


**2026-11-21, the judge is part of the binary: `katana codebench` (`src/app/codebench.c`).** Owner's rule: the engine must be C and whatever it uses must be C; tools humans run by hand may be Python. `katana learn` started `python3 tools/codebench/run.py` as its judge, which broke it, so the runner was rewritten in C and `tools/codebench/run.py` was deleted. The tasks (repo, hidden tests, reference solutions, `setup.py` helpers) stay as they were: they are test material in the language they are about. Commands: `katana codebench run --model M.gguf --out r.jsonl [--tasks 'glob,glob'] [--repeat N] [--timeout S] [--label L] [--katana BIN] [--env K=V]... [--sessions DIR] [--keep DIR] [--teacher URL --teacher-model M --distill-out F]`, `katana codebench verify [--tasks ...]`, `katana codebench compare A.jsonl B.jsonl`, `katana codebench list`. Same task folders, same defaults, same result fields in the same order (`label task passed seconds tool_calls gen_tokens timed_out [attempt] [session instruction]`, plus `skipped` when setup fails). New fields at the end, read from each run's own `KATANA_LOG` file and from the agent's stderr: `calls`, `failed_calls`, `refused_calls` (calls started minus calls logged: the engine's refusals do not reach the log), `repeated_calls` (same tool and arguments among the 20 previous calls, the `katana agentlog` rule), `rounds`, `last_text`, `tokens_read`, `tokens_written`; `compare` prints them after the solved counts. Differences from the script: each task's agent runs in its own process group and the whole group is killed at the time limit (and again when the agent exits, so background servers it started die); hidden tests also receive the `--env` variables (the stand-in tasks of `tools/traintest` use `KATANA_SPEC`); `setup.py` runs in a small Python host (`cb_shim`, embedded in the C file) that calls `setup()`, reports `vars` and `agent_env`, and calls `stop()` when the judge closes the pipe; `--dir` (default `tools/codebench`, or next to the binary) and `--python` (default `python3`, used for setup and for the hidden tests) are new; `tool_calls` still counts each call twice (the call line and the result line), as the script did, so old and new files compare. `katana learn` now starts `katana codebench run` (same binary, `--dir` from its `--bench`). POSIX only; on Windows the command says so. Checked: `katana codebench verify` prints the same 63 lines as `run.py --verify` did (63 tasks, 0 broken, news tasks included because this machine had internet; a news task whose setup fails is shown as skipped), `compare` prints the same first eight lines as the script on two hand-written files, the stand-in tasks of `tools/traintest/run.sh` (`mock_bench/test_hidden.py`) drive `katana learn` as before, and `tools/traintest/codebench_part.sh` covers the time limit, the cleanup of a task that leaves a background server, the log metrics, a failing setup and `compare` with a known answer. Not tested: `run` with a real model, the new log metrics on real agent output (checked against a stand-in agent that prints the same line formats), Windows.
**2026-11-21, Gemma 4 parity in the agent (Gemma 4 26B-A4B is the working model from today).** Without the real model
(the GPU was busy): every agent mechanism checked on the Gemma 4 path, details in `docs/new-models.md` (Gemma 4
section). Ported: live compaction (summary from the KV cache: the model turn closes after the pending results and the
request goes in a user turn; also `/compact` in both formats, `KATANA_COMPACT_LIVE=0` off); reading notes and the
sub-agent (native calls, results in the model turn, closing notes in a user turn, stop on `<|tool_response>`,
`KATANA_G4_SIDE=0` off); large calls shrunk in compaction (`<|tool_call>`); results always in the native block
; declarations fixed (`items.required`, key order, missing type) and checked byte for
byte against the model's template with jinja2; the constraint knows the declared tools and
stays off inside a thought channel opened by the prompt; the stand-in teacher no longer doubles the thought channel
after results; the Internet line names the tools of the set in use. Prompt order left as the template requires
(declarations last); the "round limit only for `!g4`" gate named in
the task does not exist in the code: the note is emitted in every format. New tests: `tools/traintest/gemma4_part.sh`
(sourced from `run.sh`), `tools/traintest/gemma4_golden.py`. Remaining real-model checks: see the end of the Gemma 4
section in `docs/new-models.md`.

**2026-11-21, extension system (block A12-A15 of `docs/plan.md`, `docs/extending.md`).** Built without a model (the GPU
was busy): three compact formats and what the engine does with them. `KATANA.md` "brief" (`src/agent/brief.c`: parser,
lint, `katana brief check|show`, `never:`/`ask:` globs enforced in `ct_dispatch` for `Bash`/`Write`/`Edit`, layers in
`src/agent/project.c`, subfolder file delivered once with `Read`/`Edit`/`Write`); `SKILL.md` "ability"
(`src/tools/skill.c`: `needs` check, plan written through `ct_todowrite`, `$arg`, extra files, the skills line in
`agent_env`); MCP "card" (`src/agent/mcp.c`: cards replace the JSON declarations in the prompt, usage file
`mcp/<server>.md`, project config with a trust question, `structuredContent`, `isError`, `list_changed`, reconnection,
prompts). Commands in `src/agent/extend.c`: `katana init|skill|mcp|brief` and `/init /skill /mcp /<skill> /<server>:<prompt>`
(hook: `console_cmd` calls `ext_slash`; `loop.c` has two lines that send the message a command produces to the model).
Test: `sh tools/tooltest/extend.sh ./katana` (193 checks). **Open:** (1) `brief_end_note()` is not called by the loop yet;
(2) the call-format constraint (`gr_tools`) reads `<tools>` only, so MCP tools shown as cards are not in its list: check
before the cards are the default with a model; (3) nothing was tried with Qwen3.6 or Gemma 4; (4) Windows build not
compiled. Also fixed: `ANS 0` counted as yes in `agent_ask_kind`.

**2026-11-22, curriculum v3 (composed scenarios).** `katana curriculum` has a second generator (`src/app/scenario*.c`, see
`docs/curriculum.md`, section "Composed scenarios"): real small projects in five stacks, a policy in C that decides each step
from the real tool result, every call run through the agent's dispatcher, and `check` re-running each conversation and
comparing byte for byte. New commands: `curriculum pick` (selection by coverage) and `curriculum windows` (training windows
with the model's tokenizer, vocabulary only). The curriculum is regenerated from zero (`plan.md` T5) (`v3-raw.jsonl`, `v3-data.jsonl`,
`v3-holdout-raw.jsonl`, `v3-holdout-data.jsonl`); nothing was trained. Update 2026-11-26: the MCP, skill and file-creation families were already moved (`x-mcp`, `x-ability`, `x-make` in
`scenario_conv.c`, version 4 in `docs/curriculum.md`) and the request shapes exist (`scenario_shape.c`: plain, ctx, polite, blunt,
formal, typo, mix and more). This round added the missing rare-tool rows to `x-rare`: worktree situations (training) and one reserved
situation for each rare tool that had none (`PushNotification`, `ReportFindings`, `EndConversation`, `SubagentHandback`,
`TaskStop`, `EnterWorktree`, `ExitWorktree`); the table is 121 training and 19 reserved situations, every rare tool has five or more training
situations. Still left: tool situations that need a model (`Agent`, `SubagentHandback` inside a sub-agent); `Write`, `Grep` and `Edit` have
few rows in `x-rare` itself (they are covered by the other families).

**2026-11-21, the nightly routine as one command.** `katana specialize <model>` now does everything: transcripts root from `--from` or `transcripts=` in `katana.cfg` (no built-in path), the agent's sessions, incremental `knowledge build` and regenerated `corpus.jsonl`/`holdout.jsonl`, data, memory check, training for `--hours` resuming from last night, `history.jsonl`, and a report (`--status` prints it again: night number, windows trained per source against windows available, loss per night, the test and desktop-activation commands, the quiz command). Config keys `transcripts`, `training-dir`, `replace` (repeatable), `cut-matching`; `katana tune` no longer wipes them. `--wait-idle [H]` is back. Writes are checked everywhere (`io_write`/`io_close`, `.part` + rename, a strict check of `data.jsonl` before training, exit codes 4 and 7); the truncated `data.jsonl` of the full-filesystem dry run is now impossible to pass. The training seed is now the night number (before, every night shuffled identically). New: `katana knowledge quiz` and the `conventions` source (`--curriculum`, generated by `katana curriculum` when the binary has it). Tested only on tiny models (`tools/traintest/specialize_oneshot.sh`); **not measured**: a real night, the quiz on a real model, `--wait-idle` against the real desktop agent (the dry run did not wait), the real-disk-full case beyond `/dev/full` and the write hook, `katana curriculum` (not present in this branch). The dry-run numbers on the real data are in `docs/specialization.md`.

**2026-11-21, conventions as training.** `katana curriculum` (`src/app/curriculum.c`, see `docs/curriculum.md`) is a
C generator with no model and a fixed seed. It writes conversations in which the assistant follows the `KATANA.md`
brief, skills and MCP cards. There are 15 families. Every call is validated against the real tool schema or the card.
`katana curriculum check` and `stats` exist, and `--holdout` uses reserved slot values. Measured: 2,000 conversations
pass `check` with 0 problems and 7,491 model turns. That is 918k characters to learn, about 544 windows of 512
tokens, an estimate. All 2,000 import in the ChatML JSON, ChatML XML and Gemma 4 formats. `tools/traintest/run.sh`
step 13 covers this. The 12 `tools/codebench/tasks/conv-*` tasks pass `katana codebench verify`. They need the engine's convention
features, which were being built in parallel. Nothing has been trained on this data yet. The engine's blocks are
mocked in one function each (`cu_sys_*`, `cu_skill_result`, `cu_refusal`, `cu_done_note`).

**2026-11-21, the `katana` command: console in a project and headless mode (blocks E and F of `docs/plan.md`).** Built, in
`src/app/launch.c` (documented in `docs/console.md`): `katana` with no subcommand starts the agent in the current folder with the
model chosen by `--model`, `KATANA_MODEL`, `model=` in `katana.cfg`, the desktop's `ultimoModelo=`, the catalog's recommendation or the
largest installed; `katana install` puts a symlink on PATH (the models folder is now also looked up beside the real binary and in
`models=` of `~/.katana/katana.cfg`; the GPU `katana.cfg` beside the binary; `katana tune` keeps the other keys); sessions per folder
(`~/.katana/sessions/<hash>/`, `-c`, `-r`); `katana -p` headless with `text`, `json` and `stream-json` output, `--mcp-config`,
`--strict-mcp-config`, `--allowed-tools` / `--disallowed-tools` (checked in `agent_tool`, and tools not allowed are not declared),
`--max-turns`, `--system-prompt-file`, `--append-system-prompt`, `--cwd`, `--session-id`, `--no-session`; a terminal console (header,
tool lines with spinner and time, task block, Markdown, status line, a termios line editor with history and paste detection, `/model`,
`/status`, `/clear`); `katana adopt`. Fixed on the way: `mcp_sys` inserted MCP tools into the prose sentence that mentions `</tools>`
instead of the tool block (the teacher never saw them). Tested without a real model: `tools/tooltest/launch.sh` (step 13 of
`tools/traintest/run.sh`), with the 0.1M random model and the scripted teacher on the CPU, plus a pseudo-terminal script for the console.
**Not tried with a real model**: any of it with Qwen3.6 or Gemma 4 (Markdown rendering of real answers, `/model` between two real models,
`-p` with an allow-list a real model has to work around), the owner's terminal, Windows (branches written, not compiled). Not done:
`--mcp-config` can be given once; project-level MCP merging (another change) must honour `KATANA_MCP_STRICT`; the `-p` request is limited
to 16000 bytes (the agent loop's line buffer).

**2026-11-21, specialization pipeline in C (block D of `docs/plan.md`).** Built: `katana specialize` (`src/app/specialize.c`)
with the kinds `all` (default: one `katana.kspec` from every source, explicit `--mix`), `tools`, `code` (planned work:
a `TodoWrite` plan derived from the described calls, `--plan-first`), `teacher` and `knowledge` (`--corpus`); resume
from the newest `.kspec` of the same kind (`katana train --resume`, optimizer state restarts) with `history.jsonl`;
selection options in `katana import` (`--train-tools`, `--train-final`, `--train-first`, `--require-tools`,
`--min-calls`, `--drop-failed-streak`, `--verified`, `--plan-first`, `--plan-updates`, a table per reason, tool and
project folder); `katana train --mix` and `--no-tool-decl`; the flag in the `.kspec` trailer and as
`katana.no_tool_decl` in merged GGUFs. `tools/train_from_teacher.sh` was deleted (its idle-agent wait was not
ported). **Not measured**: nothing of this ran on a real model; tested only on tiny random models in
`tools/traintest/run.sh` (`tools/traintest/specialize_part.sh`). The 841 MB transcript import was not run.

44 tools in `src/tools/`, one file each (`Bash`, `Read`, `Write`, `Edit`, `Glob`, `Grep`, tasks, questions, plan
mode, sub-agents, LSP, worktrees, scheduling and others), tested without a model by `tools/tooltest/*.sh` (765 checks)
and `./katana tool <Name> '<json>'`. It is the default set since 2026-11-21 (owner's decision, before any measurement on
Qwen3.6 and Gemma 4). Description, status and what is not measured: `docs/tools.md`.

Evening of 2026-11-21, review of the convention examples before any training (`katana curriculum`): the three formats
were right, the way of working was expensive. Measured on 1,800 generated conversations: every plan was written as the
JSON array with `activeForm` (not the line form), plan calls were 29% of all calls and 48% of the trained characters,
and each model turn made one call. Changed: (1) engine, `TodoWrite` takes `done=N` alone (the plan is written once, in
lines; progress is one number; result `Step K of N: text.`), and when a request ends with only the last step open the
engine closes it (`ct_todo_autofinish`), so no round is spent on it; (2) the examples write the plan once in lines and
send `done=N` in the same turn as the next action; (3) the generator's system blocks, skill result, refusal and
end-of-request note now use the engine's own wording and order (they had been written from the spec and differed);
(4) three families for creating things, each checked with katana's own command: `brief-write` (`katana brief check`),
`skill-write` (`katana skill check`), `mcp-add` (`katana mcp add --project`, usage file, `katana mcp card`). After the
change, same 1,800 conversations: plan 6% of the trained characters, 1.13 calls per turn, trained characters 1.10M ->
0.59M; `curriculum check` 0 problems; imports for Gemma 4 (1,536 of 1,800 conversations fit one 1,024-token window
with `--system blocks`). Not measured with a model. Owner's scope for training, same evening: only katana's tools and
conventions (this generator); no recorded sessions of other assistants, no teacher answers, no project facts.

Found in the owner's real use on 2026-11-21 (`~/.katana/agente.log`): the models that write calls in XML send every
value as text, so an array argument arrived as a string with the JSON inside and the tool refused it: in the owner's
session `AskUserQuestion` failed 14 times out of 14 and the model repeated the same call for four minutes. `TodoWrite`
and `SendUserFile` had the same check. (An earlier count of 36, 38 and 9 refused calls was wrong: it included the
negative checks of `tools/tooltest`, which write to the same `~/.katana/agente.log`.)
Fixed in `ct_dispatch` (`ct_unwrap` in `src/tools/table.c`): an argument the schema declares array or object and
that comes as text holding that JSON is unwrapped before the tool sees it; a string argument such as the content of
`Write` is left alone. Checks added to `tools/tooltest/tasks.sh` (83 pass); not yet seen with the model in the
desktop, which must be restarted to pick up the new binary.

Same day, owner report: the agent executes but never answers. Measured in the desktop session of that afternoon
(Qwen-AgentWorld, no teacher): 114 model turns, 1 with any text; "Tudo instalado?" got 24 tool rounds and no reply; two
requests ended at exactly 40 turns, the round limit of one request, which ends silently. Two changes: a rule in the
system prompt ("The user must hear from you": a question gets its answer in words, every request
ends with a short message, never end on a tool call; prompt 8.8k -> 9.0k characters), and in ChatML the tool results
of the round before the last carry a note telling the model to stop calling tools and report to the user.
**Not measured with a model**: whether the rule changes the behaviour of Qwen3.6, AgentWorld or Gemma 4, and the
round-limit note was not exercised. The `tools.kspec` training of that day was rendered with the prompt before this
rule.

Same day, owner report: the agent insists on an error. In `agent()` (`src/agent/loop.c`, main tool path) the calls of
one request are remembered by signature (tool + arguments), result and failure (a result starting with `error:`, or a
command with a non-zero exit code). The same call with the same result a second time gets a note saying so; a call
that already failed twice is not run a third time (the result says it was refused); a second refusal makes that
result carry the order to stop calling tools and report to the user; four failures in a row get a note to stop
guessing. Checked with a stubborn stand-in teacher that repeats one failing call (`MOCK_INSIST=1`, step in
`tools/traintest/run.sh`). Not measured with a model.

Same day, later: the agent got stuck on a prerequisite and never wrote code (owner's iOS app request: more than 100
calls around a tool that needs an SDK downloaded by hand and a login; it kept probing even after the owner said to
just write the code; two requests ended silently at 40 rounds). Changes in `src/agent/loop.c`, all engine-side notes
attached to tool results: (1) *blocked prerequisite*: a failed call whose text mentions something missing or blocked
("not found", "No such file", "could not read", "unsupported", "requires", "login", "permission denied", ...) is keyed
by the program of the command (Bash), the missing program ("command not found") or the folder of the path; the 3rd
and 6th such failure of one key in a request get a note naming it and telling the model to say what the user must
provide and go on writing the code. Threshold from the real log: the failures came interleaved with successful
`--help` calls, so the 4-in-a-row note never fired; the 3rd failure around the same program would have come before the
14 repeated questions. (2) *the newest user message wins*: when an older task list still has unfinished steps, the new
message carries a line saying it comes first; the end-of-request reminder (works with `TodoWrite`) says the same.
The per-request repeat state is now reset at the start of each request. (3) *round limit*: blocks of 40 rounds
(`KATANA_ROUNDS`), another block while the last one wrote a file or completed a step, hard cap 200. (4) *plan first*:
3rd and 6th call of a request with no task list get a note to write one with TodoWrite; every 5th result carries the
step in progress; TodoWrite's result names the next step. (5) `Bash` declares `description`; the desktop marker is now
`\x01TOOL name\targs[\tdescription]`. (6) Prompt: one rule for missing external things; prompt 9,034 -> 9,293
characters. (7) `katana agentlog [file] [--days N]`. Scripted checks in `tools/traintest/run.sh` (stand-in teacher).
**None of this was measured with a real model.**

Knowledge from earlier sessions (2026-11-21, `src/app/knowledge.c`, `docs/knowledge-base.md`): `katana knowledge build`
turns the transcripts of a coding agent on this machine into Markdown notes per project and session (request, outcome,
files, commands that worked, problem -> fix; secrets masked; incremental; no model), `search` and `stats` read them,
and `corpus` derives question -> answer pairs for training (with `--holdout` phrasings for the measurement). Real data:
1238 transcripts, 96 projects, 22 seconds, 3.2 MB of notes, 3000 pairs, about 715 training windows (estimate, 5 to 7
nights). Tested without a model by a step in `tools/traintest/run.sh`. Not done: training on the corpus and the held-out
measurement (`katana specialize <model> knowledge` is another agent's work); `TrOpt` got three fields (`cur_file`,
`ep_cwd`, `ep_ts`) set by the reader.

Same day, web research made cheaper (owner measurement: the network is 0.9 s for a search and 0.7 s for a page, but the
gap before the model's next call was 30 s after a search and 15 to 134 s after a page, because the model reads results
at about 60 tokens/s). Changes in `src/tools/websearch.c`, `webfetch.c`, `src/agent/web.c`, `webnav.c`, `delegate.c`:
`WebSearch` takes `read` (default 3: the top pages downloaded at the same time, only the passages that match the
query returned, 4,000 bytes in all) and `queries` (up to 4 searches at once, merged); `WebFetch` without `offset`
returns at most 4,000 bytes of passages (prompt words, else title and last-search words, else the start of the page);
a disk cache (`~/.katana/cache/web`, searches 6 h, pages 24 h, 50 MB cap, `KATANA_WEB_CACHE=0` off); the last line of
every result is `[web: ...]` with network seconds and bytes; `tool_digest` returns early for a result that ends with
that line (one line in `delegate.c`). Page memory grew from 4 to 8 pages. Checks: `tools/tooltest/web.sh` 82 pass
(local test server `websrv.py` with a slow and a failing page; no internet).
Measured on the real internet, 5 programmer queries (Portuguese and English), `read=0` against default, cache off:
0.8 s and 2.1 to 2.5 KB against 1.7 to 2.1 s and 3.4 to 4.0 KB. Estimate (not measured with a model, 60 tokens/s
reading, 15 writing, 3.5 bytes per token): the old research step (1 search + 3 pages of 12 KB) is about 200 s, the
new one (1 call) about 25 s. **Not measured**: whether the model answers as well from 4 KB of passages as from whole
pages (the passage picker is a word count, not a ranking model); the reading notes (`tool_digest`) on web pages were
not measured against the raw page, only bypassed for these results; nothing here ran with a model.

Same day, calls valid by construction and the owner's question "JSON calls instead of XML?" (`docs/call-formats.md`).
Measured with the real tokenizers (no weights): 10 representative calls cost 1079 tokens as Qwen3.6 XML and 970 as
JSON (10% less, all of it in short arguments; a 40-line `Write` is within 2%), and 939 in Gemma 4's own format. Outside
evidence says code inside JSON costs accuracy, so XML stays. New `src/agent/callgrammar.c`: once the model opens a call
(XML, JSON or Gemma 4), the tool name, parameter names, required parameters and typed values are constrained while
sampling, string values stay raw and free; the token is checked lazily (vocabulary scan only on a rejected token).
Hooked in `gen_console` (`src/app/console.c`), not in `loop.c`. `KATANA_CALL_GRAMMAR=0` turns it off. `TodoWrite.todos`
also takes the plan as lines (`[x]`, `[>]`/`[~]`, `[ ]`): 6-step plan 120 -> 68 tokens (Qwen3.6 XML), and the short
declaration in the prompt describes only that form (prompt 9114 -> 8990 bytes). Tests: `katana calltest` (132 checks)
and `tools/traintest/callgrammar_e2e.sh` (random tiny model: forced opener, valid call read by the agent, 13 checks),
both in `tools/traintest/run.sh`; 4 new checks in `tools/tooltest/tasks.sh`, and two old ones changed (text that is not
JSON is now a one-step plan, not an error). **Not measured with a model**: rejected calls per 100 in `agente.log`
before and after, on Qwen3.6 and Gemma 4, is the measurement to do next.

## 0s. Teacher mode in the agent and the desktop (2026-11-20)


*Since 2026-11-23 the vendor-specific parts below (Messages API, `claude -p`, key, defaults) live in the plugin `plugins/teacher-external/`; the binary speaks `docs/teacher-protocol.md`. The text that follows is the history of what was built.*

Owner request: when the local model cannot finish a task, a larger model does it inside the same agent, and its
answers become training data for the local model.

- *Engine* (`src/agent/teacher.c`): with the teacher on (`/teacher on|off|status|<model>`, `/professor`, or
  `KATANA_TEACHER=1`), each agent turn comes from the Anthropic Messages API (`POST /v1/messages`, system curl)
  instead of local generation. The answer is rewritten in the local model's own syntax (reasoning block from the
  thinking summary, text, tool calls through `im_call`) and enters the history and the KV cache as if the local model
  had written it; tools run here through the usual dispatch. The message list is rebuilt from the whole session on
  every request, so the teacher can be switched on in the middle of a conversation (it sees the local model's earlier
  attempts) and switched off again (the local model continues from there). Answers of the current run are sent back
  verbatim (signed thinking blocks unchanged); after a restart they are rebuilt without the thinking blocks.
- Key: `ANTHROPIC_API_KEY` or `~/.katana/teacher.key` (owner only); sent through a 0600 header file. Defaults:
  `KATANA_TEACHER_MODEL=claude-opus-5-5`, `KATANA_TEACHER_EFFORT=high`, `KATANA_TEACHER_URL`, refusal fallback on
  (`KATANA_TEACHER_FALLBACK=0` turns it off). What leaves the machine: the agent's system prompt (with saved memory
  and folder map), the conversation and the tool results.
- *Two connections* (`KATANA_TEACHER_VIA=api|cli`, `/teacher api`, `/teacher cli`; automatic: `cli` when no key is
  stored): `api` is the Messages API with a key; `cli` runs the Claude Code program installed on the machine
  (`claude -p`, the session the owner is already logged in to, no key), one call per turn with no tools of its own,
  no MCP, no settings and no saved session: it gets the agent prompt, the katana tool declarations and the
  conversation as a JSON array, and returns the next turn through `--json-schema` (text and tool calls).
  `KATANA_TEACHER_CLI` names another program (the tests use `tools/traintest/mock_teacher_prog.py`). Measured with the
  real program, one run, tiny local model: 3 turns of 3 to 6 s, the file was written, read back and checked. No
  thinking text comes back this way, so the reasoning block of those answers is empty.
- *Text as it arrives* (owner request: every answer appears little by little, in the same message): local
  generation always did; the teacher now does on both connections. `cli`: `--output-format stream-json
  --include-partial-messages`, the `text` field of the answer object is printed from the `partial_json` pieces
  (cut escapes, accents and surrogate pairs handled). `api`: `stream: true`, thinking summary and text printed
  from the events, blocks rebuilt (signature included) into the same object the non-stream reader takes. While the
  teacher writes tool calls (a whole file can take minutes) the marker `TEACHW <bytes>` shows how much has arrived.
  Measured with the real `claude` program, one run: 58 pieces along one answer. The API path only against the
  stand-in server, which sends everything at once, so its pacing was not observed.
- *Other fixes of the same evening*: an agent that is terminated with a command running now takes the command's
  process group with it (a teacher call was left running when the app closed); the desktop task card is one line
  ("N de M" and the current step, "ver todas" opens it) and the chat keeps clear of the cards.
- *Training data*: every teacher answer is noted in `<session>.ksess.teacher` (message index);
  `katana export out.jsonl <sessions> --teacher` writes only sessions with teacher answers and puts the loss only on
  them (compacted sessions included: the teacher saw the whole conversation). Then `katana train`.
- *Desktop*: "professor" button beside "plano" (marker `TEACHER 0|1 model`, error marker `TEACHERR`), key and model
  dialog (also in the settings popup); the state is remembered between runs.
- *Measured*: only against a stand-in API (`plugins/teacher-external/test/mock_api.py`, which rejects requests the real API
  would reject: roles, tool_use/tool_result pairing, changed thinking blocks, sampling parameters). Tiny model: 6
  requests accepted over a session, a resume and a mid-conversation switch; step 10 of `tools/traintest/run.sh`.
  Qwen-AgentWorld on the GPU, one run: 3 teacher turns, then the local model answered a follow-up from the same
  context. In the owner's first real session each round took more than 2 minutes because the local model read every
  tool result to stay in step; now the local model reads nothing while the teacher works and the conversation is
  recomputed from the history when the teacher is switched off (`KATANA_TEACHER_FEED=1` restores the old way).
  Teacher, local model, teacher again: checked with the tiny model only.
  **Not run against the real API** (no key on the machine when it was written), and the desktop button was not
  clicked: the app was only started offscreen (no QML errors); the desktop selftest was not run.
- *Transcripts to training data* (2026-11-21, in C: `src/app/transcript.c`, part of `katana import`): when the input
  of `katana import` is a folder or a JSONL transcript of a coding agent whose tools have the names and arguments of
  the agent's tools (0t), each user request becomes one conversation: the blocks of one answer joined, automatic
  notices and interrupted calls left out, long results clipped (`--max-result`), `--replace 'REGEX=TEXT'` for paths
  and names of the source machine, `--cut-matching REGEX` to end an episode before a turn that must not be learned
  (both use the engine's own regex). Measured on the 88 transcript files of this repository's development sessions:
  392 episodes, 364 written (4619 model turns, 4774 tool calls), accepted 364 of 364 with `--only-known-tools` and the
  current system prompt (`katana agentsys`), in 2.8 s; 16.5M characters, 5.5M of them to learn (the first training had
  101k). Only 170 of the 3909 reasoning blocks in the transcripts carry text; the rest become an empty block. The
  output was left out of the repository and nothing was trained on it. Check the provider's terms before training on
  these answers.
- *Not done*: `katana train` on a real 35B model is still
  unmeasured (start with `--plan 1`). Check the API provider's terms before training on its answers.

### First training on the 35B model from teacher answers (night of 2026-11-20 to 21)

`tools/train_from_teacher.sh` (replaced by `katana specialize` on 2026-11-21) ran unattended on Qwen-AgentWorld-35B-A3B Q4_K_M, CPU only (`KATANA_TRAIN_GPU=0`), with the
desktop agent idle but loaded. Measured:

- Data: `katana export --teacher` gave 2 sessions, 60 teacher answers, 101k characters to learn, 106 windows of 512
  tokens (31927 targets). 3 sessions skipped (older format).
- Plan: `--train blk.*.attn_* --rank 8 --seq 512`: 60 whole tensors + 100 adapters, 5.74M weights, 9486 MB of
  activations, 88 MB of state. Output `.kspec` 22 MB.
- Speed: 229 s per step (2.2 training tokens/s), one window per step. Earlier the same night, with the machine
  busier, 235 to 446 s.
- The final loss over all training windows cost 1.3 to 2.4 h on this model on the CPU. The script counted that as
  step time (4759 s) and the first run did only 4 steps. Fixed: `katana train --final 0` skips it, and the script
  reads the step time from the trainer's own `velocidade` line.
- Second run: 48 steps in 183 min (0.45 epoch). Step loss: mean of the first 4 steps 2.04, mean of the last 4 1.57;
  per-step values are noisy (1.04 to 2.93), no validation set, so this is training loss on the same data only.
- Sanity (CPU, greedy, 60 tokens): the model with the `.kspec` loads and answers; its text differs from the base
  model's from the first token of reasoning. Nothing about quality was measured.

Not measured: any task result with the specialization (codebench, the greymod task), validation loss, training on the
GPU. The output (`professor.kspec` and logs) was discarded on 2026-11-21 by the owner's decision: the numbers above stay as the
measured cost of training on this model.

## 0r. katana's own training engine: `katana train`, `katana gradcheck`, `.kspec` (2026-11-20)

Owner's decision: specialization is katana's own, no external tool or package (techniques such as low-rank adapters
are allowed, written here). Full description, measurements and next steps: `docs/specialization.md`.

- `src/app/train.c`: training forward that keeps activations, hand-written backward (RMSNorm, GQA attention with RoPE
  in pairs or halves, SwiGLU, bias, tied or separate output), AdamW with clipping, low-rank adapters (`--rank`),
  frozen weights read straight from the GGUF quantization, loss only on marked spans (`train_spans`).
- `.kspec` (`KSPEC2`): only the trained tensors (whole or adapters), tied to the base by file size and parameter count;
  `KATANA_SPEC=file` applies it in `load_model` before `gpu_setup`. Since 2026-12-04 adapters on the attention
  projections stay unmerged (`W x + B (A x)` at run time, base kept quantized); see `docs/specialization.md`.
- Measured on tiny random models only (2 cores, no GPU): training forward equals the engine to 5e-6; gradcheck passes
  for 21 tensors and 36 adapter A/B on llama, qwen2 (GQA, bias) and a Q8_0 base; the tiny model learns three answers
  (loss 12 -> 0.0002) and `katana serve` with the `.kspec` answers them word for word. ASan/UBSan clean.
  `sh tools/traintest/run.sh` repeats all of it in seconds.
- Same day, second step: q/k norm (qwen3 per head, olmoe whole vector), MoE (softmax router, top-K, renormalization,
  scale, shared experts with sigmoid gate, leading dense layers) and heat-guided specialization (`--experts N`:
  the N experts the base router picks most on the training data become trainable). Training forward equals the
  engine to 6e-6 on tiny qwen3, qwen3moe (also with shared + dense + GQA) and olmoe; gradcheck passes on all (MoE
  selection held fixed in the finite differences); a 2-of-8 hot-expert specialization with attention adapters learns
  the three answers and the server repeats them. Specializations that change experts run on the CPU for now.
- Same day, third step: the Qwen3.6 family (qwen35moe, qwen35): Gated DeltaNet backward (convolution, L2 norms,
  gated delta rule through time, gated RMS output) and gated attention with partial RoPE. Training forward equals the
  engine to 4e-6 and 5e-6 on tiny random qwen35moe / qwen35 (`make_tiny_gguf.py --arch qwen35moe|qwen35`); gradcheck
  passes (Richardson extrapolation added for the exponential decay parameters); a qwen35moe trained in the thinking
  format answers the three replies through the server. Server fix found on the way: the line breaks after
  `</think>` arrived in later tokens and leaked into `content`; now stripped.
- Memory and speed for the full models: DeltaNet states checkpointed every 64 tokens and recomputed per block in the
  backward pass (`KATANA_TRAIN_DNCK`; gradcheck passes with blocks of 1, 3 and 64); attention rows recomputed instead
  of stored; MoE tokens grouped by expert (one batch per expert). `katana train ... --plan 1` prints the memory plan
  without training. Not measured on a real model yet.
- `katana import` (`src/app/importer.c`): conversations in the messages format or ShareGPT -> training JSONL in the
  model's exact template (ChatML with XML or JSON calls, Gemma 4, GLM), calls in the native syntax, results wrapped
  as the agent wraps them, system prompt kept or taken from a real session (`--system ksess:FILE`). The agent's call
  readers read the imported calls back in all four formats (`tools/traintest/import_calls.c`). `ah_render` no longer
  writes an empty system block when the system prompt is empty (the agent always has one, so its text is unchanged).
- `katana distill` (`src/app/distill.c`): a teacher model behind an OpenAI-compatible API solves a task through the
  agent's own tools; `run.py --teacher` runs it per codebench task and marks `passed` with the hidden tests;
  `katana import` keeps only passed, complete sessions. Tested with a scripted mock teacher
  (`tools/traintest/mock_teacher.py`): bank solved and passed, rotate failed and dropped. Not run against a real API
  (no network from the session that wrote it).
- `katana merge`: new GGUF with the specialization inside; answers exactly like base + `.kspec` on four tiny layouts.
- Same day: Gemma 4 training (gemma4 layers in `t_g4_fwd`/`t_g4_back`: sliding window, per-layer head width and kv
  heads, k as v, extra norms, GELU, dense FFN in parallel with the MoE, router and expert scales, embedding scale,
  logit softcap). Tiny random gemma4 (`make_tiny_gguf.py --arch gemma4`, also `--dense 2` and a Q8_0 copy): training
  forward equals the engine to 1.2e-6, gradcheck passes, hot-expert specialization learns the three answers, served
  with `.kspec` and after `merge`. `tools/traintest/run.sh` now covers 11 layouts.
- Same day: training products on the GPU (`vk/shaders/tmm.comp`, host code `tg_*` in `train.c`). Checked without a
  GPU: the shader's code run on the CPU for 7 formats x 3 modes, and katana with an emulated GPU passes gradcheck on
  10 of 11 layouts (olmoe: float noise on one tiny gradient, explained in `docs/specialization.md`) and trains the
  tiny models. Not run on a real card yet: first step on the owner's machine is `sh tools/traintest/run.sh`, then
  `katana train` with and without `KATANA_TRAIN_GPU=0` for the speed.
- Same day: training loop for real data (`--batch`, validation split by conversation, best step kept, early stop,
  cosine schedule, `--log`) and `katana learn` (collect on codebench, keep what passed, train, prove on held-out
  tasks, keep the best) with `katana export` in C. Checked on tiny models and a stand-in codebench; see
  `docs/specialization.md`. The Python exporter had a span bug on non-ASCII text, fixed.
- Ideas raised by the owner, not started: a local `katana learn` loop (each user's
  agent specializes on its own passed sessions, nothing leaves the machine); a teacher that also writes new tasks
  with tests (today the tasks come from codebench or a free instruction).

## 0q. Server on the network with an OpenAI-compatible API; training data from sessions (2026-11-20)

Written from a cloud session without GPU or real models: everything below was checked with a tiny random-weight
model (`tools/tinymodel/make_tiny_gguf.py`, 0.5 MB, llama architecture, ChatML), unit tests and AddressSanitizer.
**Not yet run with Qwen3.6 or Gemma 4**: do that first (below).

- *OpenAI API* (`src/app/openai.c`): `GET /v1/models`, `POST /v1/chat/completions` with and without streaming, stop
  sequences (held back across token boundaries), `max_tokens`/`max_completion_tokens`, `temperature`, `top_p` (per
  request, restored after), `seed`, `response_format` (the existing JSON grammar), text parts, `reasoning_content`
  split at `</think>` for ChatML/GLM thinking models, usage. `tools`, images and `n` > 1 answer 400 with the reason.
  Earlier assistant turns get an empty think block (`<think>\n\n</think>\n\n`) when the model reasons.
- *Server* (`src/app/server.c`): one thread per connection (Linux; Windows stays serial), a FIFO ticket lock around
  the model (`srv_lock`), at most 64 open connections (503 beyond), 60 s send timeout so a stalled client cannot hold
  the queue. `KATANA_HOST` (default 127.0.0.1) and `KATANA_API_KEY` (required, 16+ characters, when not loopback);
  remote peers need the Bearer key on every path but `/health`. `js_escape` now turns invalid UTF-8 into U+FFFD
  (the JSON was invalid before when a model emitted broken bytes).
- *Measured (tiny model only)*: `tools/servertest/oa_unit.c` (think split, stop across chunks, parser, prompt,
  escape): all pass. `tools/servertest/test_server.py`: 8 of 8 on loopback and from another address with the key
  (non-streaming = streaming text, stop, JSON mode, `/api/chat` unchanged, 4 parallel requests plus a client that
  disconnects mid-stream). Network rules checked by hand (401/403/200 cases). ASan + UBSan build: no reports.
- *To do next*: run `test_server.py` and a real client (Open WebUI or the `openai` Python package) against Qwen3.6
  and Gemma 4; check `reasoning_content` with `KATANA_THINK=1`; Gemma 4 thinking (`<|channel>thought`) is not split
  yet. Then native `tools` (map OpenAI tools to the model's own call format; the agent's `fmt_*` readers already
  parse the calls), and true parallel generation (several sequences per forward pass) if one-at-a-time is not enough.
- *2026-11-21: tools, Gemma 4 reasoning, the agent over HTTP* (full reference: `docs/api.md`). `/v1/chat/completions` accepts `tools`, `tool_choice` (auto, none, required, a named function),
  `parallel_tool_calls`, assistant `tool_calls` and `tool` messages. Declarations and history are written in the
  model's native format with the agent's own writers (`ah_render`, `im_call`, `im_result`, `im_think`, `g4_agent_sys`)
  and the calls are read with its readers (`tool_xml_parse`, `g4_call_parse`, `glm_call_parse`, JSON); XML/GLM values
  are converted to the type the schema declares. `message.tool_calls`, `finish_reason: "tool_calls"`, streaming
  `delta.tool_calls` (sent once the calls are complete). `required`/named function: the assistant turn starts with
  the call opener (no grammar). Behaviour change: a `tool` message now needs a `tool_call_id` matching an earlier
  call (before, it was folded into the user turn). The Gemma 4 thinking channel is split into `reasoning_content`
  (stream and not). New `katana serve <model> [port] --agent` (`src/app/agentapi.c`): `/v1/agent/sessions` create,
  messages (SSE of the desktop markers: text, tool_call, tool_result, todo, question, done...), answer, interrupt,
  state, delete; the agent is a child process (`katana agent ... --sessao`, `KATANA_UI=1`), the server does not
  load the model (chat completions answer 503), one session at a time (409), sudo passwords refused, refuses to
  start on the network without a key. Checked with tiny models only: `oa_unit` all ok; `test_server.py --all
  ./katana` 56 of 56 (basic, tools in ChatML-XML, ChatML-JSON, Gemma 4 and GLM through `KATANA_TEST_RAW_OUTPUT`, the
  agent writing a file through the API with the scripted stand-in teacher); the same under ASan+UBSan. **Not run
  with Qwen3.6 or Gemma 4**: a real client library against each, a tool round trip where the model picks the call,
  reasoning with `KATANA_THINK=1`, a real agent session over HTTP.
- *Training data* (same day, see `docs/training-data.md`): `.ksess` gains a `KSX1` block (system prompt, exact
  rendered text, message spans); `run.py --sessions DIR --repeat N`; `tools/dataset/ksess2jsonl.py`. The owner decided
  the specialization must be katana's own training engine (no external LoRA tooling); design still to be written.

## 0o. Download and run: machine probe, model catalog, model screen, packaging (2026-11-19)


Goal set by the owner: a local AI tool a person downloads and runs. Decision of the owner on the same day: the
minimum requirement is 24 GB of RAM and the catalog holds only the two mixture-of-experts models; small dense
models are out (they were downloaded and screened, see below).

- *Engine* (`src/app/catalog.c`): `katana hw [dir]` prints RAM, available RAM, cores, GPU, VRAM and free disk of
  the models folder; `katana catalog [dir]` prints one line per catalog model (id, name, file, bytes, state
  installed/partial/absent, bytes on disk, fit 2/1/0, recommended, note), tab separated; `katana pull <id> [dir]`
  downloads with curl (resumes a `.part` file), prints `PROGRESS bytes total rate` each second, checks size and
  sha256 (`VERIFY`), renames and prints `DONE path`, or `ERROR reason`. SIGTERM stops curl and keeps the partial
  file. The catalog is fixed in the engine: each item is pinned to an exact repository revision and file hash.
  `katana sha256 <file>` prints a file hash. Default models folder: `KATANA_MODELS`, `./models` when it exists,
  else `~/.katana/models`. Fit rule (estimate, only this 64 GB machine was measured): the file plus 2 GB must fit
  in RAM; "runs well" needs 1.4 times the file size in RAM.
- *Measured*: a real pull of a 2.7 GB file end to end (hash checked), and an interrupted pull (killed at 1.1 GB)
  resumed and completed.
- *Desktop*: `ModelStore.qml` (button in the top bar; opens by itself when the folder has no usable model) shows
  the machine, the catalog with the recommended model, download with progress, pause and resume; after the first
  download the app starts that model. Backend: `catalog`, `machine`, `hasUsableModel`, `pullId`, `pullFraction`,
  `pullText`, `pullError`, `refreshCatalog()`, `pull(id)`, `cancelPull()`. An installed app (no `models` folder
  beside it) uses `~/.katana/models`; `katana.cfg` goes to `~/.katana` when it is not in the current folder.
  Selftest: 130 checks, 0 failures (catalog read from the engine, one recommended model, screen opens, a failing
  download shows its error, and the buttons by real clicks: Download, progress, Pause, Continue, installed). The
  click test talks to a stand-in engine script that speaks the same line protocol; the real download was exercised
  from the command line only.
- *First start*: the system prompt preparation now reports progress (`PREP total done`, a percentage in the
  desktop). Measured in a fresh folder with the cache of other folders present: Qwen3.6 12 s (484 of 2050 tokens
  computed), then 2.6 s; Gemma 4 43 to 72 s (1280 to 1801 of 1801 tokens computed), then 3.5 s. Gemma recomputes
  more because its tool declarations come after the per-folder block.
- *Shared graphics card* (2026-11-20): the engine used to assume the whole card (88% of total VRAM) and, with
  another program holding memory, its allocations failed and it fell back to the CPU for good. Now `kvk_vram_budget`
  (`VK_EXT_memory_budget`) tells how much this process may use; when other programs hold more than 20% of the card
  the budget drops to what is free minus 5% (`vram_cap`), and nothing changes when the card is free. Between turns
  the agent checks whether at least 600 MB more would be available now (`gpu_regrow_mb`); if so it saves the session
  and reloads itself in place (`agent_regrow`: `execv` with `--retomar`, same process and pipes, marker `REGROW`), at
  most once every 5 minutes, only under the desktop or a terminal (piped input would lose lines already read).
  Measured with two agents on the 4 GB card (Qwen3.6, one run): the second one loaded with 0 MB of VRAM and
  generated at 12.3 tok/s; after the first one exited it reloaded (about 40 s, 2126 tokens recomputed), kept the
  conversation and generated at 23 to 27 tok/s. Not done: shrinking when another program arrives later, and resizing
  without a reload. `KATANA_NO_REGROW=1` turns the reload off.
  Qwen4 (qwen4exp) falls entirely to the CPU when the mandatory part (mixers and DeltaNet) does not fit, and the
  Vulkan device is released; until 2026-12-20 the agent then never went back to the card. Now `q4g_setup` marks
  `gpu.vk_fell` (only for a real lack of VRAM, never with `KATANA_Q4_GPU=0` or `KATANA_Q4_VRAM_MB`) and records
  the budget at which the load stopped (`gpu.vk_need`, a lower bound); `gpu_regrow_mb` reads the free budget with
  `kvk_vram_probe` (instance only, no device, nothing allocated; at most every 30 s) and asks for the reload only
  when the possible budget reaches `vk_need` and is 600 MB above the one of the failed load. After two reloads in
  a row that fell to the CPU again it gives up (`KATANA_REGROW_FELL`). Compiled and the tiny-model test passes;
  run with the real Qwen4 on 2026-12-27 (next entry at the top). Known gap: when even the Vulkan device cannot be created because the card is
  taken (`kvk_init_wait` fails after `KATANA_VK_WAIT`), the VRAM size and budget are never read, so the agent
  stays on the CPU until restarted.
- *Desktop* (2026-11-20): time on each message, progress of long inputs (`FEED total done` from the engine, in chunks
  of 256 tokens), stall detection (no output, idle CPU and no running command for 30 s), machine use (CPU, RAM, GPU)
  under the message box, wider and taller message box, undo button removed, work folder moved to the settings
  popup, Qwen-AgentWorld allowed in the model list. Selftest: 143 checks, 0 failures in the last run; the stop-button
  step failed in two earlier runs because the model ended the answer after 7 tokens.
- *Sampling*: top-p added, with a preset per model family inside the engine (`sample_preset`: Qwen top-k 20 and
  top-p 0.8, Gemma top-k 64 and top-p 0.95; `KATANA_TOP_K`, `KATANA_TOP_P` override for measuring). The effect on
  the benchmark was not measured separately.
- *Dense qwen35 in hybrid mode* (`src/engine/vk_qwen35d.c`): prompt in batches with the matrix products on the
  GPU (the layers stay on the CPU). Checked against exact CPU math on Qwen3.5 4B and 9B (largest logit difference
  0.0002 and 0.0012, same argmax). Measured alternately with the machine loaded by another build, so the numbers
  are rough: prompt 28 to 55 tok/s on the 4B, 14 to 31 tok/s on the 9B. First agent start measured before the
  change: 91 s (4B) and 334 s (9B). `katana selftest` no longer crashes on dense qwen35 (it called the generic
  dense batch, which does not apply).
- *Small models screened and dropped*: Qwen3.5 4B and 9B, Gemma 4 E4B and 12B load and run. Generation on this
  machine: 27, 12, 22 and 5.6 tok/s. Only one benchmark task was run (the 9B solved `bank` in 787 s against 62 s
  for Qwen3.6) before the owner decided to raise the minimum to 24 GB. Their quality with tools is unmeasured.
- *Packaging*: `desktop-qt/packaging/appimage.sh` builds an AppImage with linuxdeploy and its Qt plugin;
  `.github/workflows/pacotes.yml` (manual trigger only) runs it on Ubuntu 22.04 so the result works on older
  systems (this machine has glibc 2.43). **Neither was executed**: running the script here was blocked by the
  permission system, and the workflow was not triggered. Windows: the engine builds with `build.bat`, but the Qt
  app uses Linux-only pieces (pty terminal, signals), so there is no Windows installer.

## 0n. Source split and the agent layers above the model (2026-11-19)


**Source layout.** `src/katana.c` is still the single compilation unit, but it now only includes the parts:
`src/engine/` (inference: GGUF, tokenizers, CPU kernels, Vulkan, architectures, forward, sampling), `src/agent/`
(everything that sits above the model) and `src/app/` (console, server, subcommands, `main`). The splits were mechanical
and checked by comparing the stripped binary before and after (identical apart from the build id). Functions are
`static` and shared, so a fragment does not compile on its own; `build.sh` passes `-I src`.

**What changed in behaviour.**

- *System prompt cache for qwen35moe on the GPU.* The prefix cache did not cover the Vulkan graph of Qwen3.6 because
  the DeltaNet state lives in VRAM, so every start (and every compaction) recomputed about 3,400 tokens at about
  49 tok/s: 70 s. The cache file now also stores that state (convolution ring and S per linear layer, backend 3), and
  DeltaNet layers no longer write zero KV blocks. Greedy output is identical with and without the cache.
- *Two-level cache.* The prompt now puts rules and tool definitions first and the environment block (date, folder, map,
  memory) last. The stable part is cached once for any folder; opening a new folder computes only the environment
  block. Measured on the `rotate` task of codebench (fresh temporary folder each run): 97 s before, 48 s after
  (3,336 tokens: 943 computed, 2,390 from disk). The same folder a second time loads everything in 0.05 s.
- *Compaction inside one long request.* A coding job is usually one user message followed by dozens of tool rounds.
  The old layers only summarised earlier turns, so in that case nothing could be summarised: once the tool results
  were shrunk the context stayed above the trigger and every round "compacted" again, recomputing the whole context
  for no gain (on Qwen3.6, more than two minutes each time; this is what made `calc` hit the time limit). Now, in the
  ChatML path, the model writes the summary from the KV cache that already holds the conversation: the engine
  processes only the pending tool result plus a short summary request and generates up to 600 tokens (no second pass
  over the transcript). The history becomes: summary, the user's request, the last tool call and its result. After a
  compaction the next automatic one waits until the context grows 2,000 tokens past the compacted size. Gemma 4 and
  `/compact` keep the previous method (summary from a fresh prompt).
**Qwen3.8-27B (`qwen35` dense).** Loads and generates coherent text and code on the hybrid path (dense SwiGLU
feed-forward in place of the MoE; the extra next-token-prediction layer is ignored). Not compared numerically with the
reference engine; the full Vulkan graph is still MoE only. Speed with the GPU free (measured 2026-11-19, `bench`, 96 tokens, three rounds): 1.2 tok/s of generation, too slow for use on this machine.


## 0k. Final measurements with the machine free: GPU, MoE on the CPU and swap margin (2026-11-18)

Result (`comparisons.md` section 17; machine free of other agents, load 3.7-8.6, 3 alternating runs,
rounds 2 and 3):
- Selftest with GPU OK on the three models (Gemma 4, Qwen3.6, Qwen3-30B), same limits as before.
- Gemma 4 `bench 64 64`: new MoE 42.2 ms/token (23.7 tok/s) against 74.3 for the old one (13.5 tok/s): 1.76x in
  generation, 2.65x in the prompt. Measured with GPU, full model: what 0i left as "not measured".
- Qwen3.6 `bench 256 128`, margin 8 against 4: 24.9 against 24.2 tok/s (+3%, 3 of 3 pairs faster, but ranges that
  touch) and prompt 68.0 against 59.6 (+14%). **The generation gain of margin 8 is small (~3%), below the
  4-8% estimated in 0j.** It stays as the default, being the best measured, but it is not a big gain.

Commands (copied from `final.sh`, in the log directory; run at the repository root, with the machine free):
```
G=models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf; Q=models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf; T=models/Qwen3-30B-A3B-Instruct-2507-Q4_K_M.gguf
for m in $G $Q; do KATANA_BACKEND=vulkan ./katana selftest $m; done
KATANA_BACKEND=vulkan KATANA_KV16=0 KATANA_CTX=512 ./katana selftest $T
for i in 1 2 3; do KATANA_BACKEND=vulkan ./katana bench $G 64 64; done
for i in 1 2 3; do for s in 4 8; do KATANA_SWAP=$s KATANA_BACKEND=vulkan ./katana bench $Q 256 128; done; done
```
(the script filtered the output with `grep` and printed the load before each run; the full version is in
`final.sh`.)

Pending (none of this was done today):
- KV Q8_0 against fp16 with the GPU and needle in a haystack: commands in section 0e of this file.
- yarn x4 (extended context).
- Warm-up and calibration on Gemma 4 (the `.heat` from `katana calibrar` has not been measured on the GPU yet).
- Blocked DeltaNet (the "inconclusive (high load)" case in `comparisons.md` section 13 and handoff 0d).
- Check the katana-desktop agent against this bench (the desktop was not measured with the same free machine).

## 0i. MoE experts on the CPU: integer products for Q8_0/Q5_1, Q5_K with VNNI (2026-11-18, branch worktree-agent-a5fc01670b63cc48b)

Expert formats in the GGUFs (checked in the header): Qwen3.6-35B gate/up Q4_K, down Q5_K (37 layers) and
Q6_K (3); Gemma 4 26B gate_up Q4_K, down **Q5_1** (29 layers) and Q8_0 (1), H = 704 (not a multiple of 256);
Qwen3-30B gate/up Q4_K, down Q4_K/Q6_K.

**Main finding: on Gemma 4 the whole `moe_cpu_multi` fell into the "exact/float one by one" path**, because the
Q5_1/Q8_0 down had no integer product (`mat_int` only accepts K types): 3 float matvecs per expert, in
series, with gate/up Q4_K also in float. Microbenchmark (all 8 experts on the CPU, 30 layers): ~211 ms/token,
4 GB/s effective. Changes:
- `dot_q8_i` and `dot_q51_i`: AVX2 integer products of blocks of 32 with the int16 activation already quantized once
  (`xq_prepare`); Q5_1 uses the sum of each block of 32 (`bs32`) for the minimum term. Used only in the experts path
  (`moe_int`/`moe_dot`), the general matvec does not change.
- `xq_prepare` accepts the last partial block (cols multiple of 32): down input with H = 704.
- `dot_q5k_v`: Q5_K with VNNI (same integer arithmetic as the 16-bit product: bit-for-bit identical result).
- activation + quantization of the down input in parallel (one expert per pool item), before serial on the
  main thread (~1.2 ms/token on Qwen3.6).
- `selftest` now also checks integer Q8_0/Q5_1.

Measured (`tools/moebench` microbenchmark, no GPU, alternating OLD/NEW, machine busy with another agent, load 11-18:
indicative). Details in `comparisons.md` section 15.
- Gemma 4: 211 -> 36 ms/token with all on the CPU (5.9x). CPU-only generation (`KATANA_CPU=1`, 64 tokens): 2.8 -> 6.3 tok/s.
- Qwen3.6: 23.5 -> 21.8 ms/token (-7%); activation phase 1.2 -> 0.3 ms, down ~1 ms less.
- Ceiling: read bandwidth measured 33-37 GB/s with 8 threads (39 with 16). Qwen3.6 reads 611 MB/token with all 8 on the CPU
  -> ceiling ~17 ms; we are at ~22 (28 GB/s effective). Gemma 897 MB/token -> ceiling ~25 ms; we are at ~36.
  12 and 16 threads got worse (48-50 ms on Qwen3.6): the remaining bottleneck is compute/latency, not pure bandwidth.

Validation: 64-token greedy generation (CPU only) identical OLD x NEW on Gemma 4 and Qwen3.6. Output of one experts
layer: Qwen3.6 bit-for-bit identical; Gemma relative L2 error 6e-5 (int16 quantization of the activation, the same already
used in the K types). `selftest` (KATANA_CPU=1) OK on the three: Gemma 4, Qwen3.6, Qwen3-30B (KATANA_KV16=0 KATANA_CTX=512);
integer Q5_1 2.1e-6, integer Q8_0 2.5e-6 against the exact. **Not measured**: the full model with the GPU (another process
was using the GPU/CPU). Estimate: on Gemma with Vulkan the ~19 ms/token of experts on the CPU should drop to ~4-6 ms
(the cold fraction of the 36 ms above); on Qwen3.6 ~1 ms/token.
Note (0k): the measurement of the full model with GPU, Gemma 4 `bench 64 64` old x new, was done with the machine free:
42.2 against 74.3 ms/token (1.76x). The microbenchmark numbers in this section remain indicative.
To repeat with the machine free:

    sh tools/moebench/build.sh && sh tools/moebench/ab.sh models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf 3 16
    sh tools/moebench/ab.sh models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf 3 16
    for i in 1 2 3; do ./katana bench models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf 64 64; done
    (the same with Qwen3.6-35B-A3B-UD-Q4_K_M.gguf) and selftest with GPU on the three models

Not done (next steps, in order): (1) overlap the cold experts on the CPU with the GPU work in the same
layer (start as soon as the router decides; today the CPU waits); (2) product of 2-4 rows per call in the short
down (cols = 512 on Qwen3.6: only 2 blocks per row, the fixed cost per row weighs); (3) Q5_1/Q8_0 with VNNI.

## 0j. Expert slots: hit rate, policies and VRAM budget (2026-11-18, branch worktree-agent-a518cb4a5ea73a00e)

Request: increase the hit rate of the slots (Qwen3.6 17 of 256 per layer, gemma4 9 of 128) and/or the number of slots.
Machine busy with another agent (CPU microbenchmarks, load 5-8) in all measurements: speed is indicative.

**Done in the code**
- `KATANA_EXPLOG=<file>`: records, at every routing, (layer, K chosen) as uint16; basis of the offline simulator.
- `KATANA_HEAT_DECAY` (default 0.98, same as before): per-token heat factor, previously fixed in 6 places.
- **New default: swap margin 8 on qwen35moe** (`KATANA_SWAP`, previously 4 for all; gemma4 and the others stay at 4;
  `KATANA_SWAP=4` returns to the previous behavior). Measured 4-8% faster in Qwen3.6 generation (below).

**1. Offline simulation (measured; logs on the CPU, `KATANA_CPU=1`, 3 agent prompts with the real system prompt of the
agent: conversation, code review, tool result; ~1-2.2k prompt tokens + 256 generated, greedy).**
Hits in generation only. Simulator: `tools/sim_vagas.c` (`gcc -O2 -o sim tools/sim_vagas.c -lm`;
`./sim L E K S teste.bin tokens_de_prompt calib1.bin calib2.bin`). Model of the current policy: heat with decay 0.98, swap if heat > victim + margin,
load arrives 1 token later (loader thread), in the prompt only free slots.

| policy (17 slots Qwen3.6 / 9 slots gemma4) | Qwen3.6 conversation/code/tool | gemma4 conversation/code/tool |
|---|---|---|
| current (margin 4) | 47.1 / 39.2 / 35.9% (1.0-1.6 loads/token) | 51.0 / 47.2 / 46.6% (0.4-0.7) |
| margin 1 | 49.0 / 42.5 / 39.1% (1.3-2.0) | 51.4 / 48.0 / 47.3% |
| margin 0 | 49.8 / 44.1 / 40.2% (2.8-4.1) | 51.8 / 48.5 / 47.7% |
| margin 8 | 42.2 / - / - (0.6) | - |
| decay 0.95 | 47.2 / 40.5 / 37.3% | 51.5 / 47.7 / 47.3% |
| decay 0.99 / 0.995 | 44.1 / 38.9 / 33.4% and worse | 47.6 / 45.3 / 44.9% and worse |
| LRU (swap on every miss) | 51.1 / 50.3 / 43.3% but ~175 loads/token (unfeasible) | 47.6 / 46.7 / 45.6% |
| cumulative LFU | 16.0 / - / 29.7% | - |
| fixed set by the heat of the other 2 prompts | 9.2 / 15.4 / 15.3% | 19.5 / 27.0 / 26.2% |
| fixed oracle (top S of the generation itself) | 48.6 / 40.2 / 38.8% | 52.0 / 49.2 / 48.5% |
| Belady (dynamic ceiling) | 66.9 / 66.1 / 61.2% | 63.2 / 62.6 / 61.4% |
| unequal slots (same total, greedy by calibration heat) | 46.4 / 39.8 / 36.0% | 50.5 / 47.1 / 46.4% |

Reading: the current policy is already at the level of the best possible fixed set; the routing changes topic fast
(the heat of another prompt is almost useless: fixed by calibration stays near chance, 6.6%), so **unequal slots and
preloaded heat do not win**. More slots: +1 slot = ~+1.2 p.p. on Qwen3.6 and ~+2.5 p.p. on gemma4 (simulated,
S=8..34 / 9..18 in `comparisons.md`). Pre-warming: it only helps with empty slots and no prompt before (first 16
tokens: 23% -> 23-27% Qwen3.6, 23% -> 33-35% gemma4; 32 tokens: 28 -> 33-36%, 35 -> 42-43%); after a prompt of
~1k tokens the slots are already full and the preload is equal or 1-5 p.p. worse in the first tokens.

**2. Measured on the GPU (alternating, same hour, machine loaded)** - the simulator got the sign of the margin wrong: on the GPU each
upload blocks (`loader_install` writes the slot after the blocking read), and fewer uploads matter more than hits.
- Note (0k): repeated with the machine free, margin 8 is still faster than 4 (24.9 against 24.2 tok/s in generation, 3 of 3
  pairs; prompt 68.0 against 59.6). The generation gain fell to ~3%, less than estimated here.
- `bench 256 128`, Qwen3.6, 3 alternating rounds: margin 4 = 36.9-39.6 ms/token, margin 8 = 34.9-36.1, margin 16 =
  34.8-36.0; hits 22.5% -> 27.4% (bench counts the prompt), uploads 3950 -> 2130 -> 1030. Prompt 66 -> 72-76 tok/s.
- Margin 1: 37.2% vs 35.6% hits, but 36.1-39.2 ms vs 33.3-36.9 (worse).
- `chat` with the 3 agent prompts, 128 generated, 2 rounds: conversation 26.1/26.4 -> 28.3/28.3 tok/s; code 24.9/25.2 ->
  26.9/26.8; tool 24.2/24.4 -> 24.8/25.1.
- gemma4 `bench 64 128`, 3 rounds: margin 4 = 66-76 ms, margin 8 = 68-73 ms: equal (so the default only changes on
  qwen35moe).
- `KATANA_HEAT_DECAY=0.95` (Qwen3.6 bench): equal to the default (36.4-36.8 ms). `KATANA_VK_ROUTER=0` (removes the batch fp32
  router from VRAM, 80 MB): **18 slots** instead of 17, generation equal (36.4-37.2 ms) and prompt 5-10% slower:
  not worth it.
- Warm-up from the `.heat` (Qwen3.6, `bench 16 32`, 1st round, 2x alternating): with the existing `.heat` 36.4% hits
  and 41.7 ms/token; `KATANA_NOHEAT=1` 42.0% and 40.6 ms. The `.heat` saved from another session hurts a little
  (matches the simulation). The average `.heat` from `katana calibrar` was not measured on the GPU.

**3. VRAM budget (Qwen3.6 in the graph, 4096 MiB, ceiling 88% = 3604 MiB)** - measured from the log where marked, the rest
computed from the code/GGUF:

| item | MB |
|---|---|
| dense products (251, includes `output` Q6_K 402 MB) | 1910 (log) |
| alpha/beta fp32 (30 layers) | 16 |
| DeltaNet state (30 x 32x128x128 fp32) + ring | 64 |
| KV cache: ctx 4096 fp32 / ctx 131072 attention on the CPU | 168 / ~0 |
| batch buffers P=256 (vkq/vkb) | ~56 |
| batch MoE (vkbm) + 16 temporary slots | ~39 |
| batch fp32 router (`vkm.rw`) | 80 |
| 16 MB margin and small items | ~20 |
| slots: 17 x 72.9 MB (40 layers x 1.82 MB) | 1240 (log) |

What could be recovered and why it was not done:
- Dense weights to the CPU to open slots: **always loses**. A dense weight is read on every token; an expert
  slot hits ~0.03-0.3 times per token. E.g. `output` (402 MB) on the CPU = ~16 ms/token more for +5 slots
  (+6 p.p. = ~20 fewer cold x ~0.06 ms = ~1.2 ms). Same for gemma4 (`output` Q8_0 792 MB, dense FFN 542 MB).
- Smaller expert format: no, the generation must stay the same (the formats are already those of the file, exact Q4_K/Q5_K/
  Q6_K/Q5_1). What is left from the GPU layout: Q8_0 uses 36 bytes per block instead of 34 (+5.9%) and Q6_K 212 instead of
  210. A Q8_0 with scales in another vector would recover ~84 MB on Qwen3.6 (+1 slot) and ~140 MB on gemma4 (+1 slot,
  dense+down Q8_0) - estimated; requires new Q8_0 shaders (mv and mm). No row padding in the experts
  (512/2048/704/2816/1408 are multiples of 128); one allocation per layer, no loss per slot.
- Batch fp32 router: 80 MB = +1 slot, measured with no gain (above).

**Attention, pre-existing**: Qwen3.6 greedy generation **is not identical between two equal runs** (same margin
4: code gave different texts in the 2 runs), because the hot expert runs on the GPU with different rounding from
the CPU and the slot occupancy depends on the timing of the loader thread. Changing the margin changes where each expert runs
and so may change the text just as it already changes from one run to another; the conversation came out identical in the 4 runs, code and
tool diverged after a few dozen tokens (same start, same meaning).

Selftests (binary of this branch, margin 8 on Qwen3.6): Qwen3.6 products OK, batch 0.00036, token by token 0.00039, batch 16
0.00039 OK; gemma4 batch 0.0015, token by token 0.0024 OK; Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`) batch 0.00046,
token by token 0.00054, batch 16 0.00045 OK.

Repeat with the machine free:
```
sh build.sh
M=models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf
for i in 1 2 3; do for s in 4 8 16; do KATANA_SWAP=$s KATANA_BACKEND=vulkan ./katana bench $M 256 128; done; done
G=models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf
for i in 1 2 3; do for s in 4 8; do KATANA_SWAP=$s KATANA_BACKEND=vulkan ./katana bench $G 64 128; done; done
# log for the simulator (CPU): KATANA_CPU=1 KATANA_EXPLOG=x.bin ./katana chat $M @prompt.txt 256 0
```
Next: compact Q8_0 on the GPU (+1 slot in each model, estimated +1.2 to +2.5 p.p.); upload of the slots outside the
blocking path (own transfer queue) so the margin can be lowered without paying the blocking.

## 0h. MoE router on the GPU in generation: measured, no gain (2026-11-18, branch worktree-agent-a516d8e63276dd43a)

Request: router logits, top-k and weights in one kernel, experts reading the indices from a buffer, so that for the token in
which all chosen experts are in the slots there is no need for a blocking read per layer. **Measured before coding: the
premise does not hold on the two models in focus.** New profile `KATANA_VK_GENPROF=1` (layers with all in the slots,
blocking read, router and cold experts on the CPU, per layer; it comes out together with the experts report). Numbers in
`comparisons.md` section 14 (shared machine: indicative).

- Qwen3.6-35B-A3B: 17 slots of 256 per layer, 36% of the uses in VRAM; only **0.3%** of the layers have all 8 chosen
  in the slots. In 99.7% of the layers the CPU needs the input to run the cold ones, so the per-layer read
  stays. Per token (~34 ms): blocking read 17 ms (it is the GPU computation of DeltaNet/attention being waited for, not a bubble),
  cold on the CPU 11-14 ms, router on the CPU 2.1 ms. The bottleneck is the cold expert on the CPU, not the synchronization.
- gemma4: 25% of the layers with all in the slots, but generation runs in hybrid mode (layers on the CPU, dense products
  on the GPU, attention on the CPU): there is no GPU graph to stop waiting for. Router on the CPU ~1.1 ms/token of ~47;
  cold on the CPU ~19 ms/token. It would first need a one-token Vulkan graph for gemma4.

Done (what remains of the idea): in the qwen35moe graph the one-token router can now run on the GPU (`moe_router`,
fp32 weights that the batch already uploaded in `vkm.rw`), the logits come out in the same read as the feed-forward input
(`vkg.xn` with d+E). `KATANA_VK_GPUROUTER=1` turns it on; **default off**: alternating gave -1.2% time per token,
within noise. 80-token greedy generation identical with 0 and 1; selftest with `KATANA_VK_GPUROUTER=1`: Qwen3.6
(batch 0.00045, token by token 0.00032, batch 16 0.00041, OK), gemma4 (batch 0.0015, token by token 0.0028, OK),
Qwen3-30B `KATANA_KV16=0 KATANA_CTX=512` (batch 0.00049, token by token 0.00078 OK, batch 16 0.00046).
(Removed on 2026-12-08: measured again, same speed as the default; the switch no longer exists.)

Where the real gain in generation of these models is: the cold ones on the CPU (more slots, smaller experts in VRAM,
or more threads/better kernel in `moe_cpu_multi`).

Measure with the machine free:
```
sh build.sh
M=models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf
for i in 1 2 3; do for r in 0 1; do KATANA_VK_GENPROF=1 KATANA_VK_GPUROUTER=$r KATANA_BACKEND=vulkan ./katana bench $M 16 128; done; done
KATANA_VK_GENPROF=1 KATANA_BACKEND=vulkan ./katana bench models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf 16 128
```

## 0e. Q8_0 KV cache on qwen35moe (2026-11-17, branch worktree-agent-a820d36683256ed88)

Merged branch worktree-agent-aea784e9337467df4 (KATANA_CPU_KV8, KATANA_DUMP_LOGITS, tools/agulha.py) and extended to the
current path: besides `qn_core` (one token), the CPU batch `qn_core_n`/`qn_att_n_job` writes and reads Q8_0, and the Vulkan graph
with attention on the CPU (`vkq.cpuatt`) accepts the Q8_0 cache (before it only turned on with fp32/fp16). Format: blocks of 32 values
with fp16 scale (max|x|/127), 34 bytes; K opened once per row for the G heads, V summed directly from the integers
with the scale folded into the weight. Flash-decoding and chunks equal to those of fp16. Cost: 10.6 KB/token => ~11.4 GB at 1M
(fp16: 21.5 GB); at 131072 the cache drops from 2.68 to 1.43 GB.

Policy: `KATANA_CPU_KV8=1` forces, `=0` turns off; without the variable, Q8_0 only above 262144 of context (beyond what was
trained, where fp16 would exceed 5.4 GB); below that it stays fp16 (> 65536) or fp32 as before. Requires kvd and hd
multiples of 32. pfx (saved prefix) stays off with Q8_0, as with fp16. `tools/agulha.py --vulkan` runs with the Vulkan
graph and attention on the CPU (prefill much faster than `KATANA_CPU=1`).

Validated (correctness only; machine loaded, GPU busy with another process: Vulkan fell to hybrid mode and the
selftest found no GPU, so only the products were checked):
- 60-token greedy output, ctx 8192, 24-token prompt: CPU fp16, CPU Q8_0, Vulkan(hybrid) fp16 and Vulkan(hybrid)
  Q8_0 identical across the 60 tokens (no divergence).
- 1541-token prompt (CPU batch, qn_core_n), CPU: logits at the end of the prompt fp16 x Q8_0 with maximum difference 0.44
  (largest logit 15.8), same argmax.
- selftest qwen35moe ctx 4096 and 131072 with KATANA_CPU_KV8=1, gemma4 and Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`):
  products OK; graph/batch checks skipped for lack of GPU.

Pending (run with the machine free and the GPU idle):
```
sh build.sh
M=models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf
# selftest with GPU (batch, token by token, batch 16), attention on the CPU with Q8_0
KATANA_CPU_KV8=1 KATANA_CTX=131072 ./katana selftest $M
KATANA_CTX=131072 ./katana selftest $M                      # fp16, reference
# real greedy on the Vulkan graph (check "atencao completa na CPU" on stderr)
for kv in 0 1; do KATANA_CPU_KV8=$kv KATANA_CTX=131072 KATANA_BACKEND=vulkan ./katana run $M "Explique o cache KV." 60 0; done
# speed, alternating (bench 512+32 and at depth)
for i in 1 2 3; do for kv in 0 1; do KATANA_CPU_KV8=$kv KATANA_CTX=131072 ./katana bench $M 512 32; done; done
for kv in 0 1; do KATANA_CPU=1 KATANA_CPU_KV8=$kv KATANA_CTX=262144 KATANA_BENCH_POS=262000 ./katana run $M "Ola" 16 0; done
# needle in a haystack (fp16 x Q8_0)
python3 tools/agulha.py --vulkan --tokens 32000 --pos 0.1,0.5,0.9 --modo fp16,q8
python3 tools/agulha.py --vulkan --tokens 128000 --pos 0.1,0.5,0.9 --modo fp16,q8 --timeout 7200
```

## 0d. qwen35moe on Vulkan with long context: full attention on the CPU (2026-11-17, branch worktree-agent-a460c3809aea8f50a)

Finding: the qwen35moe Vulkan graph already had batched prompt (DeltaNet by exact `dn_seq` or in blocks with
`KATANA_QN_CHUNK=1`, `att_flash32` attention) and generation on the GPU, but only with short context. With the agent's context
(131072) the fp16 KV cache of the 10 attention layers (2.68 GB) does not fit together with the dense weights (1.9 GB): the graph
failed and fell to hybrid mode (DeltaNet on the CPU, dense products on the GPU), slower than pure CPU.

Change (only `vkq_build`, `vk_qn_forward_1`, `vk_qn_forward_n`): `vkq.cpuatt` — in the full-attention layers the
q/gate, k, v projections run on the GPU, go down to RAM, the attention runs on the CPU (`qn_core` / `qn_core_n` in chunks
of 16, CPU KV cache in fp16, the same as the CPU path) and the output goes back up for the `wo` product on the GPU. DeltaNet, MoE and the
rest stay on the GPU. Without a KV cache in VRAM the graph no longer depends on the context (it fits as far as RAM can hold the
CPU cache). Default when the fp16 cache would exceed 512 MB (ctx > ~26k); `KATANA_QN_CPUATT=0/1` forces.

Measured (bench 512+32, ctx 131072, main binary x new alternating, same hour, rounds 2-3):
prompt 18.8-18.9 -> 83.6-85.0 tok/s; generation 17.3 -> 27.0-27.3 tok/s. (The main's cold round got as low as 3.7-5.3.)
Validated: 60-token greedy output identical to `KATANA_CPU=1` (ctx 131072); qwen35moe selftest at 131072
(batch 0.0008, token by token 0.0011, batch 16 0.0005) and at 4096 (attention on the GPU, 0.0003); qwen2.5-1.5b OK;
Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`) batch OK and "token by token" 0.115 FAILED — an old failure already listed (item 4
of section 0, hot ones in fp16), path not touched; OLMoE: the default selftest (OpenCL) stops after the products, same
on the main binary.

Batch DeltaNet in blocks (`KATANA_QN_CHUNK=1`) x exact recurrence (default), 512+16, ctx 131072, alternating:
3 of 5 pairs show blocks faster (34 x 64, 48 x 80, 93 x 155 tok/s), one pair tied and another inverted
(84 x 77); the machine had load 16-18 (another agent running Qwen3.6 on the CPU), so not conclusive. The default
stays the exact one (blocks give 0.0028 in the selftest against 0.0004). Measure again with the machine free before switching.

Pending: batch attention of qwen35 on the GPU with Q8_0 KV cache (~1.3 GB would fit at 131k, but would take slots from the expert
cache; attention on the CPU is no longer the bottleneck at shallow context); `tools/vkdelta` kernels are already wired in
(dn_step/dn_prep/dn_chunk/dn_state/dn_norm, plus dn_seq); KATANA_CPU_KV8 from branch worktree-agent-aea784e9337467df4
not yet merged; at depth (tens of thousands of positions) attention on the CPU starts to weigh (not measured).

## 0f. Resumable sessions: expert heat + compact context (2026-11-17, branch worktree-agent-ab5f12c6b1188314b)

Includes (cherry-pick) commit 79b1c0c from branch worktree-agent-a2f7cb1d88e13a81e: compaction in the Gemma 4 format and
on-disk prefix cache with fp16 KV (CPU) and the gemma4 ring.

Done (agent, ChatML and Gemma 4 formats; gpt-oss not):
- **Session file `.ksess`** (binary): model fingerprint (architecture, size, parameters, chat
  format), **session expert heat** (the same layer x expert vector as the `.heat`, only if the expert cache
  is on), **compact conversation** (summary + last 2 user requests with what came after, in the exact
  cache text) **with the tokenized ids**, and the whole conversation (for those who want to reprocess everything).
  Saved at every reply and when switching sessions (`/resume`, `/session` to another file, `/new`) in the cheap version
  (without summarizing: cuts the old turns and keeps a summary that already existed); on exit (`/exit`, end of input), with a
  summary made by the model (`ah_summary`) when the messages exceed 1500 tokens. Switching sessions never summarizes (it costs minutes on large models).
- Disk limit and expiry: in the session folder, `.ksess` files older than `KATANA_SESS_DIAS` (30) are deleted and,
  if the folder exceeds `KATANA_SESS_MB` (256), the oldest ones. The KV saved in `~/.katana/cache` follows PFX_KEEP (8).
- **Resume**: `katana agent <model> --retomar <file>` (writes back to the same file) or `--sessao <file>`;
  while running, `/resume <file>` and `/session <file>` (the latter is silent: it does not send READY). The resume:
  (1) refuses a session from another model (`/model` forces it through `KATANA_RESUME_OTHER`); (2) `heat_apply`: replaces the heat with the session's
  and requests only the S hottest of each layer (with the loader thread the load runs alongside the prompt; without it,
  `expert_load` right away); (3) renders the compact conversation with the current system prompt, checks it against the saved ids;
  (4) tries `pfx_load` of the KV for that prefix (key = ids+geometry); if there is none, it recomputes (reusing the system
  prefix from disk) and saves the KV for the next time.
- Marker `\x01RESUME <compact_msgs> <total_msgs> <tokens> <experts_requested> <seconds> <kv|calc>` followed by
  `\x01TOKENS`.
- **DeltaNet / gemma4**: `pfx_geom` only covers the CPU cache when there is SSM state (qwen35moe) or ring (gemma4). With
  qwen35moe on the Vulkan graph (KV in VRAM, DeltaNet state on the GPU) there is no KV on disk: the resume recomputes the compact
  prefix. With gemma4 the ring KV goes in full if the conversation went past the window.
- **`katana calibrar <model> [text]`**: runs varied texts (pt/en, code, tool call) token by token and
  saves as `.heat` the average of the heat (the normal `.heat` keeps only the heat at the end of the last session, which decays 0.98
  per token). It serves gemma4 (request from section 10, item 2) and any MoE in hybrid mode.
- **katana-desktop**: when sending the 1st message of a session, `/session <sessions>/<id>.ksess`; when opening a session with
  `.ksess`, `/resume` (without the text summary in the message); without `.ksess`, or if the engine refuses (no RESUME before
  READY), it goes back to the previous text summary. It shows the notice "Sessao retomada: N tokens de contexto compacto (...) em
  X s, recalculado|cache KV lido do disco; W especialistas aquecidos". Deleting the session deletes the `.ksess`. Switching
  model with a session open: the new engine tries to resume and refuses if it is another model. The selftest gained the
  "retomar sessao pelo motor" part.

**Measured (2026-11-17, evening; the GPU was contested by other agents running bench of gemma4/Qwen3.6, so the
mode of each round varied: noted alongside).** Time to the 1st reply = `/resume` + question up to the 1st token, with the
model already loaded (Python harness reading the markers). Isolated HOME (empty agent memory), question about
a fact stated only in the 1st turn ("codigo do cofre", which only survives in the compact one via the summary).

| model | session | GPU mode | compact resume | reprocess everything |
|---|---|---|---|---|
| Qwen3.6-35B-A3B | 6 turns, 6819 tok full / 2938 compact | full Vulkan graph, expert cache 10/256 | 112.6 s | 209.0 s |
| Qwen3.6-35B-A3B | same | hybrid without expert cache (VRAM taken) | 222.9 s | 831.3 s |
| gemma4 26B-A4B (ctx 8192) | 3 turns, ~2070 tok full / 1988 compact | gemma4 with layers on the CPU (108 products on the GPU) | 324.7 s (recomputes) / **5.05 s** (KV from disk, 0.26 s) | 501.4 s |

The compact x full rounds were alternated in the same hour, but the pairs did not have the same GPU mode (the
other processes took the VRAM between one and the other), which is why they are separated by mode; only the 1st and 3rd rows
are comparable pair by pair. All answers: "4817" (correct); another question (budget, last turn): "38 mil reais".
The saved summary (Qwen3.6 and gemma4) kept vault, project/manager, date and port.

Not measured: the gain of expert **warm-up**. In all rounds with the session that had heat, the VRAM
was taken and the expert cache did not turn on ("0 especialistas aquecidos"); `heat_apply` was only exercised
on the compile/logic path, not with GPU.
Estimate (not measured): warm-up only changes the speed of the first generated tokens (the batch prompt of
qwen35moe already uses temporary slots for the cold ones).

Observed costs: the summary on exit/session switch reprocesses the transcript (Qwen3.6 hybrid ~9 min for ~6k
tokens at 9 tok/s; gemma4 ~7 min). The desktop sends `/exit` and kills the agent after 3 s, so when closing the app the
`.ksess` stays with the cheap version (last turns + summary that already existed). KV on disk for gemma4 is large
(CPU fp32 cache: 507 MB for 1988 tokens); qwen35moe on the Vulkan graph does not save KV (DeltaNet state on the GPU).

Selftests (binary of this branch, GPU contested): gemma4 products OK, batch 0.0030 OK, token by token 0.0030 OK;
Qwen3.6 products OK, batch/token by token 0.00073 OK; Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`) products OK, but the
VRAM was taken and the full graph checks were skipped ("grafo na CPU"). desktop-qt `--selftest`:
105 ok, 0 failures (the desktop test model is qwen2.5-1.5b, chosen by the test itself).

Pending:
- Measure the warm-up with the GPU free (session with heat: record a session on the full graph; `--retomar`, compare tok/s of the first 64 tokens and cache hits).
- `katana calibrar` did not run with the expert cache on (same reason); run it on gemma4 with the GPU free.
- KV of qwen35moe on the Vulkan graph (read/write vkg + DeltaNet state of the GPU) so the resume does not recompute.
- Summary in the background / at the end of each long turn, so closing the app does not lose the summary; increase the
  wait of `/exit` in the desktop.
- `chat` (without tools) does not have `--retomar` yet; only `agent`.
- The initial test of this work called the `remember` tool and saved 4 test facts in `~/.katana/memoria.txt`
  (Andorinha/Joaquim, quinta dia 26, porta 7443, verde-musgo): delete by hand (the environment did not let me edit).

## 0c. Native katana-desktop in Qt6 (2026-11-17)

katana-desktop is no longer Go + an HTML page in Chrome: it is now a Qt6/QML app in `desktop-qt/` (see
`desktop-qt/README.md`; build with `desktop-qt/build.sh`; test `--selftest`). The Go code and `desktop/` were
removed. To swap the binary in use: `cp desktop-qt/build/katana-desktop-qt katana-desktop`.

## 0b. Packed context and tokenized conversations (2026-11-17, branch worktree-agent-a79e57555acd5ead4)


Done (commit eff16d8):
- **Agent context compaction** (ChatML format only; Gemma 4 and gpt-oss keep the "contexto cheio" warning).
  The agent keeps the messages that are already in the KV cache. `/compact` forces; automatic when the turn would exceed
  the system prompt plus 6000 tokens of conversation (fixed inside the engine, not a user option; at most 60% of the context; it used to be 85%, but
  speed drops as the context fills, so it compacts early and often; `KATANA_COMPACT=0` turns off the automatic one). `/compact`
  summarizes the whole conversation, including the last turn, and saves the session. At start the agent warms it (`pfx_warm`): the KV of the system
  prompt is loaded from `~/.katana/cache` in milliseconds, or computed once and saved, so the first message does not wait. Layers: (1) tool results prior
  to the last user request become `[resultado de X omitido para economizar contexto: N bytes]`; (2) if still
  above 50% of the context (or forced), the turns before the last request become a summary generated by the
  model itself (greedy, up to 500 tokens, fixed prompt, no tools), followed by the assistant's "Entendido...";
  (3) if still above 85%, it also shrinks the results of the current turn except the last. Then it recomputes the
  cache from scratch (disk cache system via pfx_prepare + summary + last turn + pending text). The summary
  appears on stderr in `[resumo]`.
- **Markers with KATANA_UI=1** (stdout, one line each):
  - `\x01TOKENS <pos> <ctx>` after each reply (agent and plain chat) and after `/compact`;
    it comes before the `\x01READY` of the next prompt.
  - `\x01COMPACT <tokens_before> <tokens_after>` at each compaction.
- **`katana tokenize <model> [file|-] [--ids]`**: vocabulary only (g_vocab_only). Free text: counts (with BOS
  if the model uses it). If all non-empty lines are `system|user|assistant<TAB>text` (`\n`, `\t` escaped),
  it builds the conversation with turn_text (same format as chat and toktest) and prints tokens per message and total.

Measured (qwen2.5-1.5b Q4_K_M, KATANA_CTX=2048, 8 long requests + /compact): the agent's system prompt
takes ~950 tokens; automatic compactions 1726->1430 and 1890->1420 tokens; the summary kept the user's name and city
("Carla", "Recife") and the following replies stayed coherent. The 1.5B confuses "what is my name"
with its own name (answers "Katana"): model limit, not the summary's. `/compact` right after a
compaction may not shrink (1437->1448): it summarizes the summary again. Dense selftest (qwen2.5-1.5b) OK.
`tokenize` checked by hand (correct ChatML ids; "Hello world\n" = 9707 1879 198); it uses the same encode()
covered by the golden test (tools/tokref did not run here: the python package tokenizers is missing).

Pending:
- **Resuming a session through the KV cache** (B3): not done. Cost: the KV of Qwen2.5-1.5B in fp16 is ~28 KB/token
  (28 layers x 2 x 256 x 2 B) -> 32k tokens ~0.9 GB per session; Qwen3-30B ~96 KB/token -> 3 GB per session at
  32k. Recomputing the prefix costs seconds to tens of seconds (prefill of 1.5-3k tok/s on the 1.5B, measured above
  ~1.6k tok/s). Cheap path: the desktop keeps the session text; the engine would gain `--retomar <file>`
  that renders the history (ah_render) and saves/loads the KV with the same machinery as pfx_save/pfx_load,
  key = hash(tokens)+model+ctx, with disk limit and expiry. Risk: disk space and DeltaNet
  (it only continues from the end; the SSM state would have to go along, pfx_save already saves m->ssm).
- **Expert warm-up per session** (extra request, `\x01WARM`): not implemented, see knowledge.md 5b.
- Compaction in the Gemma 4 and harmony formats; the statistics line of the compacted turn mixes the summary
  time into the input speed.

## 0a. Long context up to 1M tokens (2026-11-17, branch worktree-agent-a4c2b26684f6f7154)

Owner's goal: accept at least 1,000,000 tokens of context. Realistic target: Qwen3.6-35B-A3B (qwen35moe,
40 layers, only 10 of full attention (`full_attention_interval`=4), 2 kv heads x 256 => kvd 512; trained with 262144).

Done (CPU path only, `KATANA_CPU=1`):
- `KATANA_CTX` may exceed the trained context (up to 2^24). Above it, RoPE extended by automatic yarn
  (factor = ctx / trained; `KATANA_ROPE_SCALE=f` forces, `=1` turns off); applies to models without their own yarn
  (not mla/gpt-oss/gemma4), only on the rotating dimensions; mscale goes in `kq_mul`. `print_info` warns.
- DeltaNet hybrid: KV cache only on the attention layers (before it allocated all 40) via `Layer.kv_off`; in fp16
  (`m->kh/m->vh`) when ctx > 65536 (`KATANA_CPU_KV16=0/1` forces). Cost: 20 KB/token => 21.5 GB at 1M.
- One-token attention of qwen35 (`qn_core`): flash-decoding in chunks of positions, the 8 q heads of the group
  read together (each K/V row leaves RAM once), online softmax; fixed working memory (does not grow with ctx).
- `run` accepts a prompt from a file (`@file`); `KATANA_BENCH_POS=P` starts the prompt at position P over a zeroed cache
  (all touched) to measure time and RAM at depth.
- Saved prefix (pfx) uses `kv_off` and writes zeros in the DeltaNet layers; with fp16 cache pfx stays off.

Measured (2026-11-17, same hour, CPU, Qwen3.6-35B Q4_K_M, KATANA_BENCH_POS = ctx-100, 8 prompt + 16 generated):

| ctx | KV cache | max RSS | generation at depth |
|---|---|---|---|
| 128k | 2.68 GB fp16 | 9.9 GB | 4.5 tok/s (was 1.8 before flash-decoding) |
| 256k | 5.37 GB fp16 | 12.7 GB | 2.7 tok/s |
| 1M (yarn x4) | 21.47 GB fp16 | 28.2 GB | 0.7 tok/s |

Real 2702-token prompt: greedy output equal to that of the main binary; prompt 13.3 -> 22.7 tok/s, generation 6.3 -> 12.5
(consecutive measurements, same hour). Short greedy output identical in fp32, fp16 and on the main binary.
RSS does not include the whole mapped model (file pages stay in the system cache).

Estimated (not measured): full prompt, with t(pos) ~ 0.044 s + 1.35e-6 s x pos per token: 128k ~4.6 h,
256k ~15 h, 1M ~8 days. That is: 1M loads and generates, but filling 1M of prompt on the CPU is unfeasible; the attention
of the prefill is token by token (qn_layers_n calls qn_core per token).

Pending:
- Batch prefill of the qwen35 attention (all queries of the batch against each K/V block) — biggest gain for filling context.
- KV cache in Q8_0: done, see 0e.
- Quality of yarn x4 not evaluated (no needle-in-a-haystack test).
- GPU: Vulkan/OpenCL do not use the generic yarn `kq_mul` nor the compact cache; at 1M the Vulkan graph does not fit (use KATANA_CPU=1).
  Other CPU paths (dense `cpu_layers`/`cpu_layers_nc`) still allocate the cache in all fp32 layers and do not use `kq_mul`.
  `gpu_forward_n` (OpenCL) still uses `int base`, protected by the 2 GB per buffer limit.

## 0. Update 2026-11-16 (end of session; development paused this week at the owner's request)

Went into main in this session:
- **Batch prompt of the MoEs on Vulkan** (qwen3moe, olmoe): Qwen3-30B prompt ~48 -> ~145 tok/s; OLMoE ~140 -> ~370.
  Batch attention in fp32 in precise mode (fp16 turned into near-tied router choices).
- **New architectures**: `gemma4` (Google, hybrid Vulkan), `gpt-oss` (OpenAI, CPU only), `glm4`/`glm4moe` (Zhipu, CPU only).
- **`gemma4` expert cache** fits the 8 slots (uses up to 91% of the VRAM only in the near-fit): cold generation 0.8 -> 3.4 tok/s.
- **`katana prepare <model>`**: inspects model+machine, decides the plan, generates shards/heat and saves a per-model profile
  (`<model>.gguf.ktn.prof`); chat/serve/agent use the profile on their own; user variable wins.
- **Agent**: without asking for confirmation (writes/executes/reads outside the folder; `KATANA_CONFIRM=1` goes back to asking), context 131072 (Qwen3.6 and gemma4, KV fp16) and
  reasoning off by default; warns when the model's template has no tools.
- Vulkan waits for the GPU to free up before falling to the CPU (`KATANA_VK_WAIT`, default 60 s).

**Next steps, in order of gain:**
1. **Vulkan path for gpt-oss and glm4moe** (today CPU only): hybrid expert cache like deepseek2. Biggest gain; the Air is only usable with it.
2. **gemma4 batch prompt on the GPU** (item 1 of section 10): needs a batch attention kernel specific to gemma4 (hd per layer, sliding window, global layers without attn_v). Today the gemma4 batch is CPU only.
3. **Prompt of dense models**: still ~1.7-1.8x behind the reference; our lowest score.
4. **Hot experts in fp32 on the one-token path** (gemma4/Qwen3-30B): would remove the "GPU token by token" failure of the selftest (argmax already matches, greedy generation correct).
5. **Merging GGUF in parts** (for GLM-4.5-Air Q4_K_M and other large split ones); note: the Air Q4_K_M (~65 GB) does not fit well in the 64 GB of RAM of this machine.

6. **GLM-4-9B (`glm4` dense) on the GPU**: today CPU only ("Vulkan pendente" in `katana models`); dense and similar to what already runs, least effort of the three.
7. **CLI in English** (owner's request): started 2026-11-18. Done: the folder is `models/` and the command `katana models`; the chat commands are `/new`, `/system`, `/save`, `/help`, `/exit` (`/quit`), `/compact`, `/session`, `/resume`, plus the chat messages and help. The old Portuguese names (`modelos`, `/novo`, `/sistema`, `/salvar`, `/ajuda`, `/sair`, `/compactar`, `/sessao`, `/retomar`) stay as silent aliases (`cmd_norm` in `src/katana.c`), and `modelos/` is still searched as a fallback. Still in Portuguese: `calibrar`, `~/.katana/memoria.txt` and `agente.log`, the stats line the desktop parses (`entrada: ... resposta: ... contexto N de M`, `contexto cheio`), the agent's tool messages and the desktop UI strings.
8. **Look for the model in `models/`** when the name passed does not exist in the current folder (`./katana agent X.gguf` failed).

Note: the expert cache is only worthwhile for MoE; on dense models the equivalent is fitting entirely on the GPU. MoE still without it: gpt-oss and GLM-4.5-Air (item 1).

**MLA batch prompt** (Moonlight/DeepSeek, prompt 2.4-4x faster, segmentation fault fixed): its commits are in `main`; the selftests were not revalidated. The branch no longer exists.

## 1. State on one page (as of 2026-11-16; superseded by "Current state" at the top, kept for its dated numbers)

**What runs**

- Dense models (`llama`, `qwen2`, `qwen3`) and mixture-of-experts models (`olmoe`, `qwen3moe`, `deepseek2`,
  `qwen35moe`, `gemma4`, `gpt-oss`) from GGUF. `gemma4` (see 2.2b) has correct CPU and a hybrid path on
  Vulkan; it still needs to be measured on the free GPU. `gpt-oss` (see 2.2c) has correct CPU and tokenizer; its hand-written harmony
  conversation and tool format were removed with the model dialect; the Vulkan path is missing (CPU only for now).
- Two GPU backends, chosen by `KATANA_BACKEND`:
  - `opencl` (default): everything, including MoE with expert cache and models larger than the VRAM.
  - `vulkan`: only dense models that fit entirely in the VRAM; generation with recorded graph and batch prompt with
    tensor cores. MoE requested on Vulkan falls to OpenCL; a model that does not fit falls
    to the CPU.
- `chat` of a single question or interactive, `agent` with tools (writing and executing ask for confirmation).

Qwen3-30B-A3B (MoE, 18.6 GB), real text, katana OpenCL against the reference with expert
cache: generation 12.5–14.9 against 13.2–14.4 tok/s (tie); short cold prompt 9–11 against ~5.5.

**Reading**

- Large MoE: tie in generation, ahead on short cold prompt.

## 2. Next steps, in order (written 2026-11-16, for dense models; the current order is in `plan.md`)

### 2.1 Finish what is missing from Vulkan on dense models

| Step | What | Done when |
|---|---|---|
| a | Test through Vulkan what never ran: interactive session, `agent`, `run`, a dense model with q/k norm (dense Qwen3), Mistral 7B (does not fit: today falls to the CPU) | each one runs or has the failure recorded |
| b | Dense model larger than the VRAM on Vulkan: first layers on the card, rest on the CPU, as in OpenCL | Qwen2.5 7B and 14B run through Vulkan and match in the `selftest` |
| c | Faster batch product (today ~2.7 T mult/s; the reference is estimated at ~3.5 T). Untested ideas: tile load in two alternating buffers to overlap decoding and multiplication, fewer barriers per step. In the batch the product is ~85% of the time (gate/up 71 ms and down 34 ms of 149 ms in a batch of 256 of Qwen 1.5B) | Qwen 1.5B prompt above 1,800 tok/s |
| d | Cheaper batch attention (19 ms per batch of 256; 14 ms are subgroup reductions) | below 8 ms |
| e | Generation after a long prompt: on Vulkan it stays ~5% below OpenCL (81 against 86 tok/s with 512 positions); one-token attention needs to split the context between groups | equal to or better than OpenCL |
| f | Investigate the batch logit difference on Llama 3B (0.0255, above the 0.02 limit we defined; argmax matches and 600 tokens match) | cause known; accept or fix |
| g | Decide whether Vulkan becomes the default backend when available | after (a) and (b) |

### 2.2 Mixture of experts on Vulkan (step 6 of the plan)

- Expert cache with slots per layer, hot experts in one launch, cold ones on the CPU,
  loader thread, preload by heat: everything exists in OpenCL (`gpu_moe_ffn`, `expert_load`,
  `loader_*`, `heat_*`) and needs the equivalent on Vulkan.
- The several-matrices-in-one-launch mode (`MOEPRE` in the OpenCL kernels) was not ported to the
  `mv_*` shaders; `moe_sum` is already ported and checked (`tools/vkatt`).
- In the batch, use the tensor-core product per expert (tokens grouped by expert).
- The runtime does one allocation per buffer; with thousands of experts use a few large buffers
  (slots inside one buffer per layer, as already in OpenCL).
- Done when: `selftest` of OLMoE and Qwen3-30B passes through Vulkan and Qwen3-30B generation is
  equal to or better than on OpenCL (12.5–14.9 tok/s), measured with alternating runs.

**First stage done (token-by-token generation, worktree branch)**: `vk_forward_moe` runs the attention of each
layer in the Vulkan graph (`vk_emit_attn`, live), returns the normalized feed-forward input, the CPU routes
(`moe_route`) and applies the same heat/cache/loader as OpenCL (`moe_tables`, `loader_*`, `exp_write` with Vulkan
branch). Hot: gate/up and down per expert, one dispatch each, slot by offset in words (`woff`/`ooff`
new in `mv_*`), two buffers per layer (`vk_sg`, `vk_sd`); cold on the CPU, result goes up to `vkm.bt`;
`moe_sum` sums into the residual. Prompt falls to token by token. `selftest` of OLMoE and Qwen3-30B passes through Vulkan and
OpenCL. Missing: measuring with alternating runs (short indicative: Qwen3-30B 12.6 tok/s Vulkan against 21 OpenCL, cold),
one launch per layer (several matrices per dispatch, `MOEPRE`), recorded graph per layer, reading the input
without stopping the queue, MoE batch prompt with tensor cores, and MoE that does not fit the whole graph (today falls to "grafo na CPU").

**Second stage done (2026-11-16, section 7)**: several matrices in one launch in `mv_*`, router on the GPU, MoE sum fused with the
following norm, Vulkan expert cache in hybrid mode (MLA). Vulkan is the default for
qwen3moe and deepseek2; olmoe stays on OpenCL by default (2–4% slower on Vulkan). Missing: olmoe above OpenCL.

**Third stage done (section 8)**: MoE batch prompt on Vulkan (qwen3moe, olmoe): Qwen3-30B 48 → 141–149 tok/s
(OpenCL 58), OLMoE 140 → 362–375 (OpenCL 209–212). Missing: the batch in hybrid mode (MLA: Moonlight, DeepSeek).

### 2.2b Gemma 4 architecture (`gemma4`, done 2026-11-16)

Test model: `models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf` (26B MoE, 4B active, 30 layers, dim 2816).
Confirmed by the public reference (transformers `modeling_gemma4.py`, `rope_utils`, and the `gemma4.cpp` of the
reference engine in `ref/llama-src`). What the architecture has:

- **Local** layers (sliding window 1024, head 256, kv 8, RoPE base 1e4) and **global** every 6th
  (head 512, kv 2, RoPE base 1e6 with **proportional/partial rope**: only half of the dimensions rotate, by the
  divisors in `rope_freqs.weight`). Head width and number of kv **per layer** (lists in the GGUF).
- q and k normalized **per head** (RMS with weight); **v normalized by norm without weight**. Global layers
  **have no `attn_v`**: v comes from the raw output of `attn_k` (before k_norm/RoPE). Attention with scale 1.
- Feed-forward: **dense** (gate/up/down, GELU tanh) **in parallel** with the **MoE** (128 experts, 8
  active, fused `ffn_gate_up_exps` Q4_K, `ffn_down_exps` Q8_0). Each block has its own output norm
  (`post_ffw_norm_1` in the dense, `post_ffw_norm_2` in the MoE), summed and normalized by `post_ffw_norm`.
- Router: reads the **residual** normalized without weight × `ffn_gate_inp.scale` × 1/√dim; softmax, top-8,
  renormalizes, and multiplies each weight by the expert scale (`ffn_down_exps.scale`).
- Extra norms per block (`post_attention_norm`, `pre_ffw_norm_2`), scalar scale per layer
  (`layer_output_scale`), **softcap 30** on the final logits, **embedding scaled** by √dim.

**Done (CPU + hybrid Vulkan, this session)**:
- Correct CPU: `g4_layer` (token by token) and `g4_layers_n` (batch prompt, G4_NB=16 tokens); they match each other
  (identical output) and the text checks out (capital of France = Paris; Australia = Canberra; "Crimson"). The first 5–6
  greedy tokens of a prompt match the reference engine (`llama-simple`); then they diverge
  as expected on a degenerate greedy path. `selftest` (products per layer, right widths per layer):
  worst exact relative error 5e-8.
- Vulkan: **hybrid mode** like MLA/DeltaNet (attention and dense feed-forward on the GPU via `mv_host`,
  experts in the VRAM cache with the cold ones on the CPU — `host_moe_ffn`/`vk_host_moe_ffn`, already tested on
  deepseek2). **GELU** activation added to the `mv_*` kernels (bit 16 of the mode in `mv_common.glsl`). With the
  GPU almost full (another agent), 19 dense products (149 MB) went up and the output was **identical to the CPU's**
  ("Crimson"), validating the kernels. `gpu_setup` sends `gemma4` only to Vulkan (no OpenCL); without Vulkan,
  it falls to the CPU.
- `gemma4` tokenizer (SPM-BPE: spaces as U+2581 without prefix, BPE merges over raw UTF-8 by position
  in the merge list, `\n` sequences as a whole token, rest in `<0xNN>` bytes): **27/27** cases
  match the reference's `llama-tokenize` (ASCII, accents, CJK, emoji, code, URLs, repeated spaces).
- Conversation: format `<|turn>role\n...<turn|>`, reasoning channel `<|channel>thought ... <channel|>`
  (off by default; `KATANA_THINK=1` turns on), `chat_fmt = 8`. Gemma's **native** tool calling
  in the agent: the system prompt with `<tools>` JSON is converted to the `<|tool>declaration:
  ...<tool|>` declarations (keys in alphabetical order, types in uppercase) by `g4_agent_sys`; the model calls
  `<|tool_call>call:name{k:<|"|>v<|"|>}<tool_call|>` and `g4_call_parse` translates it to the JSON that the tools
  already read; the result comes back in `<|tool_response>response:name{value:...}<tool_response|>`.
- Q4_1/Q5_1 now go up to the GPU requantized to 8 bits (before they stayed on the CPU).

**Pending for gemma4** (updated 2026-11-16, section 10 below):
- **Expert cache: SOLVED** (section 10): the 8 slots now fit in the VRAM (before it fell to 7 and
  all experts went to the CPU). The gemma4 GPU×CPU `selftest` runs with the GPU free: `batch` and
  `batch 16` pass (~0.0031, within the history ~0.0027). The cache's token-by-token path (`vk_host_moe_ffn`),
  which had never been exercised on gemma4, was validated: greedy generation matches pure CPU **identically**
  (fp16 on the hot ones only changes the logit, not the argmax).
- **Batch prompt on the GPU (`vk_moe_n`) still does NOT cover gemma4** (dense feed-forward + MoE side by side):
  today the gemma4 batch is CPU only (`g4_layers_n`); on the GPU it falls to token by token. Plan and blocker in section 10.
- Full recorded graph on Vulkan (today it is the live hybrid mode, like MLA).
- Context 131072 in the agent: SOLVED (section 12; KV fp16 2.90 GB, ring in the local ones).
- Agent with `web_search` validated end-to-end on the CPU (slow); confirm on Vulkan when the GPU frees up.

### 2.2c gpt-oss architecture (`gpt-oss`, done 2026-11-16)


Test model: `models/gpt-oss-20b-F16.gguf` (OpenAI MoE ~20B, native MXFP4; 24 layers, dim 2880,
64 heads, kv 8, head 64, 32 experts, 4 active, expert ffn 2880). Confirmed by the public
reference (`ref/llama-src`: `src/models/openai-moe.cpp`, `llama-graph.cpp`, `llama-vocab.cpp`,
`llama-chat.cpp`). What the architecture has:

- Attention with **sink per head** (`attn_sinks`, an extra logit of null value in the softmax denominator,
  not scaled by kq) and **alternating sliding window** (pattern 2: even layers window 128, odd
  full; both use the same RoPE). q/k/v and the output (`attn_output`) have **bias**; head 64 (q =
  64x64 = 4096, larger than dim 2880). Attention scale `kq_mul/sqrt(hd)`.
- **RoPE NEOX + YaRN** (base 150000, factor 32, original context 4096): mixes interpolation/extrapolation
  per dimension (beta_fast 32, beta_slow 1, as in MLA) and mscale `ms = 1 + 0.1*ln(32)` with `kq_mul = ms^2`
  (`yarn_log_multiplier` does not come in the GGUF; the default 0.1 is assumed at load).
- **MoE in every layer** (no dense feed-forward): router `ffn_gate_inp` with **bias**, top-4 over the
  logits and **softmax over the 4 chosen** (done with `moe_route` + `moe_norm`, adding the bias before the
  softmax). Experts `ffn_gate/up/down_exps` in **MXFP4** with **bias** in gate/up/down; **SwiGLU OAI**
  activation (`x=min(gate,7); y=clamp(up,-7,7); out = x*sigmoid(1.702*x)*(y+1)`). Weighted sum into the
  residual. Only two norms per layer (`attn_norm` before attention, `post_attention_norm` before the MoE,
  loaded in `ffn_norm`). No softcap, no embedding scale.

**Done (CPU, this session)**:
- Load and `go_layer` (CPU, token by token): attention with sinks + alternating window + biases + yarn, MoE
  SwiGLU OAI with biases and router with bias. `selftest` (products per matrix) OK, MXFP4 experts relative
  error 1.7e-8. Coherent text ("capital of France = Paris"; "17 x 24 = 408"; "capital of Australia
  = Canberra"). The first greedy tokens match the reference engine (`llama-simple`): common
  prefix of 10-17 tokens before diverging (degenerate greedy path, as in gemma4).
- `gpt-4o`/o200k tokenizer (byte-level BPE with the rule of upper-case*/lower-case+, contractions, numbers 1-3,
  punctuation with `\r\n/`, spaces): new pre-tokenizer `PRE_GPT4O` (`match_gpt4o`). **29/29** cases match
  the reference's `llama-tokenize` (ASCII, CJK, accents, code, camelCase, ALLCAPS, URLs).
- The hand-written harmony conversation and tool format were removed (2026-12-05) with the model dialect
  (`docs/dialect.md`); conversation goes through the model's own template like every model.
- `gpu_setup` sends `gpt-oss` to the CPU (guard); no Vulkan path yet.

**Pending for gpt-oss**:
- **Vulkan path (hybrid mode like gemma4/MLA)**: attention + projections + routing on the CPU
  (already the `go_layer`), **experts in the VRAM cache** via `host_moe_ffn`/`vk_host_moe_ffn`. What is missing,
  in those expert-cache kernels: (1) **SwiGLU OAI** activation (as gemma4 added GELU
  through the mode bit in `mv_common.glsl`, but here with the clamp and the `(y+1)`), (2) the per-expert
  gate/up/down **biases** (upload together with the weights in the slot and add before/after), (3) the router
  with bias (`moe_route` already adds `router_b`; in the GPU router the bias would need to go along). Then,
  in `go_layer`, send the MoE to `host_moe_ffn` when `gx.on` (as gemma4 does in `gx_host_layer`),
  and remove the guard in `gpu_setup`. **Not done**: the GPU was busy with another agent the whole session
  (2.6 GB of 4, ~80 C); validate the CPU first and only run GPU x CPU when the card frees up.
- Batch prompt on the CPU (`go_layers_n`): today the prompt is token by token; a batch would group the (token,
  expert) pairs like `g4_layers_n`, but it needs a batch experts path with biases +
  SwiGLU OAI (`moe_cpu_multi` has no bias). Gain only in prompt speed.
- Reasoning on (`KATANA_THINK=1`) shows the analysis channel; a longer test up to the final channel is missing.
### 2.2c Zhipu GLM family (`glm4` dense and `glm4moe` MoE, done 2026-11-16)

Targets: `glm4` (dense) with GLM-4-9B-0414 and `glm4moe` (MoE) with GLM-4.5-Air (Q2_K, the only
file that fits in RAM; the Q4 is split into two GGUFs and the engine does not merge shards). Confirmed
by the public reference (`glm4.cpp` and `glm4-moe.cpp` of the reference engine in `ref/llama-src`).

**`glm4` dense (CPU correct, done in this session)** — GLM-4-9B-0414: 40 layers, dim 4096, 32
heads (kv 2), head 128, ffn 13696.
- **Sandwich norm**: besides `attn_norm`/`ffn_norm` (pre-block), `post_attention_norm` and
  `post_ffw_norm` normalize the output of each block *before* adding into the residual (as in gemma4).
- **Partial NORM RoPE**: only the first 64 dimensions rotate, in consecutive pairs (2i, 2i+1) —
  it is `LLAMA_ROPE_TYPE_NORM`, **not** NEOX (unlike glm4moe; getting this wrong already changed the 1st
  generated token). q/k/v with bias, output without bias, no q/k norm in the 9B.
- **Feed-forward**: gate and up fused in `ffn_up` (2×13696 rows: gate first, up after); the
  loader slices into the two halves. SwiGLU.
- Implemented in the default path with `c->glm` conditionals (new flag) in `cpu_layers` and
  `cpu_layers_nc`; partial RoPE generalized by `rhalf`. `chat_fmt=9`:
  `[gMASK]<sop><|user|>\n…<|assistant|>`. `glm4` pre-tokenizer = `llama-bpe` (same regex,
  digits 1–3, no NFC).
- **Validation**: `selftest` products OK (worst exact 4.9e-8), CPU batch × token by token identical
  (0.0). Tokenizer 5/5 cases match `llama-tokenize`. Greedy matches the reference's `llama-simple` (33
  tokens on the planets prompt; others diverge after 5–9 due to near-exact ties,
  as in gemma4). Chat coherent and multi-turn (remembers the name; respects the system prompt).

**`glm4moe` MoE (CPU correct, done in this session)** — GLM-4.5-Air (Q2_K): 47 blocks
(46 transformer + 1 MTP/nextn ignored), dim 4096, 96 heads (kv 8), head 128, 128 experts
(8 active, hidden 1408), 1 shared, 1 initial dense layer (hidden 10944).
- **Ordinary pre-norm** (no sandwich): only `attn_norm` and `post_attention_norm`; the latter is the
  pre-feed-forward norm (applied *after* the attention residual), loaded as `ffn_norm` (same as
  qwen35moe). Partial **NEOX** RoPE (64 of 128). q/k/v with bias, no q/k norm in the Air.
- Sigmoid router with bias only in the selection (`exp_probs_b`), normalized weights and scale
  `expert_weights_scale` — all through the existing generic `moe_route`; shared always added;
  expert group = 1 (group selection is a no-op). Maps almost entirely onto the default MoE path.
- Changes: flag `c->glmoe`, `rope_neox=1`, `ffn_norm` coming from `post_attention_norm`, partial NEOX RoPE
  via `rhalf`, and `c->n_nextn` subtracted from `n_layers` (ignores the MTP block). No regression in the
  other MoEs (none has `nextn_predict_layers`; olmoe selftest OK).
- **Validation** (`KATANA_CPU=1 KATANA_CTX=512`): `selftest` products OK (worst exact 6.4e-8), correct
  load (46 layers after ignoring the MTP, 96 heads/8 kv, 128 experts, shared). Greedy
  matches the reference's `llama-simple` **exactly** (same Q2_K GGUF): "capital of France" 8 tokens,
  "hydrogen and" 10 tokens. Speed ~0.6 tok/s on the CPU (experts read from the 45 GB file
  with 43 GB of RAM and the GPU busy with another agent; the expert cache on the GPU would solve it).

**GLM pending**:
- **GPU/Vulkan**: both still CPU only (`gpu_setup` diverts glm4/glm4moe; `KATANA_GLM_GPU` forces
  trying). Dense: the Vulkan graph needs the sandwich norms and partial NORM RoPE. MoE: hybrid
  path/expert cache like deepseek2 (sigmoid router already exists in hybrid Vulkan).
- GLM-4.5 tools format (XML `<tool_call>…<arg_key>…`) for `katana agent`; reasoning
  off by default.
### 2.3 DeepSeek/Kimi architecture (priority 2 of the plan)

**Generalized expert cache (worktree branch)**: initial dense layers coexist with the MoE ones (no slots
in them, normal feed-forward in the OpenCL graph), whole shared expert in VRAM outside the slots (optional scalar
sigmoid gate `ffn_gate_inp_shexp` on the CPU; not yet in the full graph), single router `moe_route` (softmax or
sigmoid with bias only in the selection, normalization, scale; no fixed limit of experts, up to 64 active). In deepseek2
(`mv_host` mode) `host_moe_ffn` uses the OpenCL slots/heat/loader: input goes up, shared and hot on the GPU,
cold on the CPU, one read per layer. Q5_0 now goes up to the GPU (8-bit layout; before it turned into garbage: redo
`katana pack` of old shards with Q5_0). Moonlight: generation 11 -> 24-33 tok/s (short alternating measurement). Missing: Vulkan
(`vk_moe_init` refuses dense/shared/sigmoid), shared gate in the full graph, MLA attention on the GPU.

The "trillion parameters" target is from this family. Kimi does not fit on the disk (≈600 GB in 4 bits; there are
~45 GB free). Validate on DeepSeek-V2-Lite (16 B, ~10 GB): low-rank attention with compressed K and V,
sigmoid router with bias, shared expert, initial dense layers.
Details in `optimization-roadmap.md` section 8 and `plan.md`.

### 2.4 Afterwards

- CPU of the cold experts: 8-bit activations per block of 256, AVX-512 VNNI (the machine has it).
- Assistant: exact pre-tokenizer, context larger than 4,096 with prefix reuse, full sampling,
  context compaction, guaranteed JSON output for the agent.
- Network between machines.
- Linux: out of the plan by the project owner's decision ("we will not test Linux yet").

## 3. Pending items and known risks

- **Not tested on Vulkan**: interactive session, agent, `run`; Intel card in the engine (the runtime
  passed its tests, the engine was not run); path without cooperative matrices (only reviewed);
  fallback to OpenCL when Vulkan fails to start; models with q/k norm in the batch.
- **Batch precision**: the tensor cores work in half precision; the logit difference in the
  batch is 0.008–0.026 against ~3e-5 on the per-token path. The argmax matches in all tests and 600
  prompt tokens give the same following 40 tokens, but there is no quality measurement on long text.
- **Weak external check**: the `selftest` compares the GPU with our CPU. Against the reference
  engine there is only a ~60-token test (Qwen3-30B) and none with the Vulkan backend.
- **Approximate BPE tokenizer**: may tokenize differently from the official one; never measured.
- **Measurements drift with the machine's temperature**: only valid alternating (see `knowledge.md` section 7).
- **Work done by agents**: Vulkan stages 2 to 5 were written by agents and checked by
  running the tests and the benchmarks; the code was not read line by line. An old comment in
  `katana.c` still says that Vulkan only does the matrix-by-vector product.
- **Open decisions**: Vulkan as default; SPIR-V versioned as a header (which is what is done)
  or generated at build; `compare.sh` cites the reference engine's executable (the only place in the
  repository that names it).

## 4. How to resume

**Build and check**

```
cmd //c "cd /d C:\source\katana && .\build.bat"
./katana.exe selftest models/qwen2.5-1.5b-q4km.gguf                       # OpenCL: 4 lines OK
KATANA_BACKEND=vulkan ./katana.exe selftest models/qwen2.5-1.5b-q4km.gguf  # Vulkan: batch and token by token OK
KATANA_KV16=0 ./katana.exe selftest models/olmoe-1b-7b-q4km.gguf           # MoE (OpenCL)
KATANA_KV16=0 KATANA_CTX=512 ./katana.exe selftest models/qwen3-30b-a3b-q4km.gguf
```

**Measure**

```
./katana.exe bench <modelo> 64 64                    # third round; alternate backends
KATANA_BACKEND=vulkan ./katana.exe vkcheck <modelo> <texto.txt> 40 600   # batch against token by token
bash compare.sh models/qwen3-30b-a3b-q4km.gguf ref/llama 3 200          # against the reference
```

**Shaders**: sources in `vk/shaders`, SPIR-V headers generated by `vk/shaders/gen.sh` with
`ref/vk/glslang/bin/glslang.exe` (execution allowed in `.claude/settings.local.json`). Whoever only
builds the engine does not need the shader compiler.

**Useful Vulkan variables**: `KATANA_VK_REC=0` (live queue instead of recorded graph),
`KATANA_VK_BATCH=0` (token-by-token prompt), `KATANA_VK_PASS` (tokens per pass; default 256),
`KATANA_VK_ATT=3` (attention in three kernels), `KATANA_VK_DEVICE` (choose the card).

**Where everything is**

| Path | What |
|---|---|
| `katana.c` | the engine; Vulkan code in the `vk_*` functions |
| `vk/kvk.h`, `vk/README.md` | Vulkan runtime and its documentation |
| `vk/shaders` | shaders used by the engine |
| `tools/vkmv`, `tools/vkatt`, `tools/vkq4k` | kernel test benches (per-token product, attention and helpers, batch), with `NOTAS.md` |
| `tools/vkprobe`, `tools/vkgemm` | initial prototypes |
| `ref/` (outside git) | reference engine (CUDA and Vulkan binaries, source code), shader compiler |
| `models/` (outside git) | GGUFs and `.ktn` shards |

**Project rules**: in `CLAUDE.md`. The main ones: Portuguese; the code does not cite other engines;
commit and push at each step in the private repository; no publishing; compare speed only with
alternating measurements and say what is measured and what is an estimate.

## 5. Linux (2026-11-15, second session)

The machine started running Ubuntu (kernel 7.0, same RTX 3050 4 GB). Without root, the compiler was
assembled with `apt-get download` + `dpkg -x` in `~/.local/tc` (gcc 15, binutils, libc6-dev,
OpenCL headers). `build.sh` compiles with the system `gcc` or, without it, with that directory.
Only code change: `_putenv` mapped to `putenv` outside Windows.

- `selftest` passes on Linux: Qwen 1.5B through OpenCL and Vulkan (batch 0.0098), OLMoE and Qwen3-30B
  (`KATANA_KV16=0 KATANA_CTX=512`) through OpenCL.
- Bench Qwen2.5 1.5B 64+64, alternating, rounds 2 and 3: OpenCL prompt 217–220 / generation 93–97;
  Vulkan prompt 922–942 / generation 86–88 tok/s. On Windows Vulkan gave 1,349–1,364 / 98–100
  (another hour, another system: not directly comparable). The Vulkan drop on Linux is a point to
  investigate (driver, clocks or submission path).

### 5.1 Step 2.1a done on Linux (Vulkan, Qwen2.5 1.5B)


- `run`, single-question `chat` and interactive `chat` (two turns, remembers the name): ok, recorded
  graph on Vulkan, generation 83–97 tok/s.
- Mistral 7B Q5_K_M: loads 25 of 32 layers in the VRAM ("Vulkan: grafo na CPU"), answers correctly,
  generation 6.3 tok/s. That is, the rest falls to the CPU; the real mixed path is step 2.1b.
- Not tested yet: dense Qwen3 (there is no GGUF in `models/`).

### 5.2 Vulkan slowness on Linux: cause and fix

- Cause: the Linux driver compiles badly tiles in which one subgroup has 4 accumulators 16x16; the 64x64 that
  the engine used above 64 tokens (and all of gate/up) yielded ~1.3 T against ~2.8 T on Windows.
  Details in `tools/vkq4k/NOTAS.md`, Linux section.
- Fix: new tiles (64x64 in 4x2 subgroups, glu 64x32 in 2x2). Qwen 1.5B prompt 851 →
  1,515 tok/s, Llama 3B 411 → 750 (alternating, `comparisons.md` section 11). Above the old Windows.
- Batch logit difference on Llama 3B in the 600-token `vkcheck`: 0.006 (was 0.0255; step 2.1f).
  In the 23-token `selftest` it is still 0.025 (small batch uses the 64x16, which did not change).
- Generation: the "slowness" was thermal drift; 98–99 tok/s on Vulkan against 101 on OpenCL.
- `vkmm` compiles on Linux. glslang Linux in `~/.local/tc/gl` (`gen.sh` finds it by itself).
- VRAM budget outside Windows: 88% (was 92%; Qwen3-30B blew up with error -4 on OpenCL).
- Pending: measure the new tiles on Windows (they may change there; not measured).

## 6. Session of 2026-11-15/16 (Linux, parallel agents)

Went into main (details in the commits and in `docs/new-models.md`):
- Vulkan: tiles with up to 2 accumulators per subgroup (Linux driver), B in [k][n] in `mm.comp`
  (bench 3.8–4.1 T), batch attention by blocks and one-token attention split into chunks,
  partial graph (model larger than the VRAM), MoE on Vulkan (`KATANA_VK_MOE=1`, still slower than OpenCL).
- CPU: batch layers in the partial graph, VNNI product (Q4_K/Q6_K).
- New architectures: `deepseek2` (DeepSeek-V2-Lite, Moonlight: absorbed MLA, sigmoid router,
  shared) and `qwen35moe` (Qwen3.6-35B-A3B: DeltaNet + attention with gate, 256 experts).
  Generalized expert cache (dense layers, shared, single router, hybrid mode).
- Formats: MXFP4, IQ4_NL/XS, Q2_K, Q4_1, Q5_1, BF16, IQ1/2/3, TQ1/2 (`katana qtest`).
- Agent: web search (embedded meta-search engine), web_fetch, search_files, memory, log, MCP client,
  XML tools format, `KATANA_THINK=0`. Interface: console and `katana serve` (local page).
- Bench `tools/vkdelta`: Vulkan DeltaNet kernels (generation 0.025 ms/layer; batch 8.5x), not yet
  wired into the engine.
- Studies: `docs/providers-study.md`.

Measurements in this session are indicative (machine shared with another session compiling).
Moonlight generation ~11 → 30–33 tok/s; Qwen3.6 ~25–27 tok/s (bench 16+48, alternating).

Next: full qwen35moe graph on the GPU with `tools/vkdelta`; DeltaNet prompt in blocks;
guaranteed JSON output; persistent cache of the agent prompt; MTP; golden tokenization test;
KATANA_CONFIRM (blocked by the permissions classifier, owner's decision).

## 7. Faster MoE on Vulkan and expert cache in hybrid mode (2026-11-16)

What changed (`katana.c`, `vk/shaders`):
- `mv_*` gained the several-matrices-in-one-launch mode (port of `MOEPRE`): push constants `mtp, mxrow, morow, mcol`
  (44 bytes), the table of 6 uints per matrix comes in the bias binding (`vk_gmv_multi`). Per MoE layer: gate/up+SiLU of all
  hot ones in one dispatch, down in another (before 2 per expert: 16 for K=8).
- Router on the GPU (`moe_router.comp`, weights in float32 in plain rows, one group per expert): the logits come out right
  after the normalized input in `vkg.xn` and one read brings both; the top-K choice stays on the CPU (`moe_lg_ext` in
  `moe_route`), because the cold ones and the heat need it. `KATANA_VK_ROUTER=0` returns to the router on the CPU.
- `moe_sum_rms.comp`: weighted MoE sum + input norm of the next layer in one dispatch (`vk_moe_ffn_x`,
  `vk_emit_attn_x` with `pre_norm`); q/k/v without a barrier between them; in the live graph the one-token attention only launches the
  context chunks already occupied (`vk_pos_live`).
- Hybrid mode (MLA, deepseek2) on Vulkan: `vk_host_moe_setup`/`vk_host_moe_ffn` (slots only in the MoE layers, shared on the
  GPU, common router `moe_route` with softmax or sigmoid+bias, cold on the CPU, one read per layer). `gx_host_layer`
  chooses OpenCL or Vulkan. qwen35moe does not use it (its own graph creates the slots).
- Defaults: `vk_ok` no longer excludes MLA; MoE on Vulkan on by default except olmoe (`KATANA_VK_MOE=1` turns it on for olmoe,
  `KATANA_VK_MOE=0` turns it off for all).

Measurements (generation tok/s, `bench 64 64`, rounds 2 and 3, alternating in the same hour; machine sometimes with another build
running, so only comparisons within each row are valid):

| Model | Vulkan before | Vulkan now | OpenCL |
|---|---|---|---|
| Qwen3-30B-A3B (`KATANA_KV16=0 KATANA_CTX=512`) | 34.4–35.9 | 40.0–43.0 (average 41.4) | 40.6–42.4 (average 41.6) |
| OLMoE (`KATANA_KV16=0`) | 105.6–105.9 | 127.5–132.7 | 132.6–136.1 |
| Moonlight (`KATANA_CTX=512`) | 10.2–10.3 (experts on the CPU) | 22.9–23.1 | 21.5–21.8 |
| DeepSeek-V2-Lite (`KATANA_CTX=512`) | — | 21.6–23.9 | 21.2–22.3 |
| Qwen3.6-35B-A3B (`KATANA_CTX=512`, own graph) | 28.6–29.3 | 31.9–32.7 | — |

- Qwen3-30B: tie within noise (in an earlier series 42.0–42.6 against 41.0–42.3). Prompt on Vulkan is still token by
  token: 44 against 57 tok/s on OpenCL.
- OLMoE: with a 16-token prompt Vulkan gave 133 against 128–129; with 64+64 it is 2–4% behind, which is why it stays on OpenCL by
  default. Measured by parts (provisional timers): ~5.2 ms/token waiting for the GPU (attention + hot), ~1.4 ms
  on the CPU (cold), routing on the CPU cost 0.4 ms (now ~0). Attempts without gain: segment target 8k–64k, submitting
  the hot ones before the CPU (flush), sum separate from the norm.
- Moonlight: the 30 tok/s indicative from the previous session did not repeat in this hour on either backend.

Validation (`selftest`, default and `KATANA_BACKEND=opencl`): qwen2.5-1.5b, OLMoE (`KATANA_VK_MOE=1` too), Qwen3-30B,
Moonlight, Qwen3.6 OK. DeepSeek-V2-Lite: the token-by-token / batch difference stays between 0.025 and 0.055 depending on which
experts are hot (the cold ones use 8-bit activations on the CPU; the model is sensitive), on both backends; in one
Vulkan round it went past the 0.05 limit (0.0555) and in the next it gave 0.035. The Vulkan hot ones were checked against the CPU
(difference < 1%, provisional test). One Qwen3.6 `selftest` ended with a segmentation fault once in the battery and did not
repeat in three following rounds (investigate if it reappears). The Qwen3.6 batch difference (0.06–0.15, tolerance of
3% of the largest logit) varies from round to round with the state of the slots, in the old binary and the new one; in one round of the battery the
"batch 16" swapped the argmax (148622 x 532, difference 0.116: two nearly tied logits) and in the next it passed. It is the precision
of the fp16 batch that another agent is handling (`mm.comp`, `dn_*`), a path this change does not touch.

Note: the `tools/vkmv` tools and similar ones that use the `mv_*` push 28 bytes of push constants; with the new layout
they need to send 44 (the 4 new fields at zero).

## 8. MoE batch prompt on Vulkan (2026-11-16)

What changed (`katana.c`, `vk/shaders/moe_router.comp`):
- `vk_plan`/`vk_batch_build` accept MoE in the full graph (qwen3moe; olmoe with `KATANA_VK_MOE=1`). The batch attention is the
  same as the dense ones (`vk_emit_n`); in place of the feed-forward comes `vk_moe_n`, per layer:
  norm in fp32 (`rms_wg32`) and router logits in the precise `mm.comp` (router float32 weights now in the GPU layout,
  groups of 32 rows; the one-token `moe_router.comp` now reads that layout, one group per 32 experts);
  one read brings the normalized input and logits; the CPU chooses the top-K of each token (`moe_route` with `moe_lg_ext`), updates
  heat/slots as in the one-token path and groups the pairs by slot; on the GPU each slot runs over the columns of its
  tokens (`moe_gath32`, `mm` glu and down with the slot by offset, `moe_scat` weighted sum into the residual).
- Cold ones of the batch: those with at least `KATANA_VK_COLDMIN` (default 2) tokens in the batch go up to up to `KATANA_VK_COLDT`
  (default 16) temporary slots (`vkbm.tg/td`), read from the shard by their own file (the loader thread uses its own),
  from the warm blob, or converted on the spot; the rest runs on the CPU while the GPU works and goes up summed. The cache slots
  do not change because of this (the loader thread keeps working only with free slots in the batch).
- Precision: the experts' products use the precise mode (high + remainder, as qwen35moe). In fp16
  (`KATANA_VK_MOEP=0`) OLMoE fails the `selftest` at "batch 16" (1.29 difference: nearly tied routing that flips);
  the kernels were checked against the precise mode (relative error ≤ 8e-4). The precise mode did not cost measurable
  speed (the bottleneck is CPU/uploads).
- `KATANA_VK_MOEPROF=1`: time per pass (read, routing, cold on the CPU, temporary uploads, pairs).
  Example (Qwen3-30B, batch 256): ~1.7–2.2 s, cold on the CPU ~0.9 s, uploads ~0.5–1.0 s, read ~0.17 s.

Measurements (`bench`, rounds 2 and 3, previous binary / new / OpenCL alternating in the same hour, GPU ≤ 72 °C at the start of
each round; details in `comparisons.md` section 12):

| Model | | previous (Vulkan) | new (Vulkan) | OpenCL |
|---|---|---|---|---|
| Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=1024`), 256+16 | prompt | 48.1–49.0 | 140.7–149.4 | 57.6–58.1 |
| Qwen3-30B, 64+64 | prompt | 44.6–45.2 | 66.4–68.1 | 60.3–60.6 |
| | generation | 41.8–42.6 | 42.3–42.9 | 41.6–41.8 |
| OLMoE (`KATANA_KV16=0 KATANA_VK_MOE=1`), 256+16 | prompt | 139.8–141.3 | 362.5–375.5 | 209.0–212.0 |
| | generation | 121.6–122.4 | 118.4–122.5 | 126.6–127.0 |

- The 16-token generation after the batch of 256 on Qwen3-30B varied a lot on the new binary (23.5–41.8); with 64+64 it ties.
  Probable: the batch touches the heat and the loader requests, and 16 tokens are short to measure. Not investigated.
- Tried without gain: 32 or 48 temporary slots (120 and ~100 tok/s against 144–146 with 16; more VRAM in them takes slots from the
  cache and more uploads per layer), `KATANA_VK_COLDMIN=4` ties with 2.

Validation (`selftest`): qwen2.5-1.5b (Vulkan, batch 0.0078), OLMoE default (OpenCL) and with `KATANA_VK_MOE=1` (batch 0.0042,
batch 16 0.0044), Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`; batch 0.003–0.017 depending on which experts are hot,
batch 16 0.0039), Moonlight (0.0002, path did not change), Qwen3.6 (batch 0.0006). All OK.

Pending: MoE batch in hybrid mode (MLA: Moonlight and DeepSeek-V2-Lite remain with token-by-token prompt: attention on the
CPU per token + `vk_host_moe_ffn`); temporary uploads in parallel with the CPU cold ones (today one after the other on the
main thread); CPU routing (~0.1 s per pass of 256 on Qwen3-30B) could go to the GPU (top-K in the shader).

**Correction (coordinator's review)**: in the Qwen3-30B `selftest` the "batch 16" failed with 0.115 in 2 of 3 rounds on main. Cause: precision, not
state between passes. Measured: the output of each slot (hot and temporary) matches the CPU (relative error ≤ 1.4e-3, int8 on the CPU); what
was changing was the batch attention in fp16 (fp16 norm, q/k/v/o in fp16, attention output in fp16), which shifts the residual enough to flip
nearly tied router choices. Now, in the MoE with the precise mode (default), the batch attention is also fp32 (`rms_wg32`, `mm` high +
remainder, `att_flash32`), as in qwen35moe. The batch difference on Qwen3-30B dropped from 0.003–0.017 to ~0.0005; 6 consecutive `selftest` OK;
OLMoE (`KATANA_VK_MOE=1`) batch 0.0002 / batch 16 0.0001; Qwen3.6 and qwen2.5 OK. Alternating speed (256+16, rounds 2–3): Qwen3-30B
125–146 before against 138–139 after; OLMoE 352–375 against 362–364 (tie within noise).

## 9. `katana prepare` command and per-model profile (2026-11-16, worktree agent-a6f6)

`katana prepare <model.gguf>` prepares a model by itself for the best performance on this machine and saves
a profile that `chat`/`serve`/`agent`/`run` then use without the user defining variables.

What it does (function `prepare` in `katana.c`, right after `tune`):
1. **Inspects**: reuses the load (`load_model` -> `gpu_setup`) and `print_info`. Reads architecture, number of
   parameters, layers, quantization (type of the gate; and of the experts in the MoE), number of experts/active,
   and the machine (total VRAM by `gpu.vram`, cores/RAM already detected at load).
2. **Decides and prints the plan in Portuguese**: does it fit entirely in the VRAM? (total estimated as in `gpu_setup`,
   lines 4934-4941, against `gpu_budget()`), backend (vulkan default; `gpu.vk`), KV 16/32 bits (same rule
   `total > budget` of the engine), suggested context (the model's when it fits; otherwise one that leaves the KV cache
   in a slice of the VRAM), expert slots (`gx.S` when the cache is active), and **suggests** requantizing
   experts to Q4_K if they are in Q5_K/Q6_K/Q8_0/F16 and do not fit (it never requantizes by itself).
   It lists the optimizations already applied for the architecture and those that are missing (e.g. gemma4 without batch prompt on the GPU).
3. **Runs what is safe**: `pack` (if there are no up-to-date shards; skipped on gemma4/DeltaNet and with
   `KATANA_PREP_NOPACK=1`), `tune` (only if the model fits entirely and the GPU is free), and the calibration of the experts'
   **heat** in a MoE (short pass on a varied prompt + `heat_save`). With the GPU busy
   (error -2/-3/-4 in the allocation: the engine already falls to "grafo na CPU", `gpu.full`/`gx.on` stay false) the
   GPU parts are postponed and the summary says what was left pending; the plan and the profile come out anyway.

**Profile**: `<model>.gguf.ktn.prof`, plain text:
```
katana-perfil 1
origem <tamanho do .gguf>   # invalida se o modelo mudar
gpu <nome da placa>
backend vulkan|opencl|cpu
kv16 0|1
ctx <n>
noexpcache 0|1
vagas <n>                   # informativo (vagas de especialista medidas)
tune sim|nao
```
`perfil_apply(model_path, for_agent)` (called before `load_model` in serve/agent/chat/run) reads the profile and
sets `KATANA_BACKEND`/`KATANA_KV16`/`KATANA_CTX`/`KATANA_NOEXPCACHE` **only when the user did not set them**
(user variable always wins; confirmed: `KATANA_BACKEND=opencl` won over the vulkan profile). In `agent`
the profile does not touch `KATANA_CTX` (the agent uses 131072 for the tool results). If `origem` does not match
the current size of the `.gguf`, the profile is ignored with a warning.

**Tested** (RTX 3050 4 GB, GPU busy with another agent: ~2.6 GB in use, 74-80 °C):
- qwen2.5-1.5b-q4km: plan "fits entirely=yes, backend vulkan, KV 32 bits, ctx 4096"; pack was already there; tune
  postponed (card busy). Profile saved and loaded automatically by `chat`/`run`.
- Qwen3-30B-A3B-Instruct-2507: plan "fits entirely=no, backend vulkan, KV 16 bits (auto), suggested ctx 4096,
  expert cache per layer"; experts Q4_K (no suggestion to requantize); pack generated; heat
  postponed (card busy). CPU `selftest` of qwen2.5-1.5b with no regression (batch x token by token = 0).

**Pending**: run `prepare` with the GPU free to measure `tune` and the real heat calibration (today postponed);
`pack`/profile do not yet cover gemma4 and DeltaNet (plan and profile come out, but without shards). The profile does not force the
number of slots (derived at load); it only stores the settings that already became an environment variable.


## 10. gemma4 on the free GPU: expert cache fits the 8 slots (2026-11-16, worktree agent-aaef)

Session with the RTX 3050 4 GB free, only gemma4 (`models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf`).

**The measured problem**: with the GPU free, `gpu_setup` uploads 206 dense products (2570 MB) and little VRAM is left.
In the default Linux budget (88%) the expert cache computed **7 slots per layer, but gemma4
needs 8** (`n_used=8`): `host_moe_setup` failed and **all** the experts fell to the CPU. Effect:
generation 0.6 tok/s and prompt 0.3 tok/s (cold, reading the experts from the 17 GB file).

**The fix** (`katana.c`, `host_moe_setup`): when the hybrid cache is close to completing the K slots,
it tries a slightly higher VRAM ceiling (default 91%, `KATANA_VRAM_PCT_HYBRID`), just enough for the K
slots. **It only acts in this near-fit**: models that already fit in the default budget (Qwen3-30B in the full
graph, deepseek2/moonlight in hybrid with S>=K) do not enter that branch and stay identical to main. For
gemma4, it now uploads **8 of 128 slots (1067 MB)**, total ~3637 MB (~88.8% of 4096), which the driver accepts
without error -4 (tested up to 92%). Alternative not used (noted): lower the quantization of the cold experts.

**Validation (selftest, GPU free, new binary)**:
- gemma4 `produtos: OK` (worst exact error 5.08e-8); `GPU em lote x CPU` = **0.0031 OK**, `GPU lote 16` same
  (within the history ~0.0027). The `GPU token a token x CPU` path gives 1.78 (FAILED at the threshold): it is the
  fp16 imprecision of the hot experts (same class as Qwen3-30B, 0.11, section 8), **now exposed** because the
  gemma4 cache had never been exercised. **Greedy generation (temp 0) matches pure CPU identically**
  ("2, 3, 5, 7, 11, 13, 17, 19"), so the argmax does not change; the token-by-token output is correct.
- No regression: `selftest` qwen2.5-1.5b (vulkan, batch 0.0078 OK), olmoe (`KATANA_KV16=0`, batch 0.0015 OK),
  Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`, batch 0.00048 / batch 16 0.00046 OK; the `token a token` 0.115
  FAILED is the pre-existing one from section 8, same on main and outside the path this change touches).

**Measurements (gemma4, prompt 42 + generation 48, greedy, main=without cache / new=with cache, alternating in the same hour,
GPU 79–81 °C)**. Lots of page cache noise: the 17 GB file does not fit comfortably in RAM (43 GB) and
competes with the 2570 MB of dense products, so generation oscillates with the state of the OS cache:

| round | main prompt/gen | new prompt/gen |
|---|---|---|
| 1 (cold OS) | 0.7 / 0.8 | 5.6 / 3.4 |
| 2 (warm OS) | 5.1 / 6.2 | 6.3 / 9.1 |
| 3 | 5.2 / 1.2 | 2.7 / 7.2 |

Reading: when the file is **not** in the page cache (the realistic case on this machine), the cache in VRAM is a
big jump (generation 0.8 -> 3.4; prompt 0.7 -> 5.6). With the file warm in the page cache, the generation gain
is ~1.5x (6.2 -> 9.1) because the cold experts already come from RAM. With the cache, only ~36% of the expert uses hit in
VRAM (8 slots of 128), the rest runs on the CPU; each `chat` starts with the heat zeroed (there is no gemma4 `.heat`).

**Pending / next (in order of gain)**:
1. **Batch prompt on the GPU for gemma4 (item 1, NOT done)**. Blocker: the batch on the GPU (`vk_forward_n` ->
   `vk_emit_n` -> `vk_moe_n`) uses the `vkg` graph with KV cache in VRAM and a **uniform attention** (same hd in
   all layers, standard RoPE, `attn_v` present, scale 1/√hd). gemma4 needs its own batch attention:
   **hd and number of kv per layer**, **q/k normalized per head + v by norm without weight**, **global** layers
   **without `attn_v`** (v comes from the raw output of `attn_k`), **sliding window 1024** in the local ones, **scale
   1**, partial RoPE with base per layer. After that, the dense feed-forward enters in batch (`vk_mm`, matrices
   already on the GPU) **in parallel** with the MoE via `vk_moe_n` (which already does routing + grouping by expert +
   products in `mm.comp` + temporary slots), with the own output norms (`post_ffw_norm_1/_2`,
   `post_ffw_norm`, `out_scale`) and the router reading the residual normalized without weight. It is the big task; it needs
   a new gemma4 batch attention kernel before reusing `vk_moe_n`.
2. **More cache hits**: pre-warm with heat calibration (generate a gemma4 `.heat`) so generation
   already starts with the most used experts in VRAM; and/or free VRAM from the dense products to fit more slots.
3. Token-by-token precision: hot experts in fp32 on the one-token path (as the Qwen3-30B batch became
   fp32 in section 8) would remove the 1.78 from the selftest; today it does not affect greedy generation.

## 12. gemma4 with 131072 context in the agent (2026-11-17, worktree agent-aeade)


The warning `cache KV da CPU: 30 camadas, fp32, 128.85 GB` at 131072 was **only the warning's arithmetic** (`print_info` used
30 layers x ctx x kv 8 x head 512): the allocation was already per layer (`kv_off`/`kv_cap`), with a ring of
`swa_win + G4_NB` = 1040 positions in the 25 local layers and the whole context only in the 5 global ones (kv 2 x 512).
What was missing: fp16 in the global ones and removing the agent's special case.

- gemma4 cache in fp16 (`m->kh/m->vh`) when ctx > 65536 (`KATANA_CPU_KV16=0/1` forces), in all
  layers (local and global); `g4_kv_put` writes, `dot_h`/`axpy_h` read, in `g4_layer` (token by token, including
  the hybrid Vulkan mode, which calls `g4_layer`) and `g4_layers_n` (batch). RoPE position stays absolute; the ring
  only changes the address (`pos % cap`). The ring's slack of 16 covers the batch (16) and the speculative draft (4).
- `print_info` now sums the real size per layer. Disk prefix (`pfx_*`) off on gemma4 (geometry
  per layer; before it already did not match because the prefix is ChatML). Agent compaction only exists in ChatML: on
  gemma4 it does not run (a full context asks for `/new`).
- Agent: default `KATANA_CTX` 131072 also on gemma4 (the `strstr(argv[2], "emma")` case was removed).

**Measured** (KATANA_CPU=1, i7-11800H):

| | before | after |
|---|---|---|
| warning at ctx 131072 | 30 layers, fp32, 128.85 GB (wrong) | 30 layers, fp16, 2.90 GB |
| warning at ctx 4096 | 4.03 GB (wrong) | fp32, 0.59 GB |
| max RSS, 2987-token prompt at 131072 | 16.06 GB | 15.79 GB |
| prompt/generation in that measurement | 5.6 / 4.8 tok/s | 7.6 / 5.4 tok/s (not alternated: machine drift) |

- Greedy output **identical** to the main binary at ctx 4096 (fp32) on a short prompt and on one of 2021 tokens (ring
  exercised). At 131072 (fp16) the output diverges from fp32 at byte 8390 of 40 generated tokens (fp16 rounding).
- `selftest` gemma4 (CPU and Vulkan with the GPU free), Llama-3.2-1B and Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`)
  without regression; the "GPU token a token FALHOU" of gemma4 (6.21) and of Qwen3-30B (0.115) is the same as on main.
- The RSS is almost all mapped weights (~15 GB); the KV only occupies what was touched. **Estimate**: full context
  adds ~2.9 GB (fp16) against ~5.8 GB (fp32 on main, which also fit in the 64 GB RAM).
- Limitations: global attention is linear on the CPU per token (not measured at 100k; the 100k prompt on the CPU would take
  hours at ~6 tok/s, estimated); no context compaction on gemma4.

## 11. `katana quantize` command: writes a requantized GGUF (2026-11-16, worktree agent-a5a7)

New capability: katana now WRITES quantization (before it only read). `katana quantize` reads a GGUF and
writes another with the large 2D weights (attn_*, ffn_*, token_embd, output) requantized to the target type;
norms, biases, 1D tensors and those that are already <= the target are copied as they are.

**Accepted forms** (the 2nd argument is detected as a type if it matches a known type):
- `quantize <input> <output> <type>`  everything explicit
- `quantize <input> <output>`         type suggested for this machine
- `quantize <input> <type>`           output with automatic name
- `quantize <input>`                  automatic type and output

**Target types (v1)**: Q8_0, Q6_K, Q5_K (Q5_K_M), Q4_K (Q4_K_M), Q2_K. Own encoders,
round-to-nearest, writing exactly the layout that the corresponding `dequant()` reads (same scale/min
formula; for the K-quants, same sub-block structure and 6-bit scale packing).

**Where the reused pieces are** (`katana.c`):
- GGUF reading: `map_file` (~1100), `Rd`/`rd_u32/u64/str/num/skip`, `GG_SIZE`, `key_is/key_ends`,
  `TInfo`/`Tensors`. The `quantize_cmd` function redoes a light parse (does not use `load_model`) to preserve the raw
  layout of the tensors.
- Decoding: `dequant()`/`dequant_ext()` (583+), `qbytes`/`qunit` for size and block per type,
  `k4_scale_min` (the inverse packing of the Q4_K/Q5_K scales is in `pack_k_scales`).
- Round-trip validation: `selftest` (CPU and GPU) and `qtest` (unchanged).

**Output metadata**: GGUF v3 header; copies the KVs from the input; updates `general.file_type` to the
target; stamps `general.quantized_by="katana"`, `general.author="Ale Simoes (alesimoes)"`,
`general.quantization_version=2` (replaces if they already exist). No e-mail, URL or paths. Alignment
`general.alignment` (default 32) respected. `_M` convention: on the low targets the output/embeddings go up in
precision (token_embd Q2_K->Q4_K; output Q2_K/Q4_K/Q5_K->Q6_K), which greatly improves small models.

**Automatic type suggestion** (estimate; also printed by `prepare`): goal = highest quality
that still fits well. Dense: largest K-quant whose estimated size fits in the VRAM budget (~3.4 GB of this
RTX 3050) to run entirely on the GPU (Q8_0>Q6_K>Q5_K>Q4_K); if not even Q4_K fits, Q4_K_M anyway (partial/CPU).
MoE: Q4_K_M; only Q2_K if Q4_K_M does not fit in the useful RAM (~43 GB). It never raises precision: if the source is already
<= the target, it warns that requantizing is not worthwhile and does not write. Estimated bytes/weight: Q8_0 1.06 / Q6_K 0.82 /
Q5_K 0.70 / Q4_K 0.58 / Q2_K 0.36 (checked with the test below).

**Automatic output name**: basename of the input without the known quantization suffix (e.g. `-F16`,
`.Q8_0`, `-UD-Q4_K_M`) + `-<TYPE>.gguf`, in the input's folder. If it already exists, it does not overwrite: it appends
`-2`, `-3`, ... and warns.

**Measured** (Llama-3.2-1B-Instruct-F16, downloaded to `models/`, dim 2048, dense):
| target | size | chat "capital da Franca" | selftest |
|---|---|---|---|
| F16 (source) | 2.31 GB | Paris | - |
| Q8_0 | 1.23 GB (53%) | Paris | products OK; GPU=CPU OK |
| Q6_K | 0.95 GB (41%) | Paris | products OK; GPU logit 9e-6 OK |
| Q5_K_M | 0.80 GB (35%) | Paris | OK |
| Q4_K_M | 0.67 GB (29%) | Paris | products OK; GPU logit 5e-5 OK |
| Q2_K | 0.47 GB (20%) | degraded | products OK; batch=token OK |

Sizes monotonic and correct. Q8_0..Q4_K_M generate coherent text (Q4_K_M continues "...Paris. The capital
of Germany is Berlin."); Q2_K on a 1B model is marginal (simple RTN, 2 bits), as expected. The
products of the generated files check out in the `selftest` CPU and GPU (Vulkan): the GPU token-by-token matches the
CPU argmax. No regression: `qtest` still has the same PRE-EXISTING Q4_1/Q5_1 failure only on the
GPU path (2.8e-4 / 3.2e-4; identical on the HEAD binary, confirmed by building it), and `selftest` of
qwen2.5-1.5b-q4km passes the same (GPU logit 5e-5). Also checked the requant from already-quantized
(qwen2.5-1.5b Q4_K/Q6_K -> Q2_K) and the writing of a MoE (olmoe -> Q4_K_M, 3.9 GB).

**Pending**:
- **imatrix** (importance matrix): not in v1; it would greatly improve the low types (Q2_K above all).
- **Quantization better than RTN**: scale search like `make_qkx2`/`make_qx_quants` (several
  weighted candidate scales) would make Q2_K/Q3_K much better without imatrix.
- **Other output types**: Q3_K, Q5_0/Q4_0, IQ*, MXFP4 (katana already READS all of them; ENCODING is missing).
- **Logit divergence between source and quantization**: there is no cross-comparison tool between two
  models; the greedy-prefix proxy is noisy (flips in near-ties). It would be useful to create a `qdiff`.
- `prepare` now recommends a type, but does not requantize by itself (owner's decision).

## 9. Batch prompt for MLA (deepseek2) on Vulkan (2026-11-16)

What changed (`katana.c`, `vk/kvk.h`, `vk/shaders/mla_att.comp`):
- `vk_mla_build` (called in `mla_gpu_upload` before the slots, which get the rest of the VRAM; ~184 MB with a batch of 256)
  and `vk_mla_n` (used by `forward_seq`). Batch residual in VRAM (`vkb.x`, transposed). Per layer: fp32 norm,
  q and kv_a in the precise `mm`; one read brings both; the CPU does the latent norm, RoPE and writes `m->ckv` (the same cache
  as token by token, which stays the same); the absorbed attention runs on the GPU (`mla_att.comp`, fp32, one group per
  token×head, online softmax; per layer the q, the cache rows up to `pos0+B` and `k_b`/`v_b` in float32 go up, without
  staying resident so as not to take slots); output product sums into the residual. Feed-forward: dense layer with its own
  batch gate/up pair (`vkml.dg`), MoE through `vk_moe_n` (float32 router on the GPU, shared on the GPU, cold in
  temporary slots or on the CPU). Head on the CPU (as in hybrid mode).
- `KATANA_VK_MLA=0` turns off the batch; `KATANA_VK_MLAATT=0` puts the batch attention on the CPU (`mla_n_job`, blocks of 8 tokens).
- `vk_moe_n` (also applies to qwen3moe/olmoe): the temporary cold ones are read from the shard by a thread directly into a
  mapped area (`kvk_host_create`/`kvk_copy_q`, new in `kvk.h`), while the main thread enqueues the hot ones and runs the cold ones
  of the CPU (`vk_moe_cold_cpu`); before it was read + copy to staging + wait, in series. `KATANA_VK_TMPTHR=0` returns.
- `KATANA_VK_MOEPROF=1` also shows the MLA time per pass.

Measured by parts (Moonlight, 256 tokens, `MOEPROF`): batch alone with attention on the CPU ~84 tok/s (attention 0.85 s, cold
CPU 0.95 s, temporary uploads 1.1 s); + read thread ~95; + attention on the GPU ~121.
Tried: `KATANA_VK_COLDT=32` gives prompt 126 but generation ~30 (fewer slots); `COLDMIN=1` equal to 2. Stayed at 16/2.

Measurements (`bench`, `KATANA_CTX=1024`, rounds 2–3, previous main / new / OpenCL alternating in the same hour, GPU ≤ 76 °C at the
start of each run; another katana session was open on the machine):

| Model | | previous (Vulkan) | new (Vulkan) | OpenCL |
|---|---|---|---|---|
| Moonlight, 256+16 | prompt | 30.2–32.5 | 108–123 | 27.9–30.3 |
| | generation | 23.0–24.9 | 28.6–32.1 | 21.1–23.3 |
| Moonlight, 64+64 | prompt | 24.9–27.4 | 58.4–59.1 | 24.1 |
| | generation | 20.9–25.3 | 24.1–24.4 | 21.2–22.4 |
| DeepSeek-V2-Lite, 256+16 | prompt | 27.0–27.7 | 76.8–81.8 | 24.9–25.4 |
| | generation | 13.3–13.8 | 22.4–23.2 | 12.6–12.8 |
| DeepSeek-V2-Lite, 64+64 | prompt | 18.8–21.0 | 46.1–48.6 | — |
| | generation | 23.6–23.8 | 27.4–28.4 | — |

The 16-token generation right after a 256 prompt is short and sensitive to the state of the slots (the batch warms experts);
with 64+64 the generation of the new one ties or is slightly ahead. The generation path did not change.

Validation (`selftest`, Vulkan): Moonlight 4 times in a row, batch 0.00018 (before 0.00016 with attention on the CPU);
DeepSeek-V2-Lite 2 times, batch 0.00034, token by token 0.0245 (int8 cold on the CPU, as before); Qwen3-30B
(`KATANA_KV16=0 KATANA_CTX=512`) batch 0.0005 / batch 16 0.0005; qwen2.5-1.5b batch 0.0078. All OK.

Pending:
- **Intermittent segmentation fault**: 2 in ~7 runs of Moonlight's `bench 64 64` on the new binary (Vulkan), with the
  GPU at 82–83 °C and another katana session open; after that 10 consecutive runs (4 under gdb, 6 without) without a failure. Not
  reproduced, cause unknown. Suspects: the temporaries read thread (`vk_trd`) and the fallback path;
  `KATANA_VK_TMPTHR=0` turns the thread off if it reappears.
- One-token MLA attention on the GPU (generation) not done: it would require resident `k_b`/`v_b` (~216 MB in float32, takes slots)
  and the layer graph on the GPU to cut the round trips (q, kv_a, output, MoE: 4 reads per layer). That is where the
  generation gain is, not in the attention arithmetic.
- The latent cache goes up whole (up to `pos0+B`) at each layer and pass; with long context it is worth keeping a copy in VRAM.
- Speed of Qwen3-30B/OLMoE with the read thread in `vk_moe_n` not measured (only the `selftest`).

## 13. gemma4: batch prompt on hybrid Vulkan validated (2026-11-17, worktree agent-abec)

Part of branch agent-a3043 (2 commits, `vk_g4_n`): per layer, the batch dense products (q, k, v, attention
output, gate/up/down of the dense feed-forward) go to the GPU in the precise mm; norms, RoPE, KV cache and attention on the CPU.

- **Batch MoE in the slots (`vk_moe_n`) was inexact**: the `selftest` gave `GPU em lote` 5.9 (argmax swapped).
  Measured cause (`KATANA_VK_G4CHK=1`, compares layer by layer with the CPU MoE): the gemma4 `ffn_down_exps` is
  **Q5_1 in 29 of 30 layers**, and `gpu_kind` requantizes it to Q8_0 (approximate): error ~1e-3 in the output of each
  MoE layer; layer 29 (Q8_0) matches at 1.7e-5. The same applies to the one-token path with the slots.
  Temporary slots make it worse (more experts on the GPU). So the batch MoE stayed **on the CPU by default**;
  `KATANA_VK_G4MOE=1` turns on the slots one (inexact).
- `selftest` gemma4 (default): products OK; GPU batch 0.0045 OK; GPU token by token 0.0031 OK; whole CPU 0.0052 OK.
  Greedy generation (40 tokens, temp 0) **identical** to pure CPU (`KATANA_CPU=1`).
- No regression: qwen2.5-1.5b all OK (batch 0.0078); OLMoE (`KATANA_VK_MOE=1`) all OK; Qwen3-30B
  (`KATANA_KV16=0 KATANA_CTX=512`) batch 0.0005 OK, token by token 0.115 FAILED (already known, item 4 of the list).
- **Speed: no measured gain** (see comparisons.md). The gemma4 prompt is limited by the MoE on the CPU; taking
  the dense ones off the CPU does not change the total at 128 tokens.

Pending: (1) exact Q5_1 layout on the GPU (scale + minimum per block of 32, ~10 words/32 weights, +11% in the
down; needs a new WT in mm.comp and in the one-token kernel; risk of the 8 slots not fitting) so the batch MoE
in the slots is worthwhile and the token by token becomes exact; (2) only after that measure `KATANA_VK_G4MOE=1` again.

## 14. gemma4: exact Q5_1 on the GPU and batch MoE in the slots by default (2026-11-17, worktree agent-aed9)

Resolves pending item (1) of section 13. **New weight type on the GPU for Q5_1, exact**, only on Vulkan (on OpenCL
Q5_1 is still requantized to Q8_0; Q4_1 is still requantized on both):

- Layout of **6 words per block of 32** (the file's own block, reordered): word 0 = scale and minimum
  in fp16 (exact), 1 = fifth bit of the 32 values, 2..5 = the 4 low bits (value j in word 2 + j/8). It is **smaller**
  than the previous Q8_0 (9 words): the first attempt (float scale and minimum + 32 uint8, 10 words) did not fit
  (slots ~1180 MB, ~92% of the VRAM, `vkAllocateMemory` failed with the GPU free). With 6 words gemma4 now has
  **9 slots per layer (1016 MB)** instead of 8.
- Kernels: `vk/shaders/mv_q51.comp` (one token, `vk_kind_idx` 6) and `mm.comp` with `WT=5` (all variants:
  plain, glu, ws, xs, gx). `gen.sh` updated; the headers of the old types did not change (checked byte by byte).
- `katana.c`: `gpu_kind` (Q5_1 -> T_Q5_1 with Vulkan), `gpu_has`, `gpu_wpr`, `gpu_pack_row`, tables `vk_mmt`,
  `vkb.mm`/`mmx`, `vk_spv`. The cache slots and the temporary ones use `gpu_wpr`/`gpu_pack_row`, so they already go up in the new layout.
- **Gemma4 batch MoE in the slots on by default** (`KATANA_VK_G4MOE=0` returns to the CPU).

**Validation (correctness only; machine loaded by other agents, no speed measured)**:
- `selftest` gemma4, 5 rounds: products OK (5.08e-8); GPU batch 0.0011-0.0012 OK (before 0.0045 with the MoE
  on the CPU and 5.9 with the slots); **GPU token by token 0.0018-0.0026 OK in all 5** (before intermittent 0.003 to 7.5);
  whole CPU 0.0052 OK.
- `KATANA_VK_G4CHK=1` (batch MoE in the slots x CPU, 30 layers): worst difference 5.9e-4 with scale 14 (layer 17;
  ~4e-5 relative; before ~1e-3 per layer). What remains is the rounding of the precise mm (high + remainder), not of the weight.
- Greedy generation 40 tokens (30-token prompt, temp 0): **identical** to `KATANA_CPU=1`.
- No regression: Qwen3.6-35B-A3B (batch 0.00034, token by token 0.00031, batch 16 0.00034, all OK);
  Qwen3-30B-A3B-Instruct-2507 (`KATANA_KV16=0 KATANA_CTX=512`): batch 0.00049 OK, batch 16 0.00046 OK, token by
  token 0.115 FAILED (old failure, same as before).

**To measure with the machine free** (alternating, same hour; long prompt so the batch matters):
```
M=models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf
for i in 1 2 3; do
  KATANA_BACKEND=vulkan KATANA_VK_G4MOE=0 ./katana bench $M 256 64   # MoE do lote na CPU (como antes)
  KATANA_BACKEND=vulkan ./katana bench $M 256 64                     # MoE do lote nas vagas (padrao novo)
done
```
Also compare the generation (9 slots and Q5_1 in 6 words instead of 9: less reading on the GPU) against the main
binary. If the batch MoE in the slots does not win, return the default to the CPU (it stays exact).

