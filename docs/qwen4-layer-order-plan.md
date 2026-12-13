# Qwen4 long prompt in layer order, with a per-layer expert arena

Written on 2026-12-13, on `main` at `938da62`. Design only: no engine code was changed, nothing was run, nothing was
measured for this file. All gains are estimates built from the counters already in `docs/handoff.md`. File and line
references are of `938da62`; the "dense chain in one queue" branch (in progress, from `main`) will shift them, so every
reference also names the function.

Target: Qwen4-35B-A3B, RTX 3050 Laptop 4 GB, context 4096, prompts above about 768 tokens. Machine facts used below
(startup lines in the handoff): 40 layers (30 DeltaNet, 10 attention), 256 experts per layer, 8 per token, 1.77 MB per
expert in card layout, 8 resident slots per layer (320 slots, 567 MB), 16 temporary slots (28 MB), up to 128 uploads
per layer-pass, pass of 256 tokens, residual of `R * d` = 8192 floats per token (8.4 MB per pass of 256), KV mirror of
4096 positions.

## 1. Summary

- Today the prompt loop is "for each pass of 256 tokens, for each layer". Every layer-pass meets a card that holds
  only 8 of the 256 experts of that layer, so every layer-pass uploads about 70 experts into temporary slots and
  leaves about 78 experts (the tail) to the CPU. On the long prompt that is 38 thousand uploads (68 GB over the bus)
  and 17 s of CPU cold experts per prompt (5.2 ms/token).
- The proposal: for prompts above a threshold the loop becomes "for each layer, for each pass". While a layer is being
  processed, the 320 resident slots of all layers (one arena) hold the experts of that layer only. All 256 fit
  (453 MB of 567 MB). Each expert is uploaded at most once per layer per prompt: at most 10,240 uploads (18.1 GB)
  whatever the prompt length, and the CPU only computes the tail in the first passes of each layer.
- Costs: the residual of all prompt tokens lives in RAM (109 MB for 3330 tokens) and goes up and down once per
  layer-pass (about +0.75 ms/token); the resident experts of generation are uploaded again at the end (about 0.2 s);
  some state that is advanced "per pass" today must be advanced "per layer" (section 3).
- Estimate (section 8): expert phase from about 5.2 to about 2.2 ms/token on the long prompt; net of the new costs,
  about 2.2 ms/token less, 60-65 tok/s -> about 70-80 tok/s. Not measured.
- The layer loop of `qn_layers_n` already takes `l0, l1`, and almost all sequential state is already per layer.
  Three things are not: the KV mirror watermark `q4g.kvn`, the n-gram history `q->hist`, and the resident-slot
  bookkeeping. The callers in `src/agent/` also feed long inputs in pieces of 256 tokens, which would hide every long
  prompt from the engine (section 4.6).
- Order of work: arena with no behaviour change (L1), layer-major loop as a pure reorder, byte-identical (L2), arena
  policy (L3), carry uploads (L4), callers and default (L5). L6 and L7 are optional follow-ups.

## 2. What changes, in one picture

Today (`q4_forward` -> `q4_batch` -> `qn_layers_n(m, 0, n_layers, ...)`), per pass p, per layer l:

    residual of pass p stays in bX (card) from layer 0 to layer 39
    dense chain D(l, p) -> router scores come down -> experts E(l, p): 8 residents of layer l,
    ~70 uploads into temporary slots (lost at the next layer), ~78 experts on the CPU

Layer order, per layer l, per pass p:

    arena reset at the start of layer l (no upload: the slot map is cleared)
    residual slice of pass p goes up to bX; D(l, p); router scores come down; E(l, p):
      experts already in the arena run there; new ones are uploaded into free arena slots and stay
      until the end of the layer; the CPU takes what the time rule leaves it (first passes only)
    residual slice of pass p comes down
    after layer 39: the resident experts of generation are uploaded again; loader released

Nothing changes for prompts below the threshold, for one-token generation, or for the CPU-only path.

## 3. State: what is per layer already and what is not

"Sequential in token order within a layer" is all the layer-major loop needs: layer l processes passes 0..P-1 in
order, so anything indexed by layer and advanced in token order sees exactly the same sequence as today.

| state | where | per layer today? | what layer order needs |
|---|---|---|---|
| DeltaNet state and conv ring on the card | `q4g.dn.st[li]`, `q4g.dn.ring[li]` (`q4g_dn_n`, `vk_qwen4exp.c:831`) | yes, one buffer pair per linear layer; ring slot = position & 3 | nothing |
| where the DeltaNet state lives | `q4g.loc` (`vk_qwen4exp.c:835`), `q4g_sync` | one flag for all layers | sync up once before the loop, at the prompt start position `P0` (all layers are at `P0` then: correct as it is) |
| next position of the card state | `q4g_pos` (`vk_qwen4exp.c:828`, set at `:874`) | one scalar | wrong in the middle of the loop (layers <= l are at `P0 + n`, the rest at `P0`); correct again at the end. `q4g_home` (`:921`) must die if called inside the loop |
| CPU KV cache | `qn_kv_put`, `L->kv_off` | yes | nothing |
| KV mirror on the card | `G->kc`, `G->vc` per attention layer, written by `qkv_post` | yes | nothing |
| **KV mirror watermark** | **`q4g.kvn`** (`vk_qwen4exp.c:973`, `:1064`, `:1078`, `:1087`, `:1192-1194`; `qwen4exp.c:1040`, `:1056`, `:1080`) | **no: one scalar, advanced only by the last attention layer (`alast`)** | per-layer view during the loop (4.3). Without it, pass p > 0 of every attention layer before `alast` re-uploads rows `[P0, pos0)` of all layers from the CPU cache (stale rows for later layers, requantized rows for this one) |
| indexer block sums and keys | `q->iacc[ia]`, `q->ikey[ia]` (`q4_att_keys_kv`, `qwen4exp.c:559`) | yes | nothing |
| lowest indexer key row rewritten by the CPU | `q4_ikdirty` (`qwen4exp.c:49`, `:578`) | global minimum | nothing (a minimum does not depend on order) |
| one-token indexer keys on the card | `q4g.ikup`, `G->ky` | consumed by `q4g_token` only | nothing |
| **n-gram history** | **`q->hist`** (read by `q4_ngram_ids`, `qwen4exp.c:314`; pushed at the end of `q4_batch`, `:1023-1026`) | **no: pushed after the whole layer loop of a pass** | push right after `q4_ple` of each pass, at layer `ple_l` (4.2) |
| n-gram conv window | `q->conv` (`q4_ple`, `qwen4exp.c:424`), card ring `q4g.pr` with `q4g.ploc`/`q4g.ppos` | one layer only (`ple_l`), token order | nothing (`q4_ple` already calls `q4g_ple_home`) |
| expert heat | `gx.heat[l][e]` (`vk_moe_n`, `vk_moe.c:644`) | yes | nothing: same values as pass order, so the `.heat` file does not change |
| **resident slots** | `gx.owner[l][v]`, `gx.stamp[l][v]`, `gx.slot[l*E+e].slot`, buffers `vk_sg[l]`/`vk_sd[l]` | yes logically; **the buffers are the thing being repurposed** | owner tables are kept untouched as "who must be resident for generation"; a separate per-layer map says what the arena holds during the loop (4.4); loader held (4.5) |
| loader queue | `gx.rq`, `loader_install` (`vk_dense.c:1954`), `expert_load` (`:1740`), `preload_feed` (`:1943`) | writes into `vk_sg[l]` at any `vk_moe_n` | must not write while the arena is repurposed: `gx.hold` |
| temporary-slot reader | `vk_trd`, `vkbm.th` (U staging regions), `vtp` | per `vk_moe_n` call | nothing; the staging lifetime rule still holds (4.4) |
| deferral of cold experts | `vk_defer_emit/done/out/post` (`vk_moe.c:135-140`, `vk_qwen4exp.c:1278-1283`), `q4g.yc` | one-token generation only, set and cleared inside `q4g_token` | nothing; `KATANA_MOE_DEFER` stays on; the prompt leaves nothing pending |
| residual of the pass | `q4g.bX` (`q4g_res_io`, `vk_qwen4exp.c:241`), CPU scratch `q4_scr(20)` in `q4_batch` | one pass at a time | all prompt tokens in RAM, slice up/down per layer-pass (4.1) |
| per-block card scratch | `vkqd.pre`, `q4g.bDNc`, `vkbm.xf`, `vkbm.meta` | valid inside one block of one pass | must not carry across a layer boundary (constraint on the one-queue branch, section 5) |
| snapshots bookkeeping | `kvt` (`forward.c`, `kvt_note`) | per `forward_seq` call | nothing |
| disk prefix | `q4_state_io` (`qwen4exp.c:1078`), `q4_state_home` | after the prompt | nothing: the end state is the same set of buffers |

## 4. Design

### 4.1 The loop and the residual

New function `q4_prompt_lo(m, toks, n, pos0)` in `src/engine/qwen4exp.c`, next to `q4_batch`:

    X = RAM store, n rows of R*d floats (109 MB at 3330 tokens, 134 MB at 4096)
    embed all n tokens into X                                   (the embedding block of q4_batch, :1011-1014)
    q4g_kv_up(m, q4g.kvn, pos0) if the mirror is behind; q4g.kvn = pos0
    gx.hold = 1; q4lo.on = 1
    for l in 0 .. n_layers-1:
        vk_lo_begin(l)                                          (clears the arena map; 4.4)
        for each pass (i, B) with the boundaries of q4_pass_len (4.7):
            q4lo.kv = pos0 + i
            if l == ple_l: q4_ple(m, toks + i, X_i, B); q4_hist_push(q, toks + i, B)      (CPU, on the RAM rows)
            q4g_res_io(X_i, B, 1)                               (slice up)
            qn_layers_n(m, l, l + 1, pos0 + i, B, X_i, toks + i, 1)
            q4g_res_io(X_i, B, 0)                               (slice down)
    vk_lo_end(m)                                                (residents of generation back; 4.5)
    q4lo.on = 0; gx.hold = 0; q4g.kvn = pos0 + n
    final mixer on the last row of X into m->x                  (q4_batch :1022)

- `qn_layers_n` (`forward.c:300`) is used as it is, one layer per call. Its statics are scratch. Two small edits:
  the n-gram block (`:318-323`) is skipped when `q4lo.on` (the caller did it on the RAM rows, saving the extra
  down/up of that layer), and `q4_layer_ahead` (`:316`) runs only on the first pass of a layer when `q4lo.on`.
- Cost of the residual trips: 2 x 8.4 MB per layer-pass, 40 layers: 672 MB per 256 tokens, 2.6 MB per token; at the
  measured 3.5 GB/s, 0.75 ms/token. L6 removes the CPU copies and the blocking read (not the bus traffic).
- `q4_dbg.x` (q4check, q4bdiff) keeps working: the copy at the end of `qn_layers_n` (`:378-381`) is indexed by
  `(pos0 + t, l)`.
- Chunks: `q4_forward` hands `q4_prompt_lo` at most 4096 tokens per call (134 MB of RAM); a longer prompt runs as
  consecutive layer-order chunks, with `vk_lo_end` only after the last one.

### 4.2 Decision in `q4_forward` and the n-gram history

`q4_forward` (`qwen4exp.c:1032`), before the pass loop (`:1049`): layer order is used for the remaining `n - i`
tokens when all of these hold, otherwise the loop of today runs.

- `n - i >= q4_lomin` (default 768; `KATANA_Q4_LAYMIN` sets it, tests use 1);
- bit `QO_LORD` of `KATANA_Q4_OPT` (new, `mm_n.c:10-12`, on by default once L5 lands; the existing way to A/B in
  `q4bench`);
- the card batch is complete: `gpb`, `q4g.bexp`, `q4g.bres` with `q4_res_card()` conditions, `q4g.bdn`,
  `q4g.bafull`, and `pos0 + n <= q4g.kcap` (the mirror covers the prompt);
- the arena exists (`gx.arena`, L1) and the experts of one layer have one size (`gx.bg[l]`, `gx.bd[l]` equal for
  all l);
- no observer that assumes token-major order: `layer_tap`, `route_tap`, `moe.trace`, `moe.cnt`, `KATANA_EXPLOG`.

`q4_hist_push(q, toks, B)` is the loop at `qwen4exp.c:1023-1026` made a function. Pass order calls it where it is
today; layer order calls it after `q4_ple` of each pass. Layers before `ple_l` do not read `q->hist`.

### 4.3 KV mirror watermark

`q4g.kvn` keeps its meaning ("every attention layer has rows `[0, kvn)` in the mirror") for `q4g_token`, the disk
prefix and `q4_forward`. Inside the loop the test is against the layer's own progress:

    static inline int q4g_kvn_at(void) { return q4lo.on ? q4lo.kv : q4g.kvn; }

- `q4g_att_full` (`vk_qwen4exp.c:973`) and `q4g_att_n` (`:1078`): `if (q4g_kvn_at() < pos0)`. In the loop it is never
  true (the caller uploaded `[kvn, P0)` once and the layer wrote its own rows).
- `:1064` and `:1087` (`if (l == q4g.alast) q4g.kvn = pos0 + B`) stay: `alast` is the last attention layer to run, so
  `kvn` walks from `P0` to `P0 + n` during that layer. `q4_prompt_lo` also sets it at the end.

### 4.4 The arena and the per-layer slot policy

**Arena (shared code, L1).** `gx` (`shards.c:194-218`) gains `KvkBuf ag, ad; size_t *og, *od; int arena, A, hold;`.
`vk_moe_init` (`vk_moe.c:14`, allocation at `:106-117`): when the model asked for it (`gx.arena` set by `q4g_setup`
before `vk_moe_init`, `vk_qwen4exp.c:524`) and all layers have the same `bg`/`bd`, it creates one buffer for the
gate/up pairs (`NL * S * bg`, 378 MB here) and one for the down matrices (189 MB); `vk_sg[l]`/`vk_sd[l]` become
copies of those two handles and `gx.og[l] = l * S * bg`, `gx.od[l] = l * S * bd`. Otherwise it allocates per layer as
today and `og`/`od` are zero. If the single allocation fails it falls back to per layer (no layer order, one log
line). The destroy path (`:116`) destroys the arena once.

All slot addressing goes through two helpers, `exp_wo_g(l, v)` and `exp_wo_d(l, v)` (word offset
`(og[l] + v * bg[l]) / 4`; 567 MB / 4 fits `uint32_t`):

| place | today | change |
|---|---|---|
| `vk_moe_ffn_x` meta, `vk_moe.c:212-214` | `hit_v[i] * (gx.bg[l] / 4)` | helpers |
| `vk_moe_n` residents, `vk_moe.c:767-770` | `v * (gx.bg[l] / 4)` | helpers |
| `vkq_moe_n`, `qwen35.c:1360-1361` | same | helpers (offset 0 for Qwen3.6) |
| `exp_write`, `vk_dense.c:1729` | `v * gx.bg[l]` | `gx.og[l] + v * gx.bg[l]` |
| host MoE, `vk_moe.c:800-823`, `:880-881` | own per-layer buffers | allocate `og`/`od` as zeros there; no other change |
| `vk_gemma4.c:63`, `shards.c:365`, `gx_host_layer` (`vk_moe.c:789`) | NULL tests | none |
| `gpu_suspend.c:10` | `gx`, `vk_sg`, `vk_sd` in the list | none (new fields are inside `gx`; Qwen4 is not suspendable) |

**Per-layer map.** New small struct next to `vkbm` (`vk_dense.c:331`):

    static struct {
        int on, l;          /* the arena holds experts of layer l only */
        int n, cap;         /* slots used in this layer; persistent slots available = min(gx.A, E) */
        int rem;            /* passes left in this layer after the current one */
        int *map;           /* [E]: arena slot of the expert in this layer, -1 = not uploaded */
        int ncar;           /* carry uploads of the current pass (L4) */
        long n_up, n_car, n_rel; double t_rel;      /* counters: uploads, carry uploads, residents reloaded and time */
    } vklo;

`vk_lo_begin(l)` sets `on = 1, l, n = 0` and fills `map` with -1. Nothing is uploaded or cleared on the card. Slots
are handed out in order (0, 1, 2, ...), so a slot index is always below E and `vkbm.cnt`/`vkbm.ofs` (allocated with
`E + VK_TMAX + 2` in `vkq_moen_build`, `qwen35.c:949-950`) need no resize.

**`vk_moe_n` with the layer policy** (`vk_moe.c:644`). One function for both orders; the differences sit behind
`vklo.on`:

- Routing loop (`:672-705`): heat decay and increment unchanged. Slot lookup is `vklo.map[e]` instead of
  `gx.slot[l*E+e].slot`. No stamps, no eviction candidate, no `loader_request`, no `loader_install` (`:669`). An
  expert with a slot becomes a hot pair of group `v = map[e]`; the others go to the cold list as today.
- Choice of uploads (`vk_tmp_pick`, `:618`): same time rule and same constants, with `U' = min(vk_tmp_u(),
  vklo.cap - vklo.n)`. Upload j of this pass takes staging region j and arena slot `a = vklo.n + j`; its meta group
  is `v = a` (today `v = gx.S + j`). `KATANA_VK_COLDMIN` keeps working (tests).
- Resident dispatch (`:767-770`): loop over `v < vklo.n` with buffers `gx.ag`/`gx.ad` and offsets `v * bg / 4`,
  `v * bd / 4` (base 0: the whole arena belongs to this layer).
- `vk_tmp_pump` (`:514`): the copy destination is `(gx.ag, a * bg)`, `(gx.ad, a * bd)` instead of `(vkbm.tg,
  (j % T) * tgb)`; `vk_moe_slot_run` (`:493`) already takes buffers and offsets. The fallback without the reader
  thread, `vk_moe_tmp_load` (`:368`), gains destination buffers and offsets as arguments.
- At the end of the call: `for j < ntmp: vklo.map[vkbm.tmpe[j]] = vklo.n + j; vklo.n += ntmp`.
- Arena full (`vklo.n == vklo.cap`, only when `gx.A < E`, for example a smaller budget or the tiny model): the
  remaining cold experts use the T temporary slots exactly as today (U uploads over T slots, group `v = cap + j`).
- Staging lifetime: region j is rewritten only by the next reader request, and that request is issued after the
  blocking read of the router scores of the next layer-pass, when the queue is empty. Unchanged rule, still true
  with the one-queue chain (that read is the one sync point it keeps).

**Carry uploads (L4).** With the rule above alone, an expert the CPU computed in pass p is uploaded in a later pass
only if the time rule picks it then, so the tail fades over several passes. To make "the CPU takes the tail only in
the first passes" true: after the dispatch uploads of the pass are chosen, the experts left to the CPU with
`pairs * vklo.rem >= 2` are appended to the reader request (most used first, total uploads of the pass still at
most U) and copied into arena slots **without a dispatch**; the CPU computes them in this pass, the arena serves
them from the next pass on. The rule depends only on the prompt (fixed constants, like `VK_UP_BPS`), so the same
prompt gives the same placement and the same output in every run. `vk_tmp_pump` gets a per-upload "no dispatch"
flag; carry copies go after the dispatch uploads in the queue.

### 4.5 Loader hold and the reload at the end

- `gx.hold = 1` during the loop: `loader_install` (`vk_dense.c:1954`), `expert_load` (`:1740`) and `preload_feed`
  (`:1943`) return at once. Requests already in flight finish into their RAM buffers and are installed after the
  release. `gx.owner`, `gx.stamp` and `gx.slot[].slot` are not touched by the loop.
- `vk_lo_end(m)`: `vklo.on = 0`; for every layer l and slot v with `gx.owner[l*S+v] >= 0`, the expert goes back to
  slot v of layer l: one reader request per layer when the pack exists (`vk_trd_start(l, S)` with the owners as the
  list, then `kvk_buf_copy` from the staging regions to `(gx.ag, og[l] + v * bg)`), otherwise warm blob or
  conversion through `exp_write`. 320 experts, 567 MB: about 0.16 s of bus at 3.5 GB/s plus the page-cache read,
  about 0.2 s. It ends with `kvk_wait` and `gx.hold = 0`.
- Generation after the prompt therefore starts with the same residents it would have after a pass-order prompt
  (in pass order the batch only fills free slots, `vk_moe.c:700`). Choosing the residents by heat at this point is
  L7.

### 4.6 Callers that cut the prompt in pieces

`agent_feed` (`src/agent/loop.c:10-29`) and `pfx_run` (`src/agent/prefix_cache.c:314-330`) call `forward_seq` in
pieces of 256 tokens to report progress. The engine would never see more than 256 tokens and layer order would never
start. Change: a progress hook in the engine, `void (*fwd_progress)(int done, int total)`, called by `q4_forward`
after each pass (pass order) or after each layer with `done = n * (l + 1) / n_layers` (layer order); the two callers
pass the whole input in one call when the model reports that it wants it (`fwd_whole(m)`: 1 for `q4e` with layer
order available, 0 otherwise, so every other model keeps the 256-token pieces) and print `FEED`/`PREP` from the
hook. `snap_feed` (`src/agent/snapshots.c:195-206`) cuts once at the last turn opening; no change.

### 4.7 Pass boundaries

Today a prompt whose length leaves one token over runs that token through the CPU batch (`q4_forward`, `:1052-1057`:
`cb` needs `B >= vk_batch_min()`), which brings the DeltaNet state home. Layer order cannot do that in the middle.
`q4_pass_len(left, bm)`: `bm` while `left > bm + 1`; when `left == bm + 1`, `bm - 1` (the last pass gets 2). Used by
both orders, so L2 can be compared byte for byte with pass order. For pass order this is a small change of its own
(first commit of L2), checked with `q4check`.

## 5. What this design assumes from the "dense chain in one queue" branch

Assumed done: per layer-pass the dense chain (mixer read, DeltaNet or attention, mixer write, FFN mixer read, router)
is queued without blocking reads and ends with one blocking read of the FFN input and the router scores; the expert
sum goes from `mo` to the residual on the card without a read.

Requirements on that code so that a layer is a callable unit:

1. An entry that runs layers `[l0, l1)` of one pass (the `qn_layers_n` signature, or the function that replaces it
   for the card path). Layer order always calls it with `l1 = l0 + 1`.
2. A clean cut at the layer boundary: only `bX` carries from one layer to the next. Anything the chain prepares for
   the next layer inside the previous one (a pre-transposed input, `vkqd.pre`, a next-layer norm) is either not done
   when `l + 1 == l1` or recomputed at layer entry.
3. The n-gram step and `q4_layer_ahead` stay skippable from outside (4.1).
4. The router read stays a blocking read before `vk_moe_n` routes (the staging rule of 4.4 depends on it).

With these, `q4_prompt_lo` only adds the residual slice up before the unit and the slice down after it. With the
chain queued, the slice down of pass p and the slice up plus dense chain of pass p + 1 can sit in the queue behind
the experts of pass p; the only place the main thread waits is the router read (L6).

## 6. Steps

Rules of the Qwen4 plans apply: engine work by one Fable agent and one Opus agent (build and review), one commit per
step, comments in Portuguese without accents, shared code generalized and not copied, every real-model run through
`tools/heavy.sh`, one at a time. A/B through `KATANA_Q4_OPT` bits in `q4bench`.

**L0. Counters (no behaviour change).** In `vk_moe_n`, under the existing batch statistics: per layer, a bitmap of
experts seen since the start of the `q4_forward` call; print in `q4g_batch_stats` (`vk_qwen4exp.c:782`) the number of
distinct experts per layer after pass 1, 2, 4 and at the end, and the uploads layer order would have made (first uses).
Under `KATANA_Q4_PROF=2`, the card time of the expert products of a layer-pass (a `kvk_wait` before and after the
resident dispatches). Verify: `qwen4exp_test.sh` green; `rawlogits 1024` byte-identical to `938da62`. One real run of
the long prompt gives the three numbers section 8 assumes (distinct experts per layer, product time, first-use count).

**L1. Arena, no behaviour change.** Section 4.4, first part: `gx.ag/ad/og/od/arena/A`, helpers, single allocation
for Qwen4, per-layer allocation for everything else. Verify: `sh build.sh`; `qwen4exp_test.sh` green with no edits to
its expected lines; Qwen4 `rawlogits 1024` byte-identical; `q4bdiff` exact 512 OK; Qwen3.6 `bdiff 512` OK and its
startup line unchanged; with `KATANA_Q4_VRAM_MB` small enough to fail the single allocation on the tiny model, the
fallback line appears and `q4check` is OK.

**L2. Layer-major loop as a pure reorder.** `q4_pass_len` first (own commit). Then `q4_prompt_lo`, `q4_hist_push`,
`q4lo`, `q4g_kvn_at`, the guard in `q4g_home`, the two edits in `qn_layers_n`, bit `QO_LORD`, `KATANA_Q4_LAYMIN`.
The slot policy is the one of today (8 residents of the layer, temporary slots, CPU tail), `gx.hold` is not needed
yet. Default threshold: off (no `KATANA_Q4_LAYMIN`, no layer order), because this step alone is slower by the
residual trips. Verify, all with `KATANA_Q4_LAYMIN=1`:
- tiny model: `q4check` OK in every card case of the script; a new stats line "ordem de camada: N tokens em P
  passadas por camada" present;
- byte identity against pass order (same binary, bit off): `rawlogits` checksum and top-8 on the tiny model and on
  the real model (1024 tokens); the disk prefix file written after the prompt identical byte for byte
  (`KATANA_CACHE_DIR`, `cmp` of the two files); 64 greedy tokens after the prompt identical. Condition for identity:
  resident slots full and no loader install pending (warm heat file, second prompt of the process), as in the
  existing byte-identity checks;
- `selftest --deep --tokens 96` with `KATANA_CACHE_DIR`: three "bit a bit: OK".

**L3. Arena policy.** `vklo`, `vk_lo_begin`, `vk_moe_n`/`vk_tmp_pick`/`vk_tmp_pump`/`vk_moe_tmp_load` changes,
`gx.hold`, `vk_lo_end`, second bit `QO_LARENA` (lets `q4bench` compare L2 against L3 in one process). Placement
changes, so the output is no longer byte-identical to pass order; it stays inside the card/CPU rounding difference.
Verify:
- tiny model, `KATANA_Q4_LAYMIN=1`: `q4check` OK (against the Python reference) in: default budget; `KATANA_EXPERT_MB=4`
  (arena smaller than E: the "arena full" branch); with and without the pack; `KATANA_VK_COLDT=2 KATANA_VK_COLDU=8
  KATANA_VK_COLDMIN=1 KATANA_Q4_SLG=1`. Counters required by the script: uploads into the arena > 0, "0 especialistas
  subidos duas vezes na mesma camada", residents reloaded = occupied slots;
- determinism: two runs of the same prompt, same `rawlogits` checksum;
- real model: `q4bdiff <Qwen4> docs/handoff.md 512` with `KATANA_BDIFF_EXACT=1 KATANA_MOE_DEFER=0 KATANA_Q4_BATCH=128
  KATANA_Q4_LAYMIN=1` (4 passes per layer) inside the bounds, 0 real indexer mismatches; `q4bench` argmax agreement
  on the 2718-token prompt;
- hand-over: prompt in layer order, 64 generated tokens, second prompt on top (layer order again), generation
  again: no "nao finitos", hit rate of the resident slots in generation equal to the pass-order run of the same
  script (same owners); `snaptest` on the tiny model with `KATANA_Q4_LAYMIN=1`.

**L4. Carry uploads.** Section 4.4, last part. Verify: tiny model case with `KATANA_VK_COLDU=8` and 4 passes: carry
uploads > 0, CPU pairs in the last pass of each layer = 0 when E fits; determinism; `q4bdiff` as in L3. Real model:
the counter "pares na CPU por passada da camada" falls to near zero after pass 2.

**L5. Callers, default, measurement.** `fwd_progress`, `fwd_whole`, `agent_feed`, `pfx_run`; default
`q4_lomin = 768`; desktop rebuilt. Measure with the method of the plan (S 404 tokens and L 3330 tokens, three
alternated warm rounds, load < 1, mains, heat restored): masks with and without `QO_LORD`; then prompts of 512, 768,
1024 and 1536 tokens to place the threshold. Because the placement changes, the default follows the owner's quality
rule: full codebench A/B (code, news, qa, web) with the bit on and off. Accept: L >= 70 tok/s and not below the
current build on any length at or above the threshold; S unchanged (it does not enter the path); generation
unchanged within 2%; codebench agreement.

**L6 (optional). No blocking residual trips; pipelining inside a layer.**
- Residual store in a host-visible buffer (`kvk_buf_create_host`, `vk/kvk.h:419`) with `kvk_buf_copy` up and down,
  queued, no `kvk_buf_read`. Precondition to check in `kvk.h`: the memory type must be host-cached, otherwise the
  CPU reads of the store (n-gram layer, final mixer, `q4_dbg`) are slow; and each CPU read of the store needs a
  `kvk_wait` first.
- In layer order `D(l, p+1)` does not depend on `E(l, p)` (only on the residual of pass p + 1 from layer l - 1 and
  on the layer-l state after `D(l, p)`). With a second set of per-pass buffers (`bX`, `bDNc`, `xf`, `meta`, about
  13 MB, the figure of P3 in `docs/qwen4-prompt-plan.md`) the dense chain of the next pass can be queued before the
  CPU finishes the cold experts of this one. This is the stagger of P3 without its cross-pass state ordering
  problem. Worth it only if L5 shows the card idle during the first passes of each layer.

**L7 (optional). Residents by heat at the reload.** `vk_lo_end` picks the S hottest experts of each layer instead
of the previous owners. Placement change in generation: codebench decides.

## 7. Qwen3.6 and Gemma 4

- They never enter the new path: the decision is inside `q4_forward`, and `gx.arena` is requested only by
  `q4g_setup`. Their slot buffers stay one per layer (large S on Qwen3.6 would make a single allocation above 1 GB,
  a fragmentation risk with no benefit there).
- Shared, with identical numbers for them: the offset helpers (offset 0), `vk_moe_n` (branches on `vklo.on`, always
  0), `vk_tmp_pump` and `vk_moe_tmp_load` (destination arguments equal to the values of today), `exp_write`.
  `fwd_whole` is 0 for them, so `agent_feed` and `pfx_run` behave as today.
- If layer order is wanted later for another MoE with a card batch, the pieces to reuse are `vklo`, `vk_lo_begin`,
  `vk_lo_end`, the hold, the progress hook and the arena; only the outer loop (`q4_prompt_lo`) is model code.
- Checks in L1 and L3: Qwen3.6 `bdiff 512` OK, startup line unchanged. No new Qwen3.6 or Gemma 4 measurements
  (owner rule: tests only on Qwen4); these two checks are the regression guard for shared code.

## 8. Gain account (long prompt, 3330 tokens, 14 passes)

Today, from the `938da62` handoff entry (`q4bench`, three prompts in the process, 9990 tokens): CPU cold experts 52 s
= **5.2 ms/token**; 115 thousand uploads = 38.3 thousand per prompt = 68 GB = 19 s of bus at 3.5 GB/s (5.8 ms/token of
card time, in parallel with the CPU); final read of the layer 16.2 s = 1.6 ms/token (the card finishing the queued
uploads after the CPU is done). Prompt at 60-65 tok/s = 15.4-16.7 ms/token.

Layer order:

| item | basis | ms/token |
|---|---|---|
| uploads | at most 256 x 40 = 10,240 x 1.77 MB = 18.1 GB = 5.2 s at 3.5 GB/s, fixed per prompt | 1.56 |
| CPU tail | first pass of each layer like today (about 40 ms per layer-pass), fading with L4; runs while the card uploads | 0.1-0.5, mostly hidden |
| expert products on the card | all 8 pairs per token on the card; not separated in any profile yet (L0) | 0.4-0.6 (assumed) |
| **expert phase** | | **about 2.2** (today 5.2, or 6.8 counting the final-read wait) |
| residual up and down | 2 x 8.4 MB x 40 layers per 256 tokens at 3.5 GB/s | +0.75 |
| reload of the residents | 567 MB, about 0.2 s per prompt | +0.06 |
| **net** | 5.2 - 2.2 - 0.75 - 0.06 | **about -2.2** (up to -3.8 if the final-read wait also goes) |

16.0 ms/token -> about 13.8 (72 tok/s); with the final-read wait gone, about 12.2 (82 tok/s). Bus traffic per prompt
falls from 68 GB to 18 GB + 9 GB of residual trips.

Threshold: the upload and CPU-tail cost of the first pass of a layer is the same as today; the saving comes from
passes 2 onward, and the fixed costs are 0.75 ms/token plus 0.2 s per prompt (0.26 ms/token at 768 tokens). With 3
passes the saving is expected to be about the size of the costs, hence 768 as the starting value; L5 measures it.

What the account does not know: how fast the set of distinct experts of a layer grows over the passes (if a layer
uses far fewer than 256 experts in a prompt, uploads are below 1.56 ms/token); the product time on the card; whether
3.5 GB/s holds when residual trips and expert uploads share the bus. L0 answers the first two without building
anything else.

## 9. Risks

| risk | consequence | guard |
|---|---|---|
| loader or `expert_load` writes into the arena during the loop | wrong experts silently | `gx.hold` checked in the three functions; tiny test with the loader on and free slots at start |
| `q4g.kvn` handled wrong | mirror rows overwritten from the CPU cache, extra uploads, output drift | `q4g_kvn_at`; L2 byte identity catches it (the CPU cache may be q8 or fp16) |
| `q4g_home` or a prefix save in the middle of the loop | DeltaNet state read back at the wrong position | `die` in `q4g_home` when `q4lo.on`; nothing calls it there today |
| a single 378 MB allocation fails on a fragmented card | no layer order | fallback to per-layer buffers, log line |
| the process is interrupted in the middle of a layer-order prompt | layers are at different positions; the state cannot be resumed or rolled back without a snapshot | no cancel point exists inside `forward_seq` today; if one is added, it must restore from a snapshot or restart the prompt |
| the output differs from pass order (placement) | quality | `q4bdiff` at 512 tokens (the bound is not usable past about 3000 tokens, see handoff), argmax agreement, full codebench A/B before the default |
| threshold too low | prompts of 500-1000 tokens slower | measured in L5; `KATANA_Q4_LAYMIN` |
| progress reports per layer, not per 256 tokens | first progress line after 1/40 of the prompt time (about 1.2 s on the long prompt) | acceptable; the hook reports `done` in token units so the UI protocol is unchanged |
| RAM for the residual | 134 MB per 4096 tokens | chunks of at most 4096 tokens per `q4_prompt_lo` call |
| one-queue branch carries per-pass scratch across layers | wrong input at layer entry | requirement 2 of section 5; L2 byte identity |
| reload makes the first generated token later | about 0.2 s after a prompt of tens of seconds | counter `vklo.t_rel`; L7 or an overlap with the head if it shows |
| staging region rewritten before its copy ran | wrong expert bytes | unchanged rule (request only after the blocking router read); carry copies are queued before that read |
| pass-boundary rule changes pass order for lengths `k * 256 + 1` | different bytes on those prompts | own commit, `q4check`; it also removes a CPU fallback of today |

## 10. Relation to the other plans

- Replaces P3 (two staggered passes) of `docs/qwen4-prompt-plan.md` for prompts above the threshold: the tail that P3
  hides under the dense chain mostly disappears here. P3 stays the candidate for prompts below the threshold; L6 is
  its layer-order form.
- P4 (dense chain) and the one-queue branch are independent of this and add up: after layer order the dense chain
  (about 7 ms/token in the 2026-12-12 profile) is the largest part of the prompt time.
- Lowering `VK_UP_BPS` to the effective rate (next lead of the `938da62` entry) still matters for the first pass of
  each layer and for prompts below the threshold.
