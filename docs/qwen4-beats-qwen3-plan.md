# Qwen4-35B-A3B better than Qwen3.6-35B-A3B on the 4 GB card: baseline, diagnosis, plan

Written on 2026-12-11. Owner goal of the same day: deliver Qwen4-35B-A3B (`qwen4exp`) better than the
Qwen3.6-35B-A3B (`qwen35moe`) used until now, on this machine (RTX 3050 Laptop 4 GB, 61.5 GB RAM, 16 threads,
Linux, Vulkan). "Better" means all three:

- (a) one-token generation tok/s >= Qwen3.6;
- (b) prompt-reading tok/s >= Qwen3.6;
- (c) quality >= Qwen3.6 on the codebench subset, and every default that changes the output decided by the
  codebench A/B (task-level agreement, not per-token KL).

This file has the baseline measured today, where the time goes (from the measurements, not from guesses), the work
packages in order, and the numeric acceptance criteria. Design only: no engine code was changed.

## 1. Baseline (2026-12-11, `main` at `d8f1f54`, binary of 18:17)

**Method** (the one of `comparisons.md` section 21, tightened). `katana chat <model> @prompt N 0` (greedy),
`KATANA_CTX=4096`, both models with the card in use, every process through `tools/heavy.sh`, one at a time. Before each
run: mains power checked (`/sys/class/power_supply/A*/online` = 1), 1-minute load below 1.0 (the script waits for it),
and the model's `.ktn.heat` restored from a snapshot taken before the first run (both models have one now). Models
alternate; each round runs a model twice in a row. After round 1 both models stay in the page cache (22 GB + the
touched part of 33 GB fit in 61 GB), so only the very first run of each model has cold pages; it is listed and left
out of the medians.

- Short prompt (S): the `mdhtml` codebench instruction plus the file stub; 360 tokens on Qwen3.6, 373 on Qwen4;
  200 generated tokens.
- Long prompt (L): the first 11,000 bytes of `docs/knowledge.md`; 3340 / 3352 tokens; 100 generated tokens (the
  generation runs past position 3340, the regime of an agent session).

| run (prompt tok/s / generation tok/s) | Qwen3.6 | Qwen4 |
|---|---|---|
| S round 1 | 30.2 / 23.6 (cold pages), 71.4 / 34.8 | 26.1 / 19.1 (cold pages), 24.9 / 19.4 |
| S round 2 | 74.7 / 36.2, 74.6 / 35.4 | 24.7 / 19.2, 24.9 / 19.2 |
| S round 3 | 74.5 / 36.1, 74.8 / 36.1 | 24.5 / 19.0, 25.0 / 19.3 |
| S extra warm runs | 73.8 / 35.6, 74.7 / 36.1 | 24.7 / 19.2, 25.1 / 18.8, 24.8 / 19.2, 26.1 / 19.2 |
| **S median (warm)** | **74.6 / 36.1** | **24.9 / 19.2** |
| L round 1 | 61.7 / 29.0, 65.0 / 29.8 | 21.5 / 14.4, 22.1 / 14.4 |
| L round 2 | 64.5 / 29.6, 64.9 / 29.7 | 22.0 / 14.3, 22.2 / 14.2 |
| **L median** | **64.7 / 29.65** | **22.0 / 14.3** |

Qwen4 today is 3.0x slower reading the prompt and 1.9x (S) to 2.1x (L) slower generating. Run-to-run spread on the
idle machine is under 2% for both models (the 5.0-12.0 tok/s spread of section 21 was machine load).

`katana q4bench <Qwen4> docs/handoff.md 2718 64 255 8191 2` (old CPU batch against the whole card batch, same process):
prompt 24.1 / 23.0 tok/s (CPU batch) against 26.6 / 26.4 (card batch); generation 14.1-14.3 tok/s; greedy argmax
63/65 and 65/65. All the card-batch work of 2026-12-11 is worth about +12% on this card as it runs today; the reason
is in 2.1 and 2.3. With `KATANA_VRAM_PCT=88` the same command gives 24.3 against 46.4 tok/s (+91%), generation 14.4
against 19.9, argmax 65/65, and 53% of the expert pairs on the CPU (461,852 of 869,760).

Quality, reused from `comparisons.md` section 21 (2026-12-09, 19 of 132 codebench tasks): Qwen3.6 16/19, Qwen4 16/19
(15/18 against 16/18 without the `news-selic` setup artifact). In that run Qwen3.6 had cold-expert deferral on (its
default) and Qwen4 had it off (its default). Not rerun today.

One run is excluded as contaminated: `KATANA_MOE_DEFER=1` on the long prompt gave 9.9 / 2.6 tok/s because another
project's C++ build started on the machine during it (load 16, CPU at 95 C). Measuring stopped until the load was
back under 1 (22:01) and the rest was taken then, one run each unless said (tables in 2.1 and 2.3). That other job
kept compiling single files now and then, so the second batch is noisier than the three rounds above.

### Per-token profiles (generation)

Qwen3.6, short prompt, `KATANA_VK_GENPROF=1`, 200 tokens, 27.05 ms/token:

| part | ms/token |
|---|---|
| waiting for the card at the per-layer read | 7.91 |
| cold experts on the CPU (55% of the expert uses; overlapped with the card by the deferral) | 15.31 |
| output head (on the card) | 2.47 |
| router top-k, command recording, rest | 1.37 |

Qwen4, `KATANA_Q4_PROF=1` (the "mixer read" line is the wait for the card: mixers, DeltaNet, attention, router):

| part | S, 50.9 ms/token | L, 67.3 ms/token |
|---|---|---|
| waiting for the card ("mixer read") | 20.64 | 18.58 |
| routed experts (cold ones on the CPU: 0.353 / 0.386 ms per layer, 69-71% of the uses) | 14.91 | 16.24 |
| output head on the CPU | 12.86 | 12.67 |
| n-grams (residual down, CPU, residual up) | 2.09 | 2.34 |
| attention: projections + read | 0.09 | 3.30 |
| attention: keys | 0.24 | 0.77 |
| attention: sparse core on the CPU | 0.00 (dense regime, on the card) | 13.42 |

`katana q4gpu` (card time alone for one token, 40 layers, best of 8; no CPU work, no experts, no head): 17.5 ms.
Mixers 7.2 ms (rms 0.45, **down 4.64**, activation 0.14, up 1.66, mix 0.16, write 0.15), DeltaNet 7.2 ms (qkv 3.16,
z 1.65, alpha/beta 0.25, step 0.53, out 1.63), attention products 1.84, router 0.57, 60 reads 0.58.

### Prompt profile (Qwen4)

`KATANA_Q4_PROF=1`, both prompts: the routed experts are 93-99% of the profiled time (the expert lines are counted
twice by nested timers, so the percentages are an upper bound; everything else adds up to under 5 ms/token).
Counters of the `q4bench` run (5436 tokens in 86 passes of 64): 717,579 expert pairs on the card (41%; 329,381 of them
through 5 temporary slots), 1,021,941 on the CPU (59%). In the L run 71% of the expert uses ran on the CPU and took
about 98 of the 152 s (129 us per pair); Qwen3.6 on its L run had 52% on the CPU, about 43 of 51 s (77 us per pair).

## 2. Diagnosis

### 2.1 The VRAM budget is 70% of the card instead of 88% (both models)

`vk/kvk.h` sets `unified_memory` when any memory type is both `DEVICE_LOCAL` and `HOST_VISIBLE` on a heap over 1 GB.
The NVIDIA driver exposes exactly such a type on the 4096 MB heap (type 5: heap 0, flags 0x7; checked with a small
probe), so the discrete RTX 3050 is treated as a phone: `gpu_budget()` uses 70% (2867 MB) instead of the Linux
default of 88% (3604 MB). The flag is as old as the Vulkan layer; the 70% rule that reads it came with the Galaxy A56 safety change
(`1e459cd`, 2026-11-28). `nvidia-smi`
during the runs: 2871 MiB (Qwen3.6) and 2898-2900 MiB (Qwen4) of 4096 MiB; the driver's own heap budget was 3757 MB.
**737 MB of VRAM were unused in every run since then.**

What the missing 737 MB cost Qwen4 (Qwen3.6 loses less: its dense part is 1910 MB with the head included, Qwen4's is
2277 MB without the head):

- the output head (547 MB, Q8_0) does not fit next to the 8 minimum slots, so it runs on the CPU: 12.7-12.9 ms
  per token, which is the RAM bandwidth (540 MB read per token, about 42 GB/s);
- the card batch is 64 tokens instead of 256 (the residual buffers only fit at 64) and has 5 temporary slots: with
  512 pairs per layer-pass spread over 256 experts, few cold experts reach the 7 pairs that pay for a
  temporary slot (`vk_tmp_cmin`), so 59-71% of the pairs go to the CPU, mostly in groups of 1-2;
- the KV mirror stops at 2052 positions, so past that the one-token attention core runs on the CPU (13.4 ms/token).

Probe with no code change, `KATANA_VRAM_PCT=88` (what the fix gives), 2 interleaved repetitions, warm:

| Qwen4 variant (prompt / generation tok/s) | S rep 1 | S rep 2 | L |
|---|---|---|---|
| default | 24.8 / 19.2 | 26.1 / 19.2 | 22.0 / 14.3 (median above) |
| `KATANA_MOE_DEFER=1` | 25.3 / 22.1 | 24.7 / 22.1 | contaminated, dropped |
| `KATANA_VRAM_PCT=88` | 40.9 / 23.6 | 39.4 / 24.2 | not measured |
| `KATANA_VRAM_PCT=88 KATANA_MOE_DEFER=1` | 40.5 / 28.2 | 40.1 / 28.1 | 41.1 / 22.1 |

With 88% the loader prints `orcamento: 1170 MB livres ...: vagas minimas, projecao e o resto em vagas`, 9 slots, the
head on the card, batch of 256, 9 temporary slots, 3570 MB used; no allocation error in 6 runs. The same two switches
take Qwen4 from 19.2 to 28.1 tok/s generating (+46%) and from 24.9 to 40.3 tok/s reading (+62%) on the short prompt,
and from 14.3 to 22.1 and 22.0 to 41.1 on the long one.

The same probe on Qwen3.6 (15 slots instead of 8, 3579 MB): S 108.0 / 35.2 tok/s, L 102.4 / 29.2 (one more S run gave
52.1 / 33.7 and is taken as disturbed). **Its generation does not move (36.1 -> 35.2, 29.65 -> 29.2); its prompt goes
from 74.6 to 108 and from 64.7 to 102.** So W0 alone moves the prompt bar if "Qwen3.6" means Qwen3.6 on the fixed
binary; see section 5 and owner decision 3.

At the context the agent uses (`KATANA_CTX=131072`, today's binary, L prompt, two alternated rounds):

| `KATANA_CTX=131072`, L prompt | prompt tok/s | generation tok/s | setup |
|---|---|---|---|
| Qwen3.6 | 106.5, 88.8 | 29.4, 26.9 | KV cache does not fit on the card: attention on the CPU, 8 slots, **56 temporary slots** |
| Qwen4 | 30.8, 32.6 | 14.0, 14.1 | 8 slots, head on the CPU, batch of 128, mirror of 2052 positions |
| Qwen4, `KATANA_VRAM_PCT=88 KATANA_MOE_DEFER=1` | 30.7 | 19.8 | 11 slots, head on the card, batch of 256, **0 temporary slots** |

Qwen3.6 reads the same prompt at 65 tok/s with 16 temporary slots (context 4096, KV on the card) and at 89-107 with
56 (context 131072, KV on the CPU): the temporary slots, not the attention placement, decide its prompt speed. The
Qwen4 budget rule ends with 0 temporary slots in the agent configuration even with the corrected budget.

### 2.2 Generation: Qwen4 is Qwen3.6 plus four things

The two files have the same backbone, tensor by tensor: 30 DeltaNet layers (qkv+gate 12288x2048 and `ssm_out`, Q8_0),
10 attention layers (Q8_0), router F32, shared expert Q8_0, 256 experts of 512 (8 active). Qwen4 adds:

| extra of Qwen4 | size | cost per generated token today |
|---|---|---|
| residual mixers (4 per layer, 8192 wide, rank 256; attention side Q8_0, FFN side BF16) | 340M weights, 530 MB of VRAM | 7.2 ms of card time; `down` alone 4.64 ms |
| output head Q8_0 instead of Q6_K | 547 MB against 417 MB | 12.9 ms on the CPU (2.5 ms on the card for Qwen3.6) |
| n-grams (PLE) at layer 1 | 11.5 GB table on disk, 21M weights of projections | 2.1-2.3 ms (CPU) plus one extra blocking round trip, and it blocks the deferral at layer 0 |
| sparse attention (indexer + top-k 2048) | - | 0.3 ms below position 2052; 17.5 ms above it (core on the CPU, 3 round trips per attention layer) |

Plus one switch: cold-expert deferral is on by default for Qwen3.6 and **off for Qwen4** (`q4g.defer` needs
`KATANA_MOE_DEFER=1`; the code comment says "until the codebench A/B decides"). The section 21 comparison and today's
baseline therefore compare an exact Qwen4 against a deferring Qwen3.6. Measured: +15% alone, +16-19% on top of the
corrected budget.

Facts that shape the plan:

- **The CPU cold experts are at the RAM bandwidth.** A cold expert is 1.77 MB of weights; 5.5 cold experts x 40
  layers = 390-420 MB per token in 14-15 ms, about 28 GB/s, on both models (65 us per pair). A better kernel will
  not help; only fewer cold experts (more slots) or overlapping them with the card (deferral) does.
- **The card products are at the card's memory bandwidth too**: DeltaNet qkv reads 566 MB in 3.16 ms (179 GB/s), z
  and out 283 MB in 1.65 ms (171 GB/s). The exception is the mixer `down` (260 rows x 8192 columns, through `q4mv`
  with one subgroup per row): 266 MB in 4.64 ms, 57 GB/s. Only 260 x 32 lanes are active; the kernel is the limit,
  not the memory.
- With the head on the card and the deferral on, the long-prompt profile becomes 39.8 ms/token: waiting for the card
  8.9, experts (cold on the CPU, overlapped) 17.3, attention 11.2 (projections + read 3.0, keys 0.8, core 7.5: with the mirror
  covering the context it goes through `att_sel`, one upload and one blocking read per layer, after the CPU indexer),
  n-grams 2.35. The attention path of the sparse
  regime and the n-grams are then 34% of the token.
- Only 28 of the 40 layers defer: the 10 layers before an attention layer do not (the deferral hook only knows the
  DeltaNet mixer), layer 0 does not (layer 1 reads the residual for the n-grams), and the last layer has no next one.

### 2.3 Prompt: experts, then overlap

With the corrected budget (L run): 41.1 tok/s = 24.3 ms/token; 64.8% of the expert uses still run on the CPU and take
about 55 of the 81.6 s (79 us per pair, the same cost per pair as Qwen3.6's 77 us, so at a batch of 256 the Qwen4
cold kernel is as good as the shared one). What remains outside the cold experts is 7.9 ms/token for Qwen4 against
2.5 ms/token for Qwen3.6: the mixers, the sparse attention, the per-block residual download, and the temporary-slot
uploads, which on Qwen4 are converted from the GGUF on the main thread because Qwen4 has no shard pack
(`<model>.ktn/Lnnn.exps.bin`; Qwen3.6 has one and reads its temporary slots on the reader thread).

Two things are left on the table:

- **Temporary slots.** The Qwen4 budget gives temporary slots only the remainder after whole resident slots (9 with
  the corrected budget; Qwen3.6 has 16 today and had 56 on 2026-12-04, when it read 1442 tokens at 95-103 tok/s). A
  resident slot costs 67.5 MB and serves one expert in each of the 40 layers; a temporary slot costs 1.7 MB and
  serves the most used cold expert of the current layer-pass. For the prompt, 67.5 MB of temporary slots (40 of them)
  are worth far more than one resident slot.
- **The card is idle while the CPU computes the cold experts, and the CPU is idle while the card computes the dense
  part.** Generation solves this with the deferral (lossy). The batch can solve it exactly, by running two
  half-batches staggered by one phase (package W9).

### 2.4 Levers considered and left out

- **CUDA** (owner exception allows it): `src/engine/cu_*.c` is a 700-line runtime for the image models; an LLM path
  would be a second backend for every kernel of `qwen4exp`. The only measurement on this card (`comparisons.md`,
  FLUX.2 klein) is 1.14-1.27x over Vulkan in exact mode, and the Vulkan products here already run at 170-180 GB/s of
  a card whose memory is nominally about 190 GB/s. Not planned.
- **Speculative / multi-token decoding.** Qwen4's n-gram table is an input embedding (hashed trigram -> 128-dim
  rows), not a predictor, so it gives no draft. Prompt-lookup drafts were measured (1.17x only on whole-file
  reproduction) and removed on 2026-12-08. Reopening it is an owner decision; it is not needed for this goal.
- **Certified head shortlist**: measured useless on this head (`optimization-roadmap.md` 7.2, removed).
- **Faster CPU kernel for the cold experts**: at the RAM bandwidth (2.2).
- **Lower-bit expert copies in VRAM** (more slots): the experts are already Q4_K (4.5 bits); a 3-bit copy is a new
  lossy format for +30% slots. Not planned.

## 3. Work packages

Rules for all of them: reuse or generalize the shared code (`vk_moe.c`, `mm_n.c`, `qwen35.c` helpers), no switch that
only restores old behaviour, comments in Portuguese without accents, one commit per step. Engine work is built by one
agent and reviewed by another that did not see the design. Checks that exist and must stay green:
`tools/tinymodel/qwen4exp_test.sh` (26 lines), `katana q4bdiff <Qwen4> docs/handoff.md 512` with
`KATANA_BDIFF_EXACT=1`, `katana bdiff <Qwen3.6> docs/handoff.md 512 64`, `katana selftest`. Gains marked "measured"
come from the probes of section 2; the others are estimates and say so.

### W0. VRAM budget of a discrete card (shared; do first)

- **Goal.** `gpu_budget()` returns 88% on the RTX 3050 again; the unified-memory rule (70% + `mem_guard`) applies
  only to integrated devices.
- **Files.** `vk/kvk.h` (the `unified_memory` loop near line 800: require `deviceType` not discrete), nothing else
  expected; re-read `gpu_budget`/`mem_guard` (`cpu_kernels.c`) and `shards.c:381` (`!gpu.unified`) for consequences.
- **Check.** Startup lines: Qwen4 `orcamento: ~1170 MB livres ... vagas minimas, projecao e o resto em vagas`, batch of
  256, about 3570 MB; `nvidia-smi` about 3.6 GB; the tests above; one long agent session (30 min) without a Vulkan
  allocation error (the comment in `gpu_budget` records an error at 92% on Linux; 88% is the tested default). With
  the desktop open the existing `vram_cap` rule still shrinks the budget.
- **Risk.** Low. Qwen3.6 changes too (bigger cache), so from here on "Qwen3.6 as used until now" means the numbers of
  section 1 (or the `d8f1f54` binary).
- **Gain (measured by `KATANA_VRAM_PCT=88`).** Qwen4 S: prompt 24.9 -> 40.2 tok/s, generation 19.2 -> 23.9.

### W1. Cold-expert deferral on by default for Qwen4 (output changes; owner rule applies)

- **Goal.** `q4g.defer` follows the same default as `qwen35moe` (on; `KATANA_MOE_DEFER=0` is the exact mode).
- **Files.** `src/engine/vk_qwen4exp.c` (the `q4g.defer` line and its comment).
- **Check.** `qwen4exp_test.sh` runs the exact mode where it compares with the reference (set `KATANA_MOE_DEFER=0`
  in the cases that compare logits). Quality: codebench A/B on Qwen4, default against `--env KATANA_MOE_DEFER=0`,
  the same task list as the Qwen3.6 decision of 2026-12-07; accept when there is no shown task-level loss (exact
  sign test p >= 0.05 and the solved difference inside the A/A spread recorded there, 29 x 26 of 41).
- **Risk.** Quality, unknown until the A/B. The drift study of 2026-12-05 says most of the drift comes from the
  DeltaNet layers; Qwen4 has the same 30.
- **Gain (measured).** With W0: generation 23.9 -> 28.1 tok/s (S), 22.1 on L.

### W2. VRAM policy of Qwen4 after W0, and the missing counters

- **Goal.** Spend the 1170 MB where they pay: (1) reserve temporary slots before resident slots beyond the minimum
  (start with 64; measure 32/64/96/128 with `KATANA_VK_COLDT`, which already forces the count); (2) the KV mirror
  always in fp16 (today it copies the CPU cache format, fp32: 84 MB per 2052 positions) and sized by what is left
  (`kcap` = as many positions as fit after head, minimum slots and temporary slots, not "all of the context or
  2052"); (3) `q4g_batch_stats` prints the `vkbm` counters that `KATANA_QN_PROF` prints for `qwen35moe` (wait,
  routing, cold time, temporary-slot read wait, pairs by kind), so the next decisions have data.
- **Files.** `src/engine/vk_qwen4exp.c` (`q4g_setup` budget block, `q4g_kv_up_l`, `q4g_batch_stats`); the `_kv16`
  shader variants already exist.
- **Check.** Tests above; `q4bdiff` with the exact pass (the fp16 mirror must keep the card inside the existing
  bounds); the budget line shows the split.
- **Risk.** Low. Fewer resident slots would slow generation: keep the minimum of 8 and the head.
- **Gain (measured with `KATANA_VK_COLDT`, on top of 88% + deferral, no shard pack).** 9 temporary slots: 40.3 / 28.1
  (S), 41.1 / 22.1 (L). 48 temporary slots (8 resident, head on the card): 48.7 / 27.3 (S), 47.5 / 22.3 (L). 96
  temporary slots (the forced count pushed the head back to the CPU and left 14 resident slots): 52.0 / 21.6 (S),
  52.2 / 18.4 (L). So: +16-20% of prompt for 48 temporary slots at no cost in generation, diminishing after that, and
  the head on the card is worth more to generation than 6 more resident slots. At `KATANA_CTX=131072` the rule goes
  from 0 temporary slots to the same policy (not measured).

### W3. Shard pack for Qwen4

- **Goal.** `katana pack` writes `<model>.ktn/Lnnn.exps.bin` for Qwen4 (the packer already has the `attn_gated`
  branch that only packs experts), `katana prepare` does it for `qwen4exp` as it does for `qwen35moe`, and the loader
  prints `especialistas de 40 camadas direto dos shards`. Temporary slots are then read by the reader thread and
  uploaded without conversion on the main thread.
- **Files.** `src/engine/qtest.c` (`pack`), `src/engine/prepare.c`, `src/engine/shards.c` only if the three-part
  GGUF needs it (identity and size of a split model). About 18 GB on disk.
- **Check.** `katana verify`; `qwen4exp_test.sh`; `q4bdiff`; prompt tok/s before and after with W2's counters.
- **Risk.** Low (the path is the one Qwen3.6 uses every day).
- **Gain.** Unknown; the best evidence is Qwen3.6, which has the pack and goes from 65 to 89-107 tok/s with 56
  temporary slots, where Qwen4 without the pack goes from 41 to 48 with 48. How much of that difference is the
  pack and how much is Qwen4's extra dense work is what W2's counters will say.

### W5. Mixer `down` on the card: a row is split over the whole workgroup

- **Goal.** `down` (260 x 8192, 80 products per token) at the bandwidth of the other products: 4.64 -> about 1.5
  ms/token of card time.
- **Approach.** New mode of `q4mv.comp` for wide matrices with few rows: one workgroup per row; its 8 subgroups each
  take one eighth of the columns (reads stay sequential inside a subgroup, the property the current shader comment
  measured), `subgroupAdd`, partial sums in shared memory, one write. Same formats (Q8_0, BF16, F32), same
  one-token and batched (`y` = token) forms. Chosen by shape in `q4g_mat` (rows < 512 and columns >= 2048); the
  router (256 x 2048) can use it as well.
- **Files.** `vk/shaders/q4mv.comp` (+ generated headers through `vk/shaders/gen.sh`), `src/engine/vk_qwen4exp.c`
  (`q4g_mat`, `q4g_mv`, `q4g_mv_n`, `q4g_test`).
- **Check.** `q4g_test` (random weights against the dequantized row, every format, both modes); `qwen4exp_test.sh`;
  `katana q4gpu` before and after; `q4bdiff`.
- **Risk.** Low; float sum order changes inside a row (tolerance tests, not bit equality).
- **Gain.** Estimate: 3 ms of card time per token (half in the serial part of each layer, half in the part the
  deferral overlaps); also in the prompt (the batched `q4mv`).

### W6. N-grams on the card in one-token generation

- **Goal.** No residual download/upload at layer 1 and no CPU work in the middle of the token; layer 0 can defer.
- **Approach.** Split `q4_ple`: the token-only part (n-gram ids, table rows, `K = pkey e`, `V = pval e`, key norm)
  depends only on the last tokens, so it runs on the CPU while the card does layer 0, and uploads `kn` (R*d floats)
  and `V` (d). The residual part moves to a small shader (`q4ple.comp`): per branch, rms of X, gate
  `sigmoid(sign * sqrt(|kn.qn| / sqrt(d)))`, `G = gate * V`, the conv over the window of the last `(pk-1)*ng` entries
  and `x += G + silu(conv)`. The conv window (9 x R*d floats) lives on the card next to the DeltaNet state and moves
  with it (`q4g_sync` / `q4g_home`, the `q4g.loc` rule); the batch path stays on the CPU.
- **Files.** `vk/shaders/q4ple.comp` (new), `src/engine/vk_qwen4exp.c` (`q4g_token`, `q4g_sync`, `q4g_home`, the
  `nx` deferral test), `src/engine/qwen4exp.c` (`q4_ple` split in two functions used by both paths).
- **Check.** `q4check` on the tiny model compares the state after every layer with the Python reference (layer 1 is
  the n-gram layer); prompt in batch followed by generation and the other way round (state hand-over); disk prefix
  save/restore (`q4bench` with `KATANA_CACHE_DIR`).
- **Risk.** Medium (state in two places).
- **Gain.** 2.1-2.3 ms/token measured on the CPU part, plus one blocking round trip and the deferral of layer 0
  (estimate 0.3-0.5 ms).

### W7. One-token attention whole on the card in the sparse regime, and deferral into attention layers

- **Goal.** Past the dense regime (position >= 2052) an attention layer costs what it costs below it; the 10 layers
  before an attention layer defer their cold experts like the others.
- **Approach.** Reuse the batch path with B = 1: `q4g_att_full` already does q/k/v, norm, RoPE, KV-mirror write
  (`qkv_post`), indexer top-k (`att_isel`), core (`att_sel`) and output on the card; the CPU only keeps the block
  keys (few rows, from the k that comes down with the regular per-layer read, as the dense-regime path does) and its
  own KV cache copy. Then give `q4g_defer_emit` an attention form (mixer read + this chain), valid when the layer is
  whole on the card and the mirror covers the position. Depends on W2 (fp16 mirror sized by the budget). Past the
  mirror the CPU core stays, as today.
- **Files.** `src/engine/vk_qwen4exp.c` (`q4g_token` attention branch, `q4g_defer_emit`, `q4g_att_full` for B = 1),
  `src/engine/qwen4exp.c` (block-key upkeep shared by both paths).
- **Check.** `q4check` (tiny model, positions past the budget: the 200-token cases), `q4bdiff`; 64 greedy tokens
  after a 2718-token prompt against the CPU path with `KATANA_MOE_DEFER=0` (same argmax as before the change);
  indexer positions against the CPU selection (the `isel_diff` counter must stay 0).
- **Risk.** Medium. Deferring into attention is the semantics Qwen3.6 already has when its attention is on the card
  (`qwen35.c`, `vk_qn_forward_1`); it is still part of the W1 A/B.
- **Gain.** Estimate on L: attention 11.2 -> about 2 ms/token; 10 more deferring layers about 2-3 ms/token on S
  and L.

### W9. Prompt: two half-batches staggered by one phase (exact overlap of card and CPU)

Redesigned on 2026-12-12 from a profile of the batch after W0-W5: see `docs/qwen4-prompt-plan.md` (two cheaper steps
first, then two full passes in flight instead of two halves). The text below is the original outline.

- **Goal.** In the prompt the card computes the dense part of one half-batch while the CPU computes the cold experts
  of the other half, with the same arithmetic as today.
- **Approach.** A pass of 2P tokens becomes halves A and B. Per layer: dense(A) -> route A, queue A's hot and
  temporary experts **and dense(B)**, flush, CPU cold experts of A -> route B, queue B's experts **and dense(A) of
  the next layer** (it needs MoE(A), already complete), flush, CPU cold experts of B. Every state that is
  sequential in the token order (DeltaNet state, KV cache and mirror, n-gram window, block keys) is still written A
  before B at each layer. Wall time per token goes from "card dense + cold experts" towards the larger of the two.
- **Files.** `src/engine/qwen4exp.c` (`q4_batch` / the shared `qn_layers_n` loop), `src/engine/vk_qwen4exp.c` (batch
  buffers per half), `src/engine/vk_moe.c` (`vk_moe_n` split in "queue" and "finish").
- **Check.** `q4bdiff` with the exact pass (same bounds), `q4check`, `q4bench` argmax agreement; the staggered and
  the plain card batch must agree within the tolerance of the existing cases.
- **Risk.** High (ordering of card state; every CPU sync point inside the dense chain breaks the overlap: block
  keys at attention layers, n-grams at layer 1). Build only after W2/W3 are measured and the prompt criterion is
  still not met.
- **Gain.** Estimate: with the L numbers after W0 (cold 16.4 ms/token, rest 7.9) from 24.3 to about 17-18 ms/token;
  after W2/W3 (48-55 tok/s, 18-21 ms/token) to about 13-15 ms/token (65-80 tok/s). Lowest-confidence number in this
  plan.

### W4. One cold-expert kernel for the batch (reuse; low priority)

`q4_exp_pairs` (Qwen4) and `moe_cpu_multi` (shared) do the same job. At a batch of 256 they cost the same per pair
(79 against 77 us), so there is no speed to gain; unify them when one of the two is touched next, keeping the faster
on an A/B of `q4bench`. Files: `src/engine/qwen4exp.c`, `src/engine/vk_dense.c`, `src/engine/vk_qwen4exp.c`
(`q4g_cold_n`).

### W8. Lower-precision dense copies on the card (lossy; only if the criteria are still not met; owner decision)

The card kernels run at the memory bandwidth, so bytes are time, and every 67.5 MB freed is one more resident slot.
Candidates, in order of expected harm: FFN-side mixers BF16 -> Q8_0 (-170 MB of VRAM and of traffic per token,
about -1 ms, +2.5 slots); output head Q8_0 -> Q6_K (the format Qwen3.6's file already uses; -130 MB, +1.9 slots);
DeltaNet projections Q8_0 -> Q6_K (-245 MB, about -1.4 ms, +3.6 slots). Written once by `katana pack` as card-format
shards so the load stays a plain read. Each one is a default that changes the output: codebench A/B before it goes
on. Not needed by the estimates below; listed so the option is on record.

### W10. Final measurement and quality

Same method as section 1 (S and L prompts, 3 alternated warm rounds, heat restored, idle machine, mains power), plus
the agent configuration (`KATANA_CTX=131072`). Qwen3.6 runs with the `d8f1f54` binary (or with
`KATANA_VRAM_PCT=70`, which reproduces its budget of today), Qwen4 with the final binary and defaults. Then the
codebench: the 19-task subset of section 21 on both models, and the full A/B that decides the Qwen4 defaults that
change the output (W1, W7's deferral into attention, W8 if used). Results go to `comparisons.md` section 22.

## 4. Order, dependencies, who can build in parallel

| step | packages | notes |
|---|---|---|
| 1 | W0, then W1 | two small commits; re-measure S and L (new working baseline: about 40 / 28 tok/s S, 41 / 22 L) and repeat, with three rounds, the single-run measurements of the second batch (Qwen3.6 at 88%, both models at ctx 131072) |
| 2, in parallel | W2 (budget block of `q4g_setup`, counters), W3 (`qtest.c`, `prepare.c`), W5 (`q4mv.comp`, `q4g_mat`/`q4g_mv`), W6 (`q4ple.comp`, `q4g_token` n-gram block, `q4g_sync`) | four worktrees; W2, W5 and W6 touch different functions of `vk_qwen4exp.c`; merge in the order W2, W5, W6, each rebased on the previous; W3 touches no file of the others |
| 3 | W7 | after W2 (mirror) and W6 (both rewrite the `q4g_token` loop and the deferral test) |
| 4 | measure; W9 only if the prompt criterion is not met | W9 after W2/W3 (it rewrites the batch loop they tune) |
| 5 | W10; W8 only by owner decision | |

Real-model runs (measurements, `q4bdiff`, codebench) are one at a time on the machine by `tools/heavy.sh`; parallel
builders share that queue, and speed is only measured with nothing else running.

Expected after each step (S / L, tok/s; "est." = estimate, the rest measured by the probes):

| state | prompt | generation |
|---|---|---|
| today | 24.9 / 22.0 | 19.2 / 14.3 |
| W0 + W1 | 40.3 / 41.1 | 28.1 / 22.1 |
| + W2 (48 temporary slots; measured by the forced count) | 48.7 / 47.5 | 27.3 / 22.3 |
| + W3 | above 48, unknown | same |
| + W5, W6, W7 | a little above (est.) | 35-38 / 31-34 (est.) |
| + W9 | 65-80 (est., low confidence) | same |
| Qwen3.6 today, context 4096 (the bar of section 5) | 74.6 / 64.7 | 36.1 / 29.65 |
| Qwen3.6 today, context 131072 (L only) | 89-107 | 27-29 |
| Qwen3.6 with W0, context 4096 | 108 / 102 | 35.2 / 29.2 |

Generation: the estimates pass the bar with a small margin on S and a clear one on L, and W0 does not move that bar.
Prompt: the estimates reach the context-4096 bar only with W9, and **no package in this plan is estimated to reach
the 89-108 tok/s that Qwen3.6 reads at with enough temporary slots** (agent context today, or any context once W0 is
in). Closing that needs the data of W2/W3 (where the 20 ms/token go once the cold experts have slots) and a second
design round; W8's extra slots are the other lever.

## 5. Acceptance criteria

Measured as in W10; a criterion is met when the Qwen4 median of the three rounds is at or above the number.

| criterion | S (373 tokens, 200 generated) | L (3352 tokens, 100 generated) |
|---|---|---|
| (a) generation tok/s | >= 36.2 (best Qwen3.6 run today; median 36.1) | >= 29.8 (best; median 29.65) |
| (b) prompt tok/s | >= 74.8 (best; median 74.6) | >= 65.0 (best; median 64.7) |

- At `KATANA_CTX=131072` (the agent configuration), L prompt: Qwen3.6 measured today 106.5 / 29.4 and 88.8 / 26.9
  (two noisy runs); the thresholds are the best of three clean rounds of the `d8f1f54` binary taken in step 1,
  provisionally prompt >= 106.5 and generation >= 29.4.
- (c) codebench, 19-task subset of section 21, run on the same days: Qwen4 solved >= Qwen3.6 solved (16/19 last
  time; setup artifacts such as `news-selic` removed from both sides).
- Every Qwen4 default that changes the output passes its A/B against the exact mode: exact sign test p >= 0.05 and no
  solved-count loss beyond the benchmark's own A/A spread.
- `qwen4exp_test.sh`, `q4bdiff` (exact pass), `bdiff` (Qwen3.6) and `selftest` green on the final binary.

## 6. Owner decisions needed

1. W1: turn the deferral on for Qwen4 now (it is the standing default for Qwen3.6 and worth +16-19%) and confirm
   with the A/B in W10, or keep it off until the A/B has run (about 10 h per arm for the full 132 tasks at today's
   speed).
2. W3: 18 GB more on disk for the Qwen4 shard pack.
3. Which Qwen3.6 is the bar for the prompt. Three candidates, all measured today: Qwen3.6 as it ran until now at
   context 4096 (74.8 / 65.0 tok/s; the thresholds of section 5), as it runs in the agent at context 131072
   (89-107), or with the budget fix that W0 gives it too (108 / 102). Generation is 35-36 / 29-30 in all three. The
   plan is expected to meet the first; it has no estimate that meets the other two.
4. W8 (lossy dense copies) and reopening speculative decoding: only if the exact packages do not reach the bar.
