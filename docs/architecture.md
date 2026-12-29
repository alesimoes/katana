# katana: architecture

Layers L0 to L8 with every module and every connection between them, status read from the repository on 2026-11-27; what changed since was checked against the code and the documents on 2026-12-07, and on 2026-12-08 the rejected techniques were removed from the code and from this page. Nothing was newly measured for this page: "working" means a recorded test or measurement exists; "partial" mostly means compiled and narrowly checked, not measured on the model.

![katana architecture](img/architecture.svg)

Status is shown by color and by marker shape (filled circle working, half circle partial, dashed circle planned, crossed circle disabled) and by border (solid built, dashed planned, hatched disabled). Solid arrows are data flows that exist; dashed arrows are planned. The three flow tracks in the panel below the layers (not part of the layer stack) are the request paths (text, image, code); the purple pill is the L1 language model.

## Layers

### L8. Apps

Four front ends over one agent. Console and desktop spawn the same loop; `katana serve --agent` exposes it over HTTP.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| Console, `-p` | REPL in a project folder; `-p` for one request (text, json, stream-json); sessions per folder; `init`, `skill`, `mcp`, `catalog`, `pull`; `katana setup` picks an LLM and fetches extras by kind (vision, embedder, image). | `src/app/console.c`, `launch.c`, `catalog.c` | **working** | pty and headless checks with the tiny test model. `setup` and `pull` checked with substitutes (`tools/tooltest/distrib.sh`); no download from the network. |
| Desktop | Qt 6 / QML, no browser. Conversations, tool cards, plan, context meter, image mode, embedded terminal on a real pty, secret-input dialog for password prompts (the secret goes to the program, never to the model), mid-task message box. | `desktop-qt/` | **working** | Selftest with real events and a stand-in engine. The pty terminal and password dialog are new: compiled and narrowly checked. Linux only. |
| `katana web` | The desktop UI in a local browser tab with a token. | `web/`, `src/app/webui.c` | **partial** | Checked by screenshots against a stand-in engine, never with the real model. |
| `katana serve` | Chat-completions HTTP API (`/v1/chat/completions`): the conversation and client-side tools are written by the model's own template; each streamed tool call leaves as soon as it is written (sampler parameters accepted; `image_url` parts when a projector is loaded). `--agent` for `/v1/agent/sessions`: many saved sessions, one live at a time (switched without reloading the model), kept across server restarts, with an event history another device can read. | `src/app/server.c`, `openai.c`, `agentapi.c` | **partial** | Built and checked with tiny models, fixed output and a stand-in teacher (`tools/servertest`); the Qwen4 and Qwen3.6 templates rendered from the GGUF metadata. Not run with a real model. |
| `setup`, `pull`, `update`, `install` | `katana hw` probes the machine, `catalog`/`pull` download sha256-pinned files, `setup` picks a model and extras; `update` rebuilds, checks and swaps the installed program; `install`/`adopt` put it on the path. | `src/app/catalog.c`, `update.c`, `launch.c` | **partial** | `pull`, `setup`, `update` (`tools/tooltest/distrib.sh`) and `install`, `adopt` (`tools/tooltest/launch.sh`) checked on 2026-12-27 with substitutes; no download from the network, no update of a real install. |

### L7. Image engine

Reached through the `Render` tool or the desktop image mode. Cascade: view PNG, Stable preview, user approval, FLUX final conditioned on the approved preview.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| Prompt engine | Router, scene compiler, engine adapters; the brief is the prompt, with a token budget per engine. `katana render spec`, `generate --nl`. | `src/render/sdspec.c`, `sdbrief.c`, `sdsel.c` | **working** | Stage tests; prompt quality is not evaluated. |
| Stable preview | SD 1.5 UNet + ControlNet canny + LCM, CLIP, VAE, Euler sampler, image-to-image from the view. CPU, CUDA, Vulkan. | `src/render/sd*.c`, `tools/cuda/`, `vk/shaders/sd_*.comp` | **working** | Checked stage by stage against float32 reference tensors; timings in `docs/render.md`. The SD 1.5 weights are not in the catalog until their license is reviewed. |
| FLUX final | FLUX.2 klein 4B: Qwen3-4B text encoder, 5 double + 20 single transformer blocks, VAE, flow-match sampler, up to two reference images. CPU, Vulkan, CUDA (exact and fast precision). | `src/render/fx*.c` | **working** | Timings in `docs/render.md`; the text encoder and the reference VAE encoder still run on the CPU. LoRA training (`flux-train`) is partial: one optimizer step measured, no real run. |
| Inpaint, outpaint | Only a marked region is redrawn, in Stable and in FLUX with the ordinary weights: mask file, rectangle (`region`) or wider canvas (`expand`); kept cells are pinned to the start image at every step and the pixels outside the mask come out unchanged. | `src/render/sdmask.c`, `sdgen.c`, `fxgen.c`, `src/tools/render.c` | **partial** | Mask arithmetic and the tool path checked without a model; no real picture was generated. No segmentation: the region is given, not found. |
| Krea 2 Turbo | A second final engine, text to image on the CPU: Qwen3-VL text tower, transformer, VAE decoder, sampler, `generate --engine krea`. Reuses the FLUX text code and weight products. | `src/render/kr*.c`, `fxtext.c`, `tools/krea/` | **partial** | Every stage checked only on tiny random models against numpy references. No picture with the real weights; GPU path, image to image and real-model reference tensors are missing. |
| GPU sharing | When the agent calls Render it releases the card for the image process and rebuilds it afterwards (Qwen4 and Qwen3.6 on Vulkan, not on Windows); the desktop also frees the card by closing the agent during FLUX. | `src/engine/gpu_suspend.c`, `src/tools/render.c`, `desktop-qt/` | **partial** | Other graphs keep the card. |

### L6. Codegen

Unified Code Generation Engine (codegen): a short code spec (`.kcode`, text or JSON) becomes code in several languages through the typed AST (UIR-H) and the CFG in SSA form (UIR-G), with no text templates; Python, JS/TS, C and Go backends are built. The model writes the spec, the engine generates the code. The agent uses it through the `CodeGen` tool.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| Spec parser, checker, types, inference | Parses the spec into UIR-H (typed AST), checks names, arity, scopes, returns, types, infers types. `raw` blocks (model-written, untrusted) are marked in the report. | `src/coder/codegen.c`, `codegencheck.c`, `codegentype.c`, `codegeninfer.c` | **working** | `tools/codegen/test.sh`, `infer_test.sh`. |
| CFG/SSA, flow analyses, optimizer | UIR-G (control-flow graph in SSA form), data-flow analyses, optimizer, operation registry. | `codegencfg.c`, `codegenflow.c`, `codegenopt.c`, `codegenreg.c` | **partial** | `CodeGen` reports the flow findings; the optimizer passes have no caller in the agent. `tools/codegen/graphtest.sh`, `test_reg.sh`. |
| Backends | Python, JavaScript/TypeScript, C and Go. | `codegenpy.c`, `codegenjs.c`, `codegenc.c`, `codegengo.c` | **working** | Task tests per backend: `test.sh`, `jstest.sh`, `testc.sh`, `testgo.sh`. TypeScript was not compiled: no `tsc` on this machine. |
| Incremental AST, dependency graph | Changes an existing `.py` file by symbol through `ct_edit_symbol`; finds cycles of constants. | `codegeninc.c`, `codegendep.c` | **working** | Python only; `.js`/`.ts` files are changed by whole definitions. |
| Code cache | Generated code by hash of the normalized UIR. | `codegendep.c` | **partial** | Built and tested, no caller: generation is too cheap for it to pay (`docs/codegen.md` 15.3). |
| `CodeGen` tool, isolated runner, protocol text | Spec in, checked and tested code out; writes only when the tests pass. The runner uses Landlock, seccomp and resource limits, and refuses to run without them. | `codegentool.c`, `codegenrun.c`, `src/tools/codegen.c` | **working** | Linux only. `tools/tooltest/codegen.sh`, `tools/codegen/runtest.sh`. How often a model writes a valid spec is unknown: no model was run. |

### L5. Code intelligence

Per-folder index (`katana coder`, root by `katana init`), queried by `Find` and `Symbols`, written through `Edit` by symbol. Every answer states its confidence.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| Index store, crawler, freshness | Immutable segments, manifest, single writer, checksums; on-demand crawler in levels N0 catalog, N1 text, N2 symbols and references, N3 links; inotify session watch; every cited file is re-read; ignore rules with reasons; `list`, `forget`, `gc`. | `src/coder/store.c`, `crawl.c`, `watch.c`, `fresh.c`, `ignore.c`, `maint.c` | **partial** | Built; not timed on a real tree. |
| Scanners | Tolerant structural scanners for 60+ languages and formats (brace, Python-like, shell, markup, config); not full parsers. | `src/coder/parse.c`, `parse2.c` | **working** | Working in tests; depth varies (Edit by symbol tested in depth on C and Python). |
| `Find` | Name and text channels, rank fusion, evidence, file graph with sparse activation; optional EmbeddingGemma reorder. | `src/coder/search.c`, `findstore.c`, `src/tools/find.c`, `findgraph.c` | **working** | Tool tests; not measured as a whole. |
| `Symbols` | `def`, `refs`, `callers`, `callees`, `uses`, `outline`, `at`, `deps`, `impact`, `flow` (links by equal text keys), `tree`. | `src/coder/symindex.c`, `symquery.c`, `flow.c`, `symtool.c` | **working** | Calls resolved by scope and imports ([`code-intelligence.md`](code-intelligence.md) 4.2), no type inference; `tools/tooltest/coderres.sh`. |
| `Edit` by symbol | Fresh parse, new text indented by the engine, bracket and scanner checks and the language syntax tool run before the write; a refused edit leaves the file untouched; findings graded `[structural]`, `[derived]`, `[lsp NAME]`. | `src/coder/symedit.c`, `src/tools/edit.c` | **working** | `tools/tooltest/symedit.sh`. |
| LSP diagnostics | Optional, before and after an edit. | `src/tools/lsp.c` | **working** | `tools/tooltest/lsp.sh` (fake server) and `lsp_real.sh` (clangd); other servers not exercised. |
| Text keys, pattern KB | Links by equal text keys (events, routes, environment, messages; `katana coder flow`) and a knowledge base of code patterns (`katana coder kb`). | `src/coder/keys.c`, `flow.c`, `kb.c` | **working** | `tools/tooltest/coderres.sh`; not measured on real projects. |

### L4. UIOE

The layer before the model, in C, no model call: Interpret, Classify, Route, Retrieve, Orchestrate, then a Context Builder that appends one `[katana: context for this request ...]` block (at most 1500 tokens) to the user turn. Greetings, vague requests, exact-file requests, low-confidence retrieval and deadline overruns get no block. It receives the request and the URLs typed in it (an attached image goes to the vision projector, not here), the entities found in the text (symbols, paths, folders, quoted text, error text, config keys, env vars, dates, amounts), the working folder and index roots, the state of the code index, the session state (open investigation, ranges already shown, open todo steps), agent memory as dated evidence, and re-reads files from disk to verify its evidence. The `Find` and `Symbols` facades answer through the same engine only with `KATANA_UIOE=full`. `KATANA_UIOE=pack` is the default; `off` disables it.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| U0 to U4 | Context/session/request objects, trace, request state; interpret (entities, language, task kind), classify, route plan with confidence gates; orchestrator state machine, per-task pipelines, evidence graph, fusion, re-reading of cited lines, deadlines and circuit breaker; Context Builder and the `uioe_prepare` hook in `loop.c`. | `src/uioe/types.c`, `registry.c`, `interpret.c`, `classify.c`, `route.c`, `orch.c`, `pipes.c`, `evgraph.c`, `verify.c`, `budget.c`, `ctxb.c`, `api.c` | **partial** | Compiled and checked by hand (`katana uioe ask --pack`, the loop on a tiny random model). The model was not trained for the block and its effect on answers was not measured. |
| Connectors | `code.*`, `file.*`, `docs.*`, `place.resolve` over the code index; U5 facades answering `Find` and `Symbols` on the same engine; U8 `memory.recall` (memory as dated, low-confidence evidence), `session.facts` (files, commands and failures of this session), `history.search` (notes of earlier sessions), `skill.match` and `howto.recipes`; U9 `web.fetch` (a page as an evidence node with URL and time). | `src/uioe/conn_code.c`, `conn_file.c`, `conn_memory.c`, `conn_local.c`, `conn_web.c`, `facade.c` | **partial** | URLs typed by the user are read before the model even with `KATANA_UIOE_WEB=0`; web search and the best result page only with `KATANA_UIOE_WEB=1`. The live web path was not run. |
| External connectors (U10) | An MCP server plus a connector card: named queries with typed arguments, only read-only tools, what may leave and how often set by the card; rows enter as findings with source and date. | `src/uioe/card.c`, `conn_ext.c` | **partial** | Tested with a fake server (`tools/tooltest/uioe_ext.sh`). No real database, legal or financial server was connected. |
| Result cache | Per session, in memory: a repeated connector call is answered without running it while the index or the tree has not changed. | `src/uioe/cache.c` | **partial** | Built and tested without a model; the gain was not measured. |
| Evidence graph, verify | Fusion and ordering of what the connectors return; the cited lines are re-read before they enter the block. | `src/uioe/evgraph.c`, `verify.c` | **partial** | Built; no model run. |
| Freshness axis | Decides whether a request needs current information: rule detector, linear classifier, embedding prototypes. | `src/uioe/fresh_rules.c`, `fresh_linear.c`, `fresh_embed.c` | **partial** | Compiled; not measured. |
| Deadlines, circuit breaker | One call per connector with a deadline; a breaker stops a connector that keeps failing. | `src/uioe/budget.c` | **partial** | Built. |
| `docs.search`, `web.search` | Hybrid search in documents (words, vectors, rank fusion); web search over the source router of `src/agent/websrc.c`. | `src/uioe/conn_docs.c`, `conn_web.c` | **partial** | Built; narrow checks. |

### L3. Agent and tools

The loop: prompt, model, tool call, result as data, repeat until a text answer. 41 entries in `src/tools/table.c` (the only table the dispatcher accepts, plus connected MCP tools); the prompt declares 11 and lists the rest with their required arguments, to be called directly by name. What the program adds to the conversation is one context block per request, labeled as information ([`harness.md`](harness.md)).

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| Agent loop | Sessions (save, resume), plan reminders, round limits, context compaction with a work-state capsule, teacher mode through an external program, `-p` headless. | `src/agent/loop.c`, `context.c`, `teacher.c`, `prefix_cache.c` | **working** | Tool tests and `tools/traintest/run.sh` with a tiny model; not measured with the real model on long sessions. |
| Loop guards, mid-task message | Repeated identical calls and repeated failures get notes or a refusal (loop detection); token loops inside one answer are bent by the sampler loop guard, and a tool-call argument past its token limit is closed by the call grammar and refused without running; a message sent while a task runs reaches the model right after the current tool call. | `src/agent/loop.c`, `knote.c` | **partial** | New; compiled and narrowly checked (`tools/tooltest/loopnotes.sh`), nothing measured. |
| Flows, durable state | Declared flows record the state of the work (they no longer add a `next` line or bias the model); one event-sourced `.kstate` per session projected back into the context block. | `src/agent/flow.c`, `resume.c`, `resume_note.c` | **partial** | Compiled; nothing run with a model. |
| Tool table | `Bash`, `Read`, `Edit`, `Write`, `Grep` (own regex engine), `Find`, `Symbols`, `TodoWrite`, `AskUserQuestion`, `WebSearch`, `WebFetch` declared; the others are called by name; `ToolSearch` is a keyword search. | `src/tools/table.c` | **working** | Per-tool check scripts in `tools/tooltest/` (counts in `docs/tools.md`); the effect of this set on the local models was not measured. |
| Terminal | `Bash` runs in a pseudo-terminal; a program that prompts becomes a task for `SendInput`, answered by engine hints, then the model, then the user; secret prompts go to the user dialog and never through the model. | `src/agent/terminal.c`, `exec.c`, `src/tools/bash.c` | **partial** | New; narrow checks only. |
| Web tools | `WebSearch` (keyless meta-search through the system `curl`), `WebFetch`; registry of verified sources, router, json/feed/html/sitemap readers, quality verifier, state line saying whether a page came complete, partial or blocked. | `src/agent/websrc.c`, `web.c`, `webnav.c`, `src/tools/websearch.c`, `webfetch.c` | **partial** | New; narrow checks (`tools/tooltest/web.sh`). |
| MCP | Client for any MCP server as `server__tool` (stdio; HTTP transport only failure-checked); `katana mcp serve` exposes katana, and `--studio` the game studio alone, by stdio or by HTTP on this machine ([studio/mcp.md](studio/mcp.md)). | `src/agent/mcp*.c` | **working** | Against a Python test server. |
| Sub-agents, schedule, notify | `Agent`, `SendMessage`, `ListAgents`, `SubagentHandback`, `Workflow`, `Cron*`, `ScheduleWakeup`, `PushNotification`. | `src/tools/agent.c`, `messages.c`, `workflow.c`, `schedule.c`, `notify.c` | **partial** | Checks pass; delivery by the loop and hand-back inside a real sub-agent never exercised. |
| `LSP` | definition, references, diagnostics. | `src/tools/lsp.c` | **working** | 39 checks against a fake server; `lsp_real.sh` against clangd. |
| `Render` | Calls the image engine: `image`, `request`, `brief`, `engine` (stable or flux); not declared in the prompt, called by name; stable first, ask the user, FLUX only after approval. | `src/tools/render.c` | **working** | Check script with the image engine and with a fake one; GPU sharing open (L7). |
| Safety model | Every call is shown and logged; results are data, not instructions; no confirmation by default (`KATANA_CONFIRM=1` asks). `Write`/`Edit` are refused outside the working folder (`KATANA_WRITE_SCOPE=0`, `KATANA_WRITE_ROOTS`); a plain `rm` goes to `~/.katana/trash`; web tools refuse private addresses. `Bash` is not confined. | `src/agent/loop.c`, `brief.c` | **partial** | After outside content is read, calls that would send local data out are refused (`src/agent/trust.c`); limits in `docs/security.md`. |
| Context compaction | Summary that keeps decisions and open errors, recent files appended; exposes the truncation policy to the training import. | `src/agent/context.c` | **working** | `katana compacttest`. |
| Request context block | One block per request at the end of the user turn, labeled as information; folder change, undo, plan mode, todo list and UIOE items go in it. | `src/agent/reqctx.c` | **partial** | `tools/tooltest/reqctx.sh`; no model run. |
| Call reader per format | Reads tool calls in XML, GLM and Gemma 4 native formats and dispatches them; the call grammar repairs malformed calls. | `src/agent/dispatch.c`, `fmt_glm.c`, `fmt_gemma4.c` | **working** | `katana calltest`. |
| Reuse, request card | A repeated read-only call is answered from the result still in context (`KATANA_REUSE`); facts the user already gave are kept. | `src/agent/reuse.c`, `reqcard.c` | **partial** | `tools/tooltest/reuse.sh`; nothing measured. |
| Teacher mode | A larger model answers in place of the local one, through an external program (`plugins/teacher-external`). | `src/agent/teacher.c` | **working** | Scripted teachers in `tools/traintest`. |
| 3D models | Optional MCP plugins: Blender without a window (scripts, conversion, facts, photos for a model with vision) and the paid Tripo service, which asks the user before spending. | `plugins/blender`, `plugins/tripo` | **partial** | `plugins/*/test/test.py`; not tried with a real model, nor with the real Tripo service. |
| Background jobs | `Bash` in background, `Monitor`, `TaskStop`; a reaper ends the agent's commands when it dies. | `src/agent/jobs.c`, `reaper.c`, `src/tools/bash.c` | **partial** | Narrow checks. |
| Plan mode, undo, trash | Read-only until the user approves (`/plan`, `/go`); `/undo` restores the previous version of changed files; a plain `rm` goes to the trash. | `src/agent/planmode.c`, `undo.c` | **partial** | `planrun.sh`, `trash.sh`. |
| Agent log | `katana agentlog`: calls, failures and repeats per tool, and conversation failures in saved sessions. | `src/agent/agentlog.c`, `sessfail.c` | **partial** | `sessfail.sh`; no model run. |

### L2. Specialization (offline)

Never in the request path.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| `specialize`, `train`, `curriculum`, `.kspec` | LoRA-style adapters trained at night so the model follows katana's tool conventions and the context block; the `.kspec` loads into the model graph. | `src/app/specialize.c`, `train*.c`, `curriculum.c` | **partial** | A proof run on the real model (2026-12-05) did not pass the task gate; no spec was promoted ([`specialization.md`](specialization.md)). Since 2026-12-27 the trainer covers the Qwen4 graph and the failures found in saved sessions raise curriculum weights; checked only with tiny models, no Qwen4 training run yet. |
| `codebench`, task gate | 132 tasks with hidden tests; `run`, `verify`, `compare`, `gate`. Real-model runs go through `tools/heavy.sh` (one at a time, capped RAM). | `src/app/codebench.c`, `tools/codebench/`, `tools/heavy.sh` | **working** | Used for the cold-expert deferral comparison (`comparisons.md` 19). |
| `gradcheck`, `kerneltest` | Training forward against the engine and gradients against finite differences; CPU training kernels against plain loops. | `src/app/train*.c`, `main.c` | **working** | `tools/traintest/run.sh` with a tiny model. |
| `import`, `export`, `learn`, `distill` | Sessions, transcripts and a teacher model working with katana's tools become training data in the model's own format. | `src/app/importer.c`, `transcript.c`, `learn.c`, `distill.c` | **partial** | Used to build curricula; quality not measured. |
| `knowledge` | Text notes from earlier sessions (build, search, stats). | `src/app/knowledge.c` | **partial** | Built. |
| Checks | `selftest`, `qtest`, `toktest`, `calltest`, `dialecttest`, `samplertest`, `chaintest`, `compacttest`, `snaptest`; script suites in `tools/traintest` and `tools/tooltest`. Real-model jobs only through `tools/heavy.sh`. | `src/app/main.c`, `tools/` | **working** | Results recorded in `docs/`. |

### L1. Inference engine

One compilation unit (`src/katana.c`), GGUF in, tokens out, no external service. Focus: Qwen3.6-35B-A3B (`qwen35moe`, hybrid Gated DeltaNet + attention, MoE). Gemma 4, Qwen3 MoE, OLMoE, dense Llama/Qwen, DeepSeek-V2, GLM-4, gpt-oss and SmallThinker are implemented with less attention; Granite 4.0 hybrid is under construction; Qwen3.8-Flash-Next (`qwen4exp`, the architecture of Qwen4-35B-A3B) loads and generates, without its MTP head and images.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| GGUF, tokenizers, chat templates | Weights, metadata, BPE and SentencePiece tokenizers and the template from the file. The SentencePiece encoder is now O(n log n) (linked list + pair heap, ties to the leftmost); `katana toktest <gguf>` runs golden cases and a round trip. | `src/engine/model.c`, `tokenizer.c`, `qwen35.c`, `qwen4exp.c`, `src/app/toktest.c` | **working** | Goldens and round trip on vocabulary only; SPM equivalence with the old version checked on synthetic text; not yet confirmed on a real `llama` GGUF. |
| Model dialect | Interprets the GGUF chat template and cuts out the turn, reasoning, call and result pieces; every conversation the engine and the agent build goes through it (see [`dialect.md`](dialect.md)). `katana dialect <gguf>` shows the pieces; `katana dialecttest` compares renders with independent goldens. | `src/engine/dialect.c`, `dialect_parts.c` | **working** | Hand-written marks still left in a few agent and API paths (see `handoff.md`). |
| Model graphs | Dense, MoE, Qwen3.6 and Gemma 4 graphs on CPU, OpenCL and Vulkan; batched prompt with cooperative-matrix kernels. This is the "Language model" box of the diagram. | `src/engine/forward.c`, `vk_*.c` | **working** | Throughput recorded in `docs/comparisons.md` (older measurements). |
| Quantization kernels | Reads F32/F16/BF16, `Q*_0`, `Q*_K`, IQ4, MXFP4 from GGUF; integer products on quantized blocks (AVX2, AVX-512 VNNI). `katana qtest` checks them. | `src/engine/cpu_kernels.c`, `cpu_lowbit.c`, `qtest.c` | **working** | `qtest`, `selftest`. |
| MoE expert cache | Attention stays in VRAM; hot experts take VRAM slots by heat, cold experts run on the CPU from the mapped file; a loader thread promotes experts that heat up; heat is saved between runs; `katana pack` writes experts in GPU layout. | `src/engine/vk_moe.c`, `expert_tier.c` | **working** | Measured earlier (`docs/comparisons.md`). |
| Cold-expert deferral | All the cold experts of a layer enter the residual after the next mixer (`KATANA_MOE_DEFER_MASS`, default 1; `0.5` defers only the lightest, up to half of the router mass: smaller drift, about 5% slower). On by default on the Qwen3.6 Vulkan graph; changes the output; `KATANA_MOE_DEFER=0` is exact. | `src/engine/qwen35.c`, `vk_moe.c` | **partial** | Speed measured (+24% over exact in the agent configuration); tied with exact on 100 codebench tasks, not run on the 41 newer ones (`comparisons.md` 19). |
| Expert RAM tier, bundle | `KATANA_EXPERT_RAM=<GB>` reads experts into a RAM arena; `katana bundle` writes `<model>.exb` for one read per expert, by default with a lossy 2-bit copy for rarely used ones (`KATANA_BUNDLE_COLD=0` omits it). Off by default. | `src/engine/expert_tier.c` | **partial** | Measured on the CPU path (`knowledge.md`). |
| Experiments waiting for a measurement | Kept in the code, off by default: the fitted expert predictor of the RAM tier (`KATANA_EXPERT_PRED=fit`). | `expert_tier.c` | **disabled** | Each one is removed if its measurement shows no gain. What was measured and removed is in `optimization-roadmap.md`, "Removed techniques". |
| Cold-expert kernels | 4-row `Q4_K`/`Q6_K` VNNI kernel, vectorized SiLU, aligned slices and software prefetch of the next weight rows for the cold experts on the CPU. | `src/engine/cpu_kernels.c`, `vk_dense.c` | **partial** | Compiled; synthetic check in `tools/moebench`; no speed measurement of its own on the model. |
| KV and prefix cache | fp16 KV sized per architecture, saved to disk; system-prompt state reused across sessions. For Qwen3.6 the Vulkan small-context graph now keeps attention KV (attention layers only) and the DeltaNet state in VRAM (backend 4). | `src/engine/forward.c`, `src/agent/prefix_cache.c` | **partial** | CPU path checked by `tools/tooltest/pfx.sh`; the Vulkan backend is new and unmeasured. |
| Sampler | min-p, typical-p, repetition penalty with window, presence/frequency, DRY, periodic loop guard (on by default in the agent only), Mirostat v2, logit bias, seed; wired into `run`/`chat`, console, agent, `/v1/chat/completions` and `/api/chat`; internal greedy steps (sub-agents, notes, compaction) use the loop guard with their own history. | `src/engine/sampler.c` | **partial** | `samplertest` (61) and `tools/tooltest/sampler.sh` on the tiny random model; effect on a real model not measured. |
| Grammar-constrained decoding | JSON / JSON-Schema grammar and a tool-call grammar from the declared schemas (XML, JSON, Gemma 4 and GLM call formats). | `src/agent/callgrammar.c`, `forward.c` | **partial** | `calltest` (420) and `tools/traintest/callgrammar_e2e.sh`; effect on a real model not measured. Harmony calls are not constrained. |
| Vision | PNG/JPEG decode, resize, ViT encoder; the `mmproj*.gguf` projector next to the model produces image embeddings; integrated in console, agent and server (`image_url`). | `src/vision/`, `src/app/launch.c`, `openai.c` | **partial** | Compiled; `katana vision` test command; not part of this audit. |
| Recorded video | Container headers, scene cuts, key frames, timeline and batched questions in C; decoding by an optional plugin (`plugins/ffmpeg`). No live source, no sound. | `src/video/`, module `video` | **partial** | `tools/tooltest/video.sh` on generated clips and a tiny random model; no real model run. |
| EmbeddingGemma | CPU embedder (`katana embed`), matches the reference implementation; used by tools only to reorder candidates, never to decide or exclude, through one entry point with a per-use budget table (`es_rank_use`). | `src/app/embed.c`, `embsvc.c` | **partial** | Document search and the render request reader keep their own calls; an embedder-loading race in the pool was fixed (`pool_for` now has one owner at a time) and is not re-measured. |
| Catalog, `setup`, convert, quantize | Catalog items have a kind (`llm`, `vision`, `embedder`, `image`) and may hold several files, each pinned by sha256; `katana setup` picks an LLM and the extras. `convert` turns a Hugging Face checkpoint into GGUF. | `src/app/catalog.c`, `convert.c` | **partial** | `katana catalogtest` and `tools/tooltest/modelfiles.sh` (catalog, pull over `file://`, convert, quantize) on tiny files; no real download run. The converted files are on Hugging Face, pinned in the catalog by revision. |
| Model profile (`prepare`) | Measures real RAM and VRAM and decides the expert arena and bundle on its own; recommends a quantization. | `src/engine/prepare.c` | **partial** | Profile written, read and ignored when stale, on tiny models on the CPU (`modelfiles.sh`); decisions on a real model not checked. |
| Graphs per architecture | `qwen35moe` (Gated DeltaNet + gated attention, MoE) is the working path; Gemma 4, GLM-4, gpt-oss, DeepSeek-V2 (MLA), Qwen3 MoE and dense graphs are implemented; SmallThinker runs on the CPU only; Granite 4.0 hybrid (Mamba-2) is under construction; Qwen3.8-Flash-Next shares the `qwen4exp` graph of Qwen4-35B-A3B (its low-bit experts go to the card in the 8-bit layout; MTP head and images missing). | `src/engine/qwen35.c`, `vk_gemma4.c`, `vk_moe.c`, `smallthinker.c`, `granite.c`, `qwen4exp.c` | **partial** | Qwen3.6 working; SmallThinker not checked against the reference engine; the last two partial. |
| Batched prefill | The prompt runs in batches with cooperative-matrix kernels on Vulkan. | `src/engine/vk_dense.c`, `qwen35.c` | **working** | Throughput in `docs/comparisons.md`. |
| State snapshots | Recurrent state kept in RAM so the agent can step back. | `src/agent/snapshots.c`, `src/app/snaptest.c` | **partial** | `katana snaptest`. |
| GPU release | When the agent calls `Render`, it frees its VRAM and rebuilds it afterwards, context saved and restored (Qwen3.6) or kept in RAM (Qwen4); Vulkan only. | `src/engine/gpu_suspend.c`, `src/tools/render.c` | **partial** | Compiled; the Qwen4 path was not yet run with the real model. `KATANA_GPU_SUSPEND=0` turns it off. |

### L0. Hardware and backends

`KATANA_BACKEND=vulkan|opencl|cuda|cpu`; the default falls back to the CPU. GPU libraries come from the driver at run time (`dlopen`); nothing is linked beyond the C runtime.

| Component | What it does and how it connects | Where | Status | Note |
|---|---|---|---|---|
| CPU | Own thread pool; quantized integer products (AVX2, AVX-512 VNNI where present). Reference for the GPU paths. | `src/engine/cpu_kernels.c` | **working** | `katana selftest`. |
| Vulkan | Main GPU path for the language models; SPIR-V compiled at development time. | `src/engine/vk_*.c`, `vk/` | **working** | Measured earlier on an RTX 3050 4 GB (`docs/comparisons.md`). |
| OpenCL | Older GPU path, kept. | `src/engine/cpu_kernels.c` | **working** | Not the main path. |
| CUDA | Driver API through `dlopen`, kernels as PTX text, no SDK; used by the image engines only (owner exception to "nothing proprietary"). | `src/engine/cu_*.c`, `src/render/sdcu.c`, `fxdit_cu.c`, `tools/cuda/` | **working** | Measured against the CPU in `docs/render.md`; the language model does not run on CUDA. |
| Windows | `build.bat`, clang-cl; POSIX names through a small layer; commands through the bash of Git. The studio, the expert arena, the web page and others are not ported: `docs/windows.md`. | `build.bat`, `src/engine/wincompat.h`, `src/engine/winproc.c` | **partial** | Built, linked and tested without a model by `.github/workflows/windows.yml`. |

## Request paths

- **Text request.** User input (console, desktop, `-p`, server) to UIOE (interpret, classify, route, retrieve over the code index) to the context block or nothing to the model on Vulkan or CPU, which answers or emits a tool call (grammar-constrained, sampled) to the tool, whose result returns as data, repeated until a text answer; the answer streams back to the app.
- **Image request.** A view PNG attached, the agent or the desktop writes a brief, `Render` with `stable` produces the preview, the user approves, `Render` with `flux` produces the final image.
- **Code request, today.** The model reads with `Find` and `Symbols`, changes code with `Edit` by symbol, validated before the write.
- **Code request.** The model may call `CodeGen` with a spec; codegen parses it to UIR, checks it, builds the AST, renders the language, runs the `test` lines isolated; the result goes in as a new file or through `Edit` by symbol.

## Glossary

- **UIOE**: *Unified Intelligence Orchestration Engine*: the layer that runs before the model (`src/uioe/`, `docs/uioe.md`), in C with no model call, to understand a request and gather evidence. Modes: `pack` (default), `full`, `off`.
- **Interpret**: reads the request: entities (symbols, paths, folders, quoted text, error text, config keys, URLs, dates), what is asked, and the risk.
- **Classify**: decides the domain (code, files, data, research, memory, system, chat), the kind of question (locate, usage, impact, how-to, overview, error, flow) and how hard it is.
- **Route**: chooses which sources can answer (code index, files, memory, web registry) and which cannot, and says why one was left out.
- **Retrieve**: runs the queries through the engine behind `Find` and `Symbols`, re-reads the files to verify what it found and builds the evidence graph.
- **Orchestrate**: sequences the steps and respects the deadline (`KATANA_UIOE_MS`, `KATANA_UIOE_TOTAL_MS`).
- **evidence graph (`UG_*`)**: the graph retrieval builds: nodes are files, line ranges, symbols, keys, documentation lines and facts; edges are calls, definitions, uses, imports, sends, handles, links, contains, mentions. `UG_*` is the prefix of its limits and of the decision below.
- **decision (`UG_NONE`, `UG_LIMITS`, `UG_PACKET`)**: what the UIOE does with the result: `UG_NONE` injects nothing (greeting, vague request, low confidence, deadline overrun); `UG_LIMITS` injects only "not found / limits" plus the next step; `UG_PACKET` injects the full block.
- **context block (packet)**: the `[katana: context for this request ...]` text appended to the user message, at most 1500 tokens; the system prompt does not change, so the prefix cache stays valid.
- **facades**: `Find` and `Symbols` answered by the same UIOE state, so what the block already showed is not repeated by a tool call.
- **Unified Code Generation Engine (codegen)**: turns a short code spec (`.kcode`, text or JSON) into code in several languages through a typed AST (UIR-H) and a control-flow graph in SSA form (UIR-G), with no text templates. Python, JS/TS, C and Go backends; the agent uses it through the `CodeGen` tool.
- **UIR-H / UIR-G**: codegen's typed AST (H) and its CFG in SSA form (G).
- **`.kspec`**: LoRA-style specialization adapter; `.kcode` is a code spec, a different file.
- **brief**: the one-line text prompt the `Render` tool sends to the image engine.
- **expert cache**: MoE experts in VRAM slots by heat; cold experts run on the CPU from the mapped file.
- **model dialect**: the conversation pieces (turns, reasoning, tool calls and results) read from the model's own chat template (`docs/dialect.md`).
- **deferral**: the cold experts of a layer enter the result after the next layer's mixer; faster, and the output changes.
- **expert bundle (`.exb`)**: a file written by `katana bundle` with each expert's matrices side by side, for the RAM tier.
- **codebench**: the local task benchmark: each task is judged by tests the agent never sees.

## Status

- **working**: built, and a recorded test, selftest or measurement shows it doing its job; it may never have run with the real model.
- **partial**: built, but not measured, not run with the real model, or limited to part of the design. Recent additions such as the pty terminal, the web router and fetch connector, the sampler, the Vulkan prefix cache and the cold-expert kernels are here.
- **planned**: designed in a document, not built.
- **disabled**: built and switched off by default, because a measurement did not justify it or because it is lossy and not accepted yet.

## What this audit could not verify

- Nothing here was measured again. Figures cited in `docs/` were taken on one machine (RTX 3050 Laptop 4 GB, Linux) on earlier dates, and many recent changes were never measured on the model.
- The engine was not rebuilt and no test was run for this page; status comes from the code present and the checks the documents record. Component names and file lists were checked against `src/` and `docs/` on 2026-11-27; on 2026-12-07 only what changed since then was checked again.
- Whether the UIOE, the tool set, the grammar, the sampler or the index improve the real model's answers is unknown: no Qwen3.6 measurement of them is recorded.
- Specialization was judged from code and notes.
- Some older notes still carry stale status lines (for example the code-index design note and the embedding notes).
