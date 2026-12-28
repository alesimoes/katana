# Qwen4 prompt speed on the 4 GB card: where the batch time goes and the design of W9

Written on 2026-12-12, on `main` at `f27cfb4` (W0, W1, W2, W3 and W5 of `docs/qwen4-beats-qwen3-plan.md` merged).
Design only: no engine code was changed. This file replaces the W9 paragraph of that plan.

Goal: Qwen4-35B-A3B reads the prompt at >= 74.8 tok/s on the short prompt and >= 65.0 tok/s on the long one
(criterion (b) of the plan, RTX 3050 Laptop 4 GB, context 4096). Today it reads at 50-52 tok/s on both.

## 1. Summary

- The premise "59-71% of the expert pairs go to the CPU" is no longer true. After W2 (64 temporary slots) **13% of the
  pairs run on the CPU**, 63% in temporary slots and 24% in the 8 resident slots.
- Those 13% still cost 39% of the prompt time (8.2 of 20.9 ms/token), because they are the tail: experts used by 1 to 6
  tokens of the pass. They cost 196 us per pair, where the plan measured 79 us when the CPU had 65% of the pairs.
- **The card sits idle during that CPU work.** For Qwen4 the cold experts are computed in one call
  (`vk_moe_cold_fn` = `q4g_cold_n`), so the temporary slots that the reader thread finishes meanwhile are only
  submitted after the CPU is done. That serial tail is 4.3-4.6 ms/token (21% of the prompt time). Qwen3.6 does not have
  it: its cold experts run in 16-token blocks with a pump between blocks.
- The dense part (mixers, DeltaNet, attention, router; card busy, CPU idle) is 7.3 ms/token. The attention layers
  alone are 3.2 ms/token (83 ms per attention layer per pass of 256).
- Best bet, in order: **P1** pump the temporary slots while the CPU computes (small change, measured ceiling 60 tok/s);
  **P2** split the cold experts between CPU and card by estimated time instead of a fixed pair threshold (estimate
  63-68 tok/s); **P3** the staggered passes of W9, built on the P1 mechanism (estimate 72-85 tok/s); **P4** trims of
  the dense chain, which become the limit once P3 is in.
- P1 + P2 are expected to reach the long-prompt bar (65.0) with little margin. The short-prompt bar (74.8) needs P3.
  Nothing here was measured after a change; all gains are estimates from one profile.

## 2. Measurement (2026-12-12)

One run, the only real-model run of this design. Binary built from a copy of `f27cfb4` in
`/mnt/dados/scratch-claude/w9prof/` with timers added around each phase of the layer loop and of `vk_moe_n` (the patch
script is `patch_w9prof.py` in that folder; nothing of it is in the repository).

`KATANA_CTX=4096 tools/heavy.sh katana q4bench <Qwen4> L.txt 3352 8 8191 8191 1`, where `L.txt` is the first 11,000
bytes of `docs/knowledge.md` (the long prompt of the plan; `q4bench` tokenizes it to 3330 tokens). Mains power, 1-minute
load 0.86 before the run, shard pack present, heat file restored afterwards. The process reads the prompt three times
(warm-up, A, B, all with the same options); the timers cover A and B: 6660 tokens, 28 passes (26 of 256 tokens, 2 of
2). "Per layer-pass" below means one layer of a 256-token pass (ms/token x 256 / 40).

Limits of this measurement:

- One run. Prompt 49.95 (warm-up), 47.82 and 47.90 tok/s; the handoff has 50.0-51.4 on the same prompt with `katana chat`
  and no shard pack. Estimates below are on the scale of this run (47.9 tok/s = 20.86 ms/token).
- The page cache was full (0 GB free, 54 GB of cache). After the run, `mincore` showed 16.7 of 28.0 GB of the second
  GGUF part, 11.7 of 18.1 GB of the shard pack and 13.2 GB of Qwen3.6 in memory. Some cold-expert reads may have gone
  to the disk; the run has no counter for it (see step 0).
- The timers are wall time on the main thread. Card work is charged to the blocking read that waits for it.

Startup: 8 resident slots, 64 temporary slots (108 MB), KV mirror of 3477 positions (136 MB), head on the card, pass
of 256, 3571 MB.

### 2.1 Where the 20.86 ms/token go

| phase | s (2 prompts) | ms/token | share | ms per layer-pass of 256 |
|---|---|---|---|---|
| n-grams (layer 1) and read-ahead | 2.82 | 0.42 | 2.0% | 2.7 |
| mixer read, attention/DeltaNet side | 7.28 | 1.09 | 5.2% | 7.0 |
| DeltaNet block (30 layers) | 7.21 | 1.08 | 5.2% | 9.2 per DeltaNet layer |
| attention block (10 layers) | 21.57 | 3.24 | 15.5% | 83 per attention layer |
| mixer write (queued) | 0.28 | 0.04 | 0.2% | 0.3 |
| mixer read, FFN side | 7.84 | 1.18 | 5.6% | 7.5 |
| router product (own round trip) | 3.49 | 0.52 | 2.5% | 3.4 |
| MoE: FFN input uploaded again, wait | 0.96 | 0.15 | 0.7% | 0.9 |
| MoE: routing and slot choice (CPU) | 2.11 | 0.32 | 1.5% | 2.0 |
| **MoE: cold experts on the CPU** | **54.69** | **8.21** | **39.4%** | **52.6** |
| **MoE: temporary slots submitted after the CPU** (`vk_tmp_pump(1)`) | 15.44 | 2.32 | 11.1% | 14.8 |
| MoE: cold sum upload | 1.87 | 0.28 | 1.3% | 1.8 |
| **MoE: final read (waiting for the card)** | 13.10 | 1.97 | 9.4% | 12.6 |
| MoE: transpose on the CPU | 0.27 | 0.04 | 0.2% | 0.3 |
| total | 138.94 | 20.86 | | 133.5 |

Grouped: dense chain 7.30 ms/token (35%), cold experts on the CPU 8.21 (39%), card expert work done after the CPU
4.3-4.6 (21%), routing and n-grams 0.74 (4%).

### 2.2 Expert pairs

| kind | pairs | share | per layer-pass of 256 |
|---|---|---|---|
| resident slots (8) | 510,328 | 23.9% | 490 |
| temporary slots (64) | 1,342,881 | 63.0% | 1290 in 58.5 uploads (22 pairs per upload) |
| CPU | 277,991 | 13.0% | 267 |

- CPU: 54.60 s for 277,991 pairs = **196 us per pair**. On 2026-12-11, with 65% of the pairs on the CPU, it was 79 us.
  Every CPU expert now has fewer than 7 pairs in the pass (`vk_tmp_cmin` gives 7 for a 1.77 MB expert), and the cost of
  opening the 1.77 MB of weights is paid per expert, not per pair. How many distinct experts the 267 pairs are was not
  counted. Not separated in this run: the per-expert cost, page-cache misses, and the reader thread running at the same
  time.
- Temporary slots: the reader thread was never waited for (`espera da leitura das temporarias 0.00 s`). All 58 reads
  of a layer-pass were finished before the main thread asked for them, which means they sat ready while the CPU
  computed.
- The card work submitted after the CPU (`pump` 15.44 + cold sum 1.87 + final read 13.10 = 30.4 s) is 0.50 ms per
  upload. 1.77 MB in 0.50 ms is 3.5 GB/s, the upload bandwidth already measured for Qwen3.6 (3.2-3.8 GB/s). The
  temporary slots are bound by the upload, not by the products.

### 2.3 Why the card waits (read in the code)

> Update 2026-12-12: fixed by P1 (commit after `c3ee049`). `q4_exp_pairs` now runs in slices (up to 64 pairs or
> `KATANA_Q4_SLG` groups, default 12) and calls `vk_tmp_pump(0)` between them; the paragraph below describes the code
> before P1.

`vk_moe_cold_cpu` (`src/engine/vk_moe.c`) has two forms. The shared one (Qwen3.6, Gemma 4) walks the cold pairs in
blocks of `GPU_BMAX` tokens and calls `vk_tmp_pump(0)` between blocks, so slots already read are copied and dispatched
while the CPU computes. The form with `vk_moe_cold_fn` set (Qwen4: `q4g_cold_n` -> `q4_exp_pairs`) calls
`vk_tmp_pump(0)` once, a few microseconds after the reader was started, then computes all cold pairs in one call. Per
layer-pass: the card finishes the resident slots, then has nothing to do for most of the 52.6 ms; afterwards
`vk_tmp_pump(1)` submits about 58 slots (it blocks when the ring of 8 submissions in `vk/kvk.h` wraps) and the final
read waits for them: 29.2 ms.

The other serial part is structural: the dense chain of layer l+1 needs the MoE output of layer l, so the CPU is idle
during the dense chain (47 ms per layer-pass) and the card is idle for whatever the CPU needs beyond the card's own
expert work. That is what W9 removes.

Sync points per layer today (each is a blocking read or wait, plus a CPU transpose of 2 MB): mixer read (block input
comes down), DeltaNet or attention output (comes down, goes up again as `bY`), mixer read of the FFN side (comes down),
router scores (own round trip through `ln_mul`), FFN input uploaded again into `vkbm.xf` followed by `kvk_wait`, MoE
sum read (comes down, goes up again as `bY`). Qwen3.6 has one read per layer (FFN input and router scores together)
and its residual never leaves the card. The round trips themselves are cheap here (under 1 ms/token in total); they
matter for P3 because each one is a point where the two sides must meet.

## 3. Packages

Rules of the main plan apply: shared code is generalized, not copied; no switch that only restores old behaviour (a
new bit of `KATANA_Q4_OPT` is the existing way to A/B a part of the batch in `q4bench`); comments in Portuguese without
accents; one commit per step; built by one agent, reviewed by another (engine work: Fable and Opus).

### Step 0. Counters (before anything else)

- `q4g_batch_stats` prints, from `vkbm`: distinct cold experts on the CPU and their pair histogram (1, 2, 3-4, 5-6,
  7+), time of `vk_tmp_pump(1)`, time of the final read, and the major page faults of the process during the batch
  (`getrusage`, `ru_majflt`).
- The phase timers of section 2.1 as a permanent profile under `KATANA_Q4_PROF` (today the card batch charges
  everything to "experts gate/up"; the DeltaNet and attention blocks of the card path have no timer).
- Inside `q4g_att_full`, one timer per part under `KATANA_Q4_PROF=2` with a `kvk_wait` after each (projections and
  `qkv_post`, block keys on the CPU, indexer, core, output product, KV rows read back). This is the split of the 3.24
  ms/token that this design does not have.
- Files: `src/engine/vk_qwen4exp.c`, `src/engine/vk_moe.c`, `src/engine/qwen4exp.c`, `src/engine/forward.c`.
- Probes with no code change, to run once the counters exist (one at a time, idle machine): `KATANA_VK_COLDMIN=3`, 4
  and 5 (more of the tail in temporary slots), `KATANA_VK_COLDT=96` and 128 (takes VRAM from the KV mirror),
  `KATANA_Q4_BATCH=512` (halves the distinct experts per token; needs about 55 MB of batch buffers, so the loader may
  fall back to 256: check the startup line).

### P1. Pump the temporary slots while the CPU computes the cold experts

- **Goal.** The copies and dispatches of the temporary slots run on the card during the CPU cold experts, as they do
  for Qwen3.6. Same arithmetic, same placement, bit-identical output.
- **Design.** `q4_exp_pairs` processes the expert groups in slices (biggest groups first, as today; a slice closes at
  about 64 pairs or 12 groups) and runs gate/up, activation and down per slice. Between slices the main thread calls a
  yield hook. The weighted sum over the pairs stays one loop at the end, in the pair order of today, so the output
  bytes do not change. `vk_moe_cold_cpu` passes `vk_tmp_pump(0)` as the hook (the cold function gains one argument;
  `q4g_cold_n` forwards it). All Vulkan calls stay on the main thread (`kvk` is not thread-safe).
- **Second reader thread** only if the new counter shows the main thread waiting for reads (the reader must now deliver
  104 MB within about 29 ms instead of 53).
- **Files.** `src/engine/qwen4exp.c` (`q4_exp_pairs`), `src/engine/vk_moe.c` (`vk_moe_cold_cpu`, the hook type),
  `src/engine/vk_qwen4exp.c` (`q4g_cold_n`).
- **Gain.** The 30.4 s of card work after the CPU (4.57 ms/token) can hide under the 54.7 s of CPU work. Ceiling: 20.86
  -> 16.3 ms/token (61 tok/s). Estimate 57-60 tok/s: the pump has the granularity of a slice, and the uploads now
  compete with the CPU kernels for memory traffic.
- **Risk.** Low. The slices change the thread-pool job sizes (many small `pool_for` calls); keep a slice above about
  2 ms of work.
- **Tests.** `rawlogits` of 1024 tokens byte-identical to `f27cfb4` (checksum in the W3 handoff entry: 5515425.033386);
  `qwen4exp_test.sh`; `q4bdiff <Qwen4> docs/handoff.md 512` with `KATANA_BDIFF_EXACT=1 KATANA_MOE_DEFER=0`.
- **Accept.** Output byte-identical; `vk_tmp_pump(1)` plus final read under 1 ms/token on the long prompt; prompt
  >= 56 tok/s (L, three alternated rounds against `f27cfb4`).

### P2. Split the cold experts between CPU and card by estimated time

- **Goal.** CPU and card finish the expert phase of a layer-pass at the same time. Today the split is a pair
  threshold (`VK_TMP_RB`, 7 pairs for these experts) that assumes the CPU cost is per pair; measured, the cost of a
  tail expert is mostly per expert on both sides (about 0.5 ms to upload, and 196 us per pair on the CPU at 1-6 pairs
  per expert).
- **Design.** In `vk_moe_n`, after routing: sort the cold experts by pair count (already done), then give temporary
  slots from the top while `card_ms(n + 1) <= cpu_ms(rest)`, with `card_ms(n) = base + up * n` and
  `cpu_ms = ce * experts + cp * pairs`. `up`, `ce` and `cp` are compiled constants taken from the step 0 counters on
  this machine (not measured at run time: the same prompt must give the same placement in every run, the rule
  `VK_TMP_RB` already follows). `base` is 0 here and becomes the dense time of the other pass in P3.
  `KATANA_VK_COLDMIN` keeps fixing a threshold for tests.
- **More than T uploads per layer-pass** (only if the probes with `KATANA_VK_COLDT=96/128` show a gain): the host
  staging area gets up to `VK_TMAX` regions while the VRAM keeps T slots; upload i uses region i and slot i mod T. The
  command order makes the slot reuse safe; the staging region is the part that must not be rewritten before its copy
  ran.
- **Files.** `src/engine/vk_moe.c` (`vk_tmp_cmin` becomes the split rule; shared with Qwen3.6, whose defaults must be
  re-checked), `src/engine/qwen35.c` (`vkq_tmps`, staging size).
- **Gain.** Model with about 100 distinct CPU experts per layer-pass (assumption, to be replaced by the counter): the
  expert phase goes from 52.6 ms (after P1) to about 41 ms per layer-pass; 63-68 tok/s on L.
- **Risk.** Medium-low. Placement changes, so the output changes within the card/CPU rounding difference (not
  byte-identical; inside the `q4bdiff` bounds). Qwen3.6 shares the rule.
- **Tests.** `q4bdiff` exact pass; `q4bench` argmax agreement (65/65 on the 2718-token prompt of the plan); `bdiff` on
  Qwen3.6; two runs of the same prompt give the same `rawlogits` checksum.
- **Accept.** Expert phase (CPU cold time and card expert time, from the counters) within 15% of each other on the
  long prompt; prompt >= 62 tok/s on L; Qwen3.6 prompt not slower than before (three alternated rounds).

### P3 (W9). Two passes in flight, staggered by one phase

- **Goal.** The CPU computes the cold experts of pass A while the card runs the dense chain of pass B, and the other
  way round. Per-product arithmetic unchanged.
- **Two full passes, not two halves.** Splitting a pass of 256 in two halves the tokens per expert, which makes the
  tail (the expensive part, section 2.2) larger. The stagger keeps passes of 256 and has two of them in flight: A =
  tokens [p, p+256), B = [p+256, p+512). A prompt between 257 and 512 tokens is split in two equal passes; a prompt
  that fits one pass runs as today.
- **Schedule.** `D(X, l)` = dense chain of pass X at layer l up to the FFN input and router scores; `E(X, l)` =
  expert work of X at layer l.

  | step | card queue | CPU |
  |---|---|---|
  | 1 | `D(A, l)` | waits (first layer only) |
  | 2 | resident and temporary slots of `E(A, l)`, then `D(B, l)` | routes A, cold experts of A, pumps A's slots |
  | 3 | cold sum of A, residual write of A; slots of `E(B, l)`, then `D(A, l+1)` | reads `D(B, l)`, routes B, cold experts of B, pumps B's slots |
  | 4 | cold sum of B, residual write of B; slots of `E(A, l+1)`, then `D(B, l+1)` | reads `D(A, l+1)`, ... |

  Each step ends with the blocking read of the other pass's FFN input and router scores (one `kvk_buf_readv`). After
  that read the queue is empty, which is where `loader_install` runs and where the reader thread may reuse the staging
  regions (the rule `vk_trd` has today).
- **State order.** Everything sequential in token order is written A before B at each layer, because `D(A, l)` is
  always queued before `D(B, l)`: DeltaNet state and convolution ring (`q4g.dn.st/ring`), KV mirror and CPU KV cache,
  block keys of the indexer (`iacc`, `ikey`), heat and slot stamps (routing of A before routing of B). The n-gram
  history (`q->hist`) is updated today after the layer loop; it has to move to right after the n-gram step of each
  pass.
- **The dense chain must be one queued run.** Changes inside `D`:
  1. DeltaNet layers: alpha/beta read the block input from the card (`bXb` is already [B][d]) instead of an upload;
     the `ssm_out` output goes to the mixer write through `q4g_tr` on the card instead of a read and an upload. The
     block input is not read at all on these layers.
  2. Router: batched product on the card queued with the FFN mixer read; scores and FFN input come down in one read.
  3. MoE input: `vkbm.xf` takes the transposed FFN input the card already has (`q4g_tr`), no upload and no
     `kvk_wait`.
  4. MoE output: the sum goes from `mo` to the residual on the card (`q4g_tr` + `q4hc` mode 3), no read. Only when the
     shared expert of the layer is on the card (all 40 layers here); otherwise the layer runs unstaggered.
  5. Attention layers: the block keys need a CPU step in the middle (`ik` product, mean, norm, RoPE of complete
     blocks). First version: the chain is queued up to `qkv_post` and the `ik` product; the P1 yield hook polls the
     card (new `kvk_idle()`: fence status, never waits) and, when that part is done, does the key step and queues the
     rest (indexer, core, output, mixer write, FFN mixer read, router). Later version: block keys in a small shader.
  6. N-grams (layer 1): the residual of the pass comes down, `q4_ple` runs, it goes up. Both passes meet here; this
     layer is not overlapped (0.42 ms/token today).
- **Per-pass buffers.** On the card: residual `bX` (8.4 MB at 256), the FFN-side inject (`bDNc`, 0.3 MB), `xf`
  (2.1 MB), `meta`; about 13 MB for the second pass, taken from the KV mirror share. On the CPU: FFN input rows, router
  scores, pair lists, cold sum. Everything else is transient inside one queued run and stays shared.
- **Code shape.** `vk_moe_n` is split into `vk_moe_route` (routing, slot choice, reader start), `vk_moe_queue`
  (meta, shared expert, resident slots, flush), the cold call with the hook, and `vk_moe_finish` (last pump, cold sum,
  scatter), over a context struct that holds what is per pass today in `vkbm` and `vtp`. `vk_moe_n` becomes the four
  calls in a row, so Qwen3.6, Gemma 4 and Granite keep their path. The layer loop of the staggered form lives in
  `vk_qwen4exp.c` (`q4g_layers_2`), not in `qn_layers_n`: it is card-only and has a different control flow.
  `q4_forward` uses it when two passes are available and the bit `QO_STAG` of `KATANA_Q4_OPT` is set (on by default,
  like the other batch bits).
- **Split rule.** P2's rule with `base` = estimated dense time of the other pass, so fewer temporary slots and more
  CPU experts than without the stagger (the CPU has slack: about 8.5 ms/token of work against 12 on the card).
- **Later, separate step:** temporary slots uploaded for A at layer l stay for B at the same layer (B runs right
  after A), so B only uploads what A did not. Changes placement; decide with the counters.
- **Files.** `src/engine/vk_moe.c`, `src/engine/vk_qwen4exp.c`, `src/engine/qwen4exp.c` (`q4_forward`, `q4_batch`,
  `q4_ple` history), `vk/kvk.h` (`kvk_idle`), `src/engine/mm_n.c` (the option bit).
- **Gain.** Card-bound: dense 7.3 + card experts 4.6 + n-grams 0.4 + meeting points 0.5-1.0 = 12.8-13.3 ms/token,
  75-78 tok/s on L with today's split; moving tail experts to the CPU's slack gives up to about 11 ms/token. Estimate
  72-85 tok/s on L. On S (373 tokens: two passes of 186-187) the tail is larger; estimate 65-80. Low to medium
  confidence.
- **Risk.** High. Order of card state across two passes; hidden waits (`kvk_buf_write_q` waits for the card when the
  64 MB staging area fills; the submission ring of 8 blocks when it wraps); prefix save/restore and the hand-over to
  one-token generation after a staggered prompt; the attention hook.
- **Tests.** With the same pass boundaries and P2's rule fixed by `KATANA_VK_COLDMIN`, staggered and unstaggered
  (`KATANA_Q4_OPT` without the bit) must give byte-identical `rawlogits`: every product, slot and sum is the same,
  only the interleaving differs. `q4check` on the tiny model with a pass size that gives 2, 3 and 5 passes (odd
  counts: the last pass runs alone); `q4bdiff` exact pass; `q4bench` with `KATANA_CACHE_DIR` (prefix); prompt followed
  by generation and a second prompt on top (state hand-over); `isel_diff` stays 0.
- **Accept.** Byte-identical to the unstaggered path in the test above; prompt >= 65.0 on L and >= 74.8 on S (three
  alternated warm rounds, method of the plan section 1); generation unchanged within 2%.

### P3 item 5 / P4, done on 2026-12-27: the batch attention layer without round trips in the middle

Items 1-4 of the list above went in on 2026-12-13 without the two-pass stagger. Item 5 is in `src/engine/vk_q4att.c`,
bit `QO_ACH = 16384` of `KATANA_Q4_OPT` (on in the default mask; without the bit the path is the previous one).
**Not run on the real model, nothing measured.**

Before, an attention layer of the batch that ran whole on the card still had three waits besides the FFN read: the
block input came down (`Xb`, 2 MB at 256 tokens); the `ik` product of the indexer ran on the CPU from it (or, for a
matrix in the batched q4mv registry, uploaded the same input again and read the result); and the new KV rows were read
at the end, with the card idle while the CPU converted them. Now:

- The block input stays on the card (`q4g_ach_ok`, called by `q4g_hcr_n`). Matrices of the batched product read the
  transposed copy the mixer leaves in the product input, as before. Matrices of the q4mv read `bXb` on the card and
  their output is transposed there (`q4g_ach_mv`).
- One small read is left in the middle: the `ik` output, `[B][ihd]` (128 KB at 256 tokens). The block keys are still
  closed on the CPU by the same code (`q4_ik_acc`: sum, mean, norm, RoPE). The shader form of the plan ("later
  version") was not done: it would change the key arithmetic.
- The new rows of the KV mirror are copied on the card to `bK`/`bV` (free after `qkv_post`) and come down in the FFN
  read of the same layer (`kvk_buf_readv` in `q4g_hcr_n`), with no wait of their own. This part does not depend on the
  first one: it applies whenever the attention output goes to the mixer on the card.

What changes in the arithmetic: nothing for matrices the batch already computed on the card (same kernel, same input).
An indexer matrix that the batch computed on the CPU moves to the q4mv of the card, using the copy the one-token sparse
attention already has in VRAM (`q4g.l[l].iq`/`ik`). On Qwen4 that is `ik` (128 x 2048, BF16); `iq` (512 rows) was
already in the batched product. The last bits of that output change (other summation order), and with them the last
bits of the block keys; the chosen positions change only on a near tie of the block top-k. The layer keeps the previous
path when q/k/v would run on the CPU, when the one-token copy of `ik`/`iq` is not in VRAM, when the indexer runs on the
CPU, and under `q4bdiff`/`q4check` state capture (which needs `Xb`).

Counters: line "cadeia da atencao" of `q4g_batch_stats` (layer-passes without the input read, how many of them moved
`ik` from the CPU to the card, layer-passes with the KV rows in the FFN read).

Checked on the tiny models only (`tools/tinymodel/qwen4exp_test.sh`, all cases pass): logits byte-identical to the
build without this change and to the bit off, in the `--mm` shapes and in a width-128 one (`--dim 128`,
`KATANA_Q4_MVROWS=128`), the only tiny shape where the attention output goes through the batched product while the
mixers stay in the q4mv, as on Qwen4; that case is in the test script and requires the first and third counters above zero and no row read apart. On
the tiny model the `ik` move from the CPU to the card did not change any logit; on the real model it may change the
last bits, as described above.

Independent review (2026-12-28). No path skips the FFN read that brings the pending KV rows down, and nothing reads
those rows of the CPU cache before it (`q4g_kv_up` only takes rows below the batch start; prefix save runs after the
batch). The conditions of `q4g_ach_ok` still match `q4g_att_full` after the vision merge: an image only changes the angle
rows (`q4g_angles`), and the block keys take their position from the same `q4_rope`. One fix: with a specialization
adapter (`W->lr`) the one-token copy (mode 3) is refused, as `q4g_xfind` already does, because the batched q4mv does
not add the adapter (no adapter targets `iq`/`ik` today). The test script gained `--ihd 64` (`iq` in the batched product
and `ik` in the q4mv, the Qwen4 combination), `--ihd 128` (`ik` in the batched product too, which overwrites the
borrowed `bXb`), an image in the width-128 shape, and a prefix save/restore that reads the KV rows back from the CPU
cache (checked against a build that drops those rows: 0 of 4 tokens equal, 4 of 4 with the real one). Mode 2 of the keys cannot happen today: `iq`/`ik` are never in the q4mv registry. `q4bdiff` cannot check this path
(state capture turns it off): on the real model compare with `q4bench ... 16383 32767`.

Left of P4, no design yet: the mixer reads (2.27 ms/token in the 12-12 profile) and what the attention split of
12-13 shows after the core fix (projections and `qkv_post`, indexer `iq` + `att_isel`).

### P4. Dense chain (after the step 0 split of the attention time)

After P3 the card is the limit and the dense chain is 60% of its work. Known items: the attention layers (3.24
ms/token, not split yet); the mixer reads (2.27 ms/token; `down` after W5 is at 2.15 ms per token in one-token form,
the batched form was not measured alone); the router round trip (0.52). No design until step 0 gives the split.
Qwen3.6's dense part is about 2.5 ms/token on the same card, Qwen4's 7.3: the mixers and the sparse attention are the
difference, and they are the reason Qwen4 at 13% CPU pairs is still slower than Qwen3.6 at 12%.

## 4. Alternatives looked at

| idea | finding | decision |
|---|---|---|
| Order experts by use | Already done: temporary slots take the most used cold experts first, `q4_exp_pairs` runs the biggest groups first. | nothing to do |
| Prefetch temporary slots of the next layer from a router prediction | The reader is not the limit (0.00 s waited) and the upload needs the card, which is busy with the dense chain. With P3 the exact form of this idea is keeping A's slots for B. | folded into P3 (later step) |
| Sequential reads of the shard pack | Reads come from the page cache and were never waited for. Matters only for the first prompt after boot. | not now |
| Compress the upload | Experts are Q4_K (4.5 bits) already in card layout; an entropy coder would need a decoder on the card for under 10%. | no |
| Passes of 512 tokens | Halves the distinct experts per token at no code cost, but needs about 55 MB that today hold KV mirror positions (3477 -> about 2100, below the long prompt). | probe in step 0 |
| More resident slots | No VRAM left (0 MB after the mirror); needs the lossy copies of W8. | owner decision, as in the plan |
| One copy of the expert bytes | The GGUF (CPU cold experts) and the shard pack (slots) hold the same 17-18 GB twice in the page cache, next to the 11.5 GB n-gram table; the cache was full in this run. | measure with the page-fault counter first |

## 5. Order and expected numbers

| state | long prompt, tok/s | basis |
|---|---|---|
| today (`f27cfb4`) | 47.9 (this run); 50.0-51.4 (handoff) | measured |
| + P1 | 57-60 | ceiling 61 from the measured serial card time |
| + P2 | 63-68 | model; depends on the distinct-expert count |
| + P3 | 72-85 | model; card-bound at 12.8-13.3 ms/token before rebalancing |
| bar | 65.0 (L), 74.8 (S) | plan section 5 |

1. Step 0 (counters, probes): half a day, plus one measuring session.
2. P1: small, exact, independent of the rest. Do it first.
3. P2: after the step 0 numbers; shared rule, so Qwen3.6 is re-measured.
4. P3: only after P1 and P2 are measured. It reuses P1's hook and P2's rule. The long-prompt bar may already be met
   without it; the short-prompt bar is not expected to be.
5. P4: after P3, from the attention split.

Each step ends with the measurement of the plan's method (S and L, three alternated warm rounds, heat restored, idle
machine, mains power), through `tools/heavy.sh`, one process at a time.

## 6. Open questions

- How many distinct experts the CPU tail is per layer-pass, and how much of the 196 us per pair is page faults. Step 0
  answers both; P2's estimate depends on the first.
- Whether the short prompt behaves like the long one. This design measured only L; the handoff has S and L within 2%
  of each other today.
- The 3.24 ms/token of the attention layers has no breakdown.
- The Qwen3.6 bar after W0 (it reads at 102-108 tok/s with the corrected budget) is outside the reach of every
  estimate here; that stays the owner decision 3 of the main plan.
