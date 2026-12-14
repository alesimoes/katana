# Dense weights of the card in 6 bits (Qwen4 and Qwen3.6): implementation and evaluation plan

**Status (2026-12-14): rejected and removed.** Measured: generation +3 to +5%, prompt 19 to 30% slower, per-token
agreement 96% on Qwen4 (`handoff.md`). The code described here (`KATANA_DENSE6`) is not in the engine.

Written on 2026-12-13, on `main` at `79fb8f6`. Design only: no code was changed, nothing was compiled, no model was
run for this file. Tensor types and shapes were read from the two GGUF files; sizes are computed from them. Every
number marked "measured" is copied from `docs/handoff.md`, `docs/qwen4-generation-speedup-plan.md`,
`docs/qwen4-beats-qwen3-plan.md` or `tools/vkmv/ultima_execucao.txt`; everything else is an estimate and says how it
was derived. MB is 10^6 bytes unless it says MiB.

Owner decision (2026-12-13): **test** the version with the dense weights of the card in 6 bits, the mixers at 8 bits
and the head in 6 bits. It becomes the default only if (a) generation speed is measured faster and (b) the codebench
A/B is not worse (rule in `CLAUDE.md`: task-level agreement). Qwen4-35B-A3B and Qwen3.6-35B-A3B, shared code, card
first: the VRAM that is freed goes to resident expert slots.

## 1. Summary

- **What changes.** Seven tensor families are requantized once, at the `Mat` level, so the CPU and the card see the
  same weights: DeltaNet projections, attention `q`/`output` and the shared expert Q8_0 -> Q6_K; FFN-side mixers
  BF16 -> Q8_0; head Q8_0 -> Q6_K (Qwen4 only; the Qwen3.6 file already has it in Q6_K).
- **No new shader and no new card format.** Q6_K already has the card layout (`pack_q6p`, 53 words per 256 weights),
  the one-token kernel (`mv_q6k`), the batch product (`mm.comp` WT=1, plain and precise variants), the CPU kernels and
  an encoder (`enc_q6_k`). Q8_0 mixers already run on both paths (the attention-side mixers are Q8_0 in the file).
  The whole change is a conversion hook in the loader plus a place to keep the result.
- **Bytes.** Qwen4: 710 MB less read per token (2765 -> 2055 MB, -25.7%) and 710 MB of VRAM freed = 10 more resident
  slots (8 -> 18). Qwen3.6: 411 MB less (2086 -> 1675 MB, -19.7%), 5.4 more slots.
- **Speed estimate.** Qwen4 short 36.0 -> **39.5-41.7 tok/s** (+3.5 to +5.7; ceiling 43 if the 6-bit kernel ran at
  the full memory bandwidth; floor 37-38 if only the mixers and the head gain). Qwen4 long 31.0 -> 34-36.
  Qwen3.6 short 36.2 -> **40-42.5 tok/s** (+4 to +6.3). This is lower than the +6.5 to +9 of
  `qwen4-generation-speedup-plan.md` 8.2; section 5 says why.
- **Error.** Relative weight error rises from about 0.5% (Q8_0) to about 1.9-2.0% (Q6_K, round to nearest) in the
  converted tensors, and from about 0.1% to 0.5% in the FFN-side mixers. The routed experts are already at about 7-8%
  (Q4_K). What it does to the logits is not known; section 6 measures it with existing diagnostics before any
  codebench hour is spent.
- **Evaluation.** One temporary key (`KATANA_DENSE6`, a bit mask per tensor family) lives only during the evaluation
  and is deleted with the decision. Kernel speed first (stops the work early if the 6-bit kernel does not pay), then
  logit drift per family, then `q4bench`, then the full codebench A/B: about 14-18 h for Qwen4 and 13 h for Qwen3.6.
- **Intermediate option.** If the full mask loses on the codebench: the same code with a smaller mask, chosen by the
  per-family drift measured in step 2 (section 8). Head + FFN-side mixers alone are worth about +1.5 to +3 tok/s on
  Qwen4 and nothing on Qwen3.6, so Qwen3.6 needs at least the shared expert and attention families to gain.

## 2. Precision of each dense tensor today

Read from `models/Qwen4-35B-A3B-Q4_K_M-0000{1,2,3}-of-00003.gguf` and `models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf`.
"Card bytes" is the size in the layout the card reads (`gpu_wpr` in `src/engine/cpu_kernels.c`): Q8_0 9 words per 32
weights (1.125 B/weight, not the 1.0625 of the file), Q6_K 53 words per 256 (0.828 B/weight), BF16 2 B/weight, F32 4.

### 2.1 Qwen4-35B-A3B (40 layers: 30 DeltaNet, 10 attention)

| tensor (per layer x count) | rows x cols | file type | weights | card MB | card kernel, one token |
|---|---|---|---|---|---|
| `attn_qkv_gate` x30 (`wqkv` 8192 + `wz` 4096 rows, fused) | 12288 x 2048 | Q8_0 | 755.0 M | 849.3 | `mv_q8` |
| `ssm_out` x30 | 2048 x 4096 | Q8_0 | 251.7 M | 283.1 | `mv_q8` |
| `attn_q` x10 (q + gate) | 8192 x 2048 | Q8_0 | 167.8 M | 188.7 | `mv_q8` |
| `attn_k`, `attn_v` x10 | 512 x 2048 | Q8_0 | 21.0 M | 23.6 | `mv_q8` |
| `attn_output` x10 | 2048 x 4096 | Q8_0 | 83.9 M | 94.4 | `mv_q8` |
| `ffn_gate_shexp` + `ffn_up_shexp` x40 (interleaved pair) | 512 x 2048 | Q8_0 | 83.9 M | 94.4 | `mv_q8`, pair mode |
| `ffn_down_shexp` x40 | 2048 x 512 | Q8_0 | 41.9 M | 47.2 | `mv_q8` |
| `hc_attn_up` x40 | 8192 x 256 | Q8_0 | 83.9 M | 94.4 | `mv_q8` |
| `hc_attn_down_inject` x40 | 260 x 8192 | Q8_0 | 85.2 M | 95.8 | `q4mv` WT=8 (wide) |
| `hc_ffn_up` x40 | 8192 x 256 | **BF16** | 83.9 M | 167.8 | `mv_bf16` |
| `hc_ffn_down_inject` x40 | 260 x 8192 | **BF16** | 85.2 M | 170.4 | `q4mv` WT=30 (wide) |
| `output` (head) | 248320 x 2048 | Q8_0 | 508.6 M | 572.1 | `mv_q8` |
| `ffn_gate_inp` (router) x40 | 256 x 2048 | F32 | 21.0 M | 83.9 | `q4mv` WT=0 |
| `ssm_beta_alpha` x30 | 64 x 2048 | BF16 | 3.9 M | 7.9 | `q4mv` |
| `indexer.q_proj` / `k_proj` x10 | 512 / 128 x 2048 | BF16 | 13.1 M | 26.2 | `q4mv` (sparse regime only) |
| `ple_key`, `ple_value` (layer 1) | 8192 / 2048 x 2048 | Q8_0 | 21.0 M | 23.6 | `mv_q8` (when they fit) |
| `output_hc_down` / `_up` | 256 x 8192 / 8192 x 256 | BF16 | 4.2 M | 8.4 | `q4mv` / `mv_bf16` |
| `token_embd` | 248320 x 2048 | Q8_0 | - | CPU row lookup | - |
| norms, `ssm_conv1d`, `ssm_a`, `ssm_dt`, shared gate | - | F32 | small | - | - |
| routed experts (`ffn_*_exps`) | - | Q4_K | 3 x 6040 MB | slots, 70.8 MB each | not touched |

Read by the card for one generated token (dense regime): 2765 MB plus the hot experts. Check against the measured
profile (`KATANA_Q4_PROF=3`, short prompt): head 572 MB in 3.1 ms = 185 GB/s; DeltaNet 1132 MB inside 7.4 ms; mixer
`down` 266 MB in 4.64 ms = 57 GB/s (the one product far below the bandwidth).

### 2.2 Qwen3.6-35B-A3B

Same backbone, tensor by tensor: `attn_qkv` (8192 x 2048) and `attn_gate` (4096 x 2048) x30, `ssm_out` x30,
`attn_q`/`k`/`v`/`output` x10, shared expert x40, all **Q8_0**: 1426 M weights, 1580.7 MB on the card. Head
`output` is already **Q6_K** (421.2 MB on the card, measured 2.5 ms per token). Router F32 (83.9 MB), `ssm_alpha` /
`ssm_beta` F32. No mixers. Read per token: 2086 MB plus the hot experts. Expert slot: gate/up Q4_K, down Q5_K in 37
layers and Q6_K in 3: 76.5 MB per slot.

### 2.3 How the weights get to the card (what the design hooks into)

- Loader: `get_mat_x` (`src/engine/model.c`) returns a `Mat` whose `q` points into the mapped GGUF, with `type` and
  `stride`. Both models load every dense tensor through it (`get_mat_raw` / `get_mat_pair` in
  `src/engine/qwen4exp.c`, `get_mat` in `model.c` for qwen35moe). Fused tensors (`attn_qkv_gate`, `*_down_inject`)
  are one tensor split by `mat_rows`.
- Card format: `gpu_kind` -> `gpu_wpr` -> `gpu_pack_row` -> `gpu_build_buf` -> `gpu_upload_n` (`cpu_kernels.c`,
  `shards.c`). The kernel is picked from `gpu_kind` (`vk_gmv_raw`), the batch product from `gpu_mm_kind` /
  `qd_gpu_ok` (`vk_qwen35d.c`). All of them already handle Q6_K. Few-row matrices of Qwen4 go to `q4mv` in the file
  format (`q4g_mat` in `vk_qwen4exp.c`: BF16, Q8_0, F32 and the low-bit types; not Q6_K).
- Budget: `gpu_mat_bytes` uses `gpu_wpr`, and both models size the resident slots from what is left
  (`vk_qwen4exp.c` around the `hresv`/`kmin` rule, `vk_moe.c` `S = avail / per`). A smaller dense part turns into
  slots without touching the budget code.
- Encoders: `enc_q6_k` and `enc_q8_0` (`src/app/main.c`, used by `katana quantize` and by the bundle's cold copies
  through the forward declaration in `expert_tier.c`). Round to nearest, no importance matrix.

## 3. Design

### 3.1 Convert at the `Mat` level, not in the card packer

The conversion replaces `Mat.q` / `type` / `stride` of the chosen tensors by a requantized copy. It is **not** a
card-only repack inside `gpu_pack_row`, for three reasons:

1. One model, whatever the VRAM: a tensor that does not fit on the card runs on the CPU with the same weights, so the
   output does not depend on the budget.
2. The card-against-CPU checks keep their meaning (`q4bdiff`, `bdiff`, `q4check`, `tools/tinymodel/qwen4exp_test.sh`):
   both sides read the same `Mat`, and those checks then validate the 6-bit kernels on real tensors for free.
3. Zero kernel work: CPU products (`dot_row`, VNNI Q6_K), `mv_q6k`, `mm.comp` WT=1 (plain and precise variants are
   generated for types 0-5 in `vk/shaders/gen.sh`), `qd_gpu_ok`, specialization readers: all exist for Q6_K and Q8_0.

Reuse, not new code: the per-block work is `dequant` (existing) + `enc_q6_k` / `enc_q8_0` (existing). `enc_block`
moves from `src/app/main.c` to the engine (for instance next to `dequant` in `model.c`) so the loader can call it
without the forward declaration that `expert_tier.c` uses today; `katana quantize` keeps calling the same function.

New function (one, shared by both models), called at the end of `get_mat_x` when the tensor was found quantized or
BF16:

```
static void dense_requant(Mat *m, const char *name, size_t rows, size_t cols);
/* decides the target type from the tensor name and the table of 3.2; no target or cols % 256 != 0 (Q6_K) or
   cols % 32 != 0 (Q8_0): returns without touching m. Otherwise: allocates rows * qbytes(target, cols), page
   aligned; pool_for over the rows: dequant one row to float, enc_block to the target; sets m->q, m->type, m->stride. */
```

Details the implementer must keep:

- **Whole tensor, once.** `get_mat_pair` asks for the fused tensor and then splits it with `mat_rows`; converting
  inside `get_mat_x` keeps the two halves contiguous, which `q4g_mat` needs to upload `down+inject` as one matrix
  (`Ws[1]->q == Ws[0]->q + rows[0] * stride`) and what `get_mat_pair` assumes.
- **Page-aligned allocation** (2 MB alignment, `madvise` huge pages): `q4_will` (`qwen4exp.c`) rounds `W->q` to pages
  and hands the range to the read-ahead threads; on anonymous memory that must stay harmless. Check that nothing else
  assumes `Mat.q` lies inside the mapped file for these tensors (`et_regions` only handles the routed experts).
- **Shards.** `gpu_upload_n` takes a ready card buffer from `<model>.ktn/` when name and byte size match. A converted
  tensor has another size, so a Q8_0 shard is never taken by mistake; mark converted matrices with
  `shards_mark_dirty` anyway so the rule does not rest on sizes. Qwen3.6 with a pack therefore rebuilds these buffers
  at load during the evaluation (seconds); the final form is 3.4.
- **Prefix cache on disk.** `pfx_key` (`src/agent/prefix_cache.c`) hashes the model identity and the environment keys
  whose prefix is in `pfx_env_pre`. A DeltaNet state or KV cache computed with the 8-bit weights must not be restored
  into a 6-bit run. During the evaluation add `KATANA_DENSE6` to `pfx_env_pre`; in the final form hash the conversion
  table version into the key (or simply bump it once). Same for session snapshots if they are reused across the A/B
  (the codebench starts every task fresh, so they are not).
- **Heat file.** `<model>.ktn.heat` is only expert usage; it stays valid.
- **Memory.** The copies are anonymous memory during the evaluation: Qwen4 1146 + 421 + 190 = about 1.76 GB, Qwen3.6
  about 1.15 GB. The original Q8_0/BF16 pages are read once by the conversion and are then evictable page cache.
- **Load time.** About 2.1 G weights (Qwen4) through `dequant` + `enc_q6_k` on 16 threads; the encoder is a few
  operations per weight, so seconds, not minutes (estimate; the first run prints the time). It disappears in 3.4.
- **Tiny model.** `tools/tinymodel` has widths that are not multiples of 256; the hook skips those tensors, so the
  tiny tests do not exercise it. Add one synthetic case to `katana qtest` (rows of Q8_0 and BF16 -> `dense_requant`
  -> `dot_row` against the dequantized double product, plus the relative weight error) so the conversion itself has a
  model-free test.

### 3.2 Conversion table (bit = family, for the evaluation mask)

| bit | family | tensors | from -> to | Qwen4 MB saved | Qwen3.6 MB saved |
|---|---|---|---|---|---|
| 1 | head | `output` | Q8_0 -> Q6_K | 150.9 | 0 (already Q6_K) |
| 2 | FFN-side mixers | `hc_ffn_up`, `hc_ffn_down_inject` | BF16 -> Q8_0 | 148.0 | - |
| 4 | shared expert | `ffn_gate_shexp`, `ffn_up_shexp`, `ffn_down_shexp` | Q8_0 -> Q6_K | 37.4 | 37.4 |
| 8 | attention | `attn_q`, `attn_output` | Q8_0 -> Q6_K | 74.7 | 74.7 |
| 16 | DeltaNet output | `ssm_out` | Q8_0 -> Q6_K | 74.7 | 74.7 |
| 32 | DeltaNet input | `attn_qkv_gate` (or `attn_qkv` + `attn_gate`) | Q8_0 -> Q6_K | 224.1 | 224.1 |
| | **all (63)** | | | **709.8** | **410.9** |

The table is matched by tensor name suffix, not by architecture, so one table serves both models (Qwen3.6 has no
`hc_*` tensors and its head is not Q8_0, so bits 1 and 2 do nothing there).

Left out, and why:

| tensor | size on the card | reason |
|---|---|---|
| attention-side mixers (`hc_attn_*`) | 190 MB | owner's choice: mixers stay at 8 bits. They write into the residual twice per layer, 40 layers deep |
| router `ffn_gate_inp` (F32) | 83.9 MB | discrete top-8 choice; near-ties already flip with 1e-6 changes (handoff, `q4bdiff` notes). A wrong expert is a large error, a slightly wrong weight is not. Lower precision here would also need a `q4mv` type for it |
| `attn_k`, `attn_v` | 23.6 MB | their output is stored in the KV cache for the whole context; the saving is 6 MB and 0.03 ms |
| `ssm_beta_alpha` / `ssm_alpha`, `ssm_beta`, conv, `ssm_a`, `ssm_dt`, norms | 8-16 MB | gates of the recurrence, tiny |
| indexer projections | 26 MB | choose positions (discrete top-k), only used past the dense regime |
| `ple_key` / `ple_value`, `output_hc_*` | 32 MB | tiny, one layer |
| `token_embd` | CPU | row lookup, no bandwidth cost |
| routed experts | slots | already Q4_K; not part of this work |

### 3.3 What changes on the card (nothing new, different existing paths)

| product | today | with the mask |
|---|---|---|
| DeltaNet `qkv`+`z`, `out`; attention `q`, `o`; shared pair and `down` | `mv_q8` (9 words / 32 weights) | `mv_q6k` (53 words / 256), same `vk_gmv_raw`, same pair mode for gate/up |
| head | `mv_q8` | `mv_q6k` (what Qwen3.6 does today) |
| `hc_ffn_up` (8192 rows) | `mv_bf16` | `mv_q8` (what `hc_attn_up` does today) |
| `hc_ffn_down_inject` (260 rows) | `q4mv` WT=30 | `q4mv` WT=8 (what `hc_attn_down_inject` does today) |
| prompt batch | `mm.comp` WT=3 / WT=6 through `vk_mm_p` | WT=1 / WT=3; `bf16_fits` no longer applies to the FFN-side mixers |

To check while implementing (no design change expected): the row/segment set (`NR`, `NSEG`, `gpu_build_set`) chosen
for the Q6_K pipelines on the DeltaNet shapes (12288 x 2048 and 2048 x 4096). `tools/vkmv/ultima_execucao.txt` shows
Q6_K at `nr=2` on a wide matrix dropping from 182 to 141 G weights/s, so the choice matters.

### 3.4 Final form, only if the evaluation approves it

- The key and the mask are deleted; the table of 3.2 (with the approved rows) is the only behaviour. No switch back
  (project rule: no keys that only return to the old behaviour).
- `katana prepare` / `katana pack` write the converted tensors once into `<model>.ktn/` (one file, the tensors in
  their GGUF block format, plus manifest lines with name, type, rows, cols, offset; identity tied to the GGUF by the
  existing `ident`/`origem` check). The loader maps that file and points the `Mat` into it: load is a plain map again,
  no anonymous copy, and the card shards are written from the converted `Mat` as usual. Without the pack the loader
  converts in memory (same function), so a model without a pack gives the same output.
- A pack written before the change has no such file and is completed by the next `prepare`; no reader for anything
  older is kept.
- If it is rejected: remove the hook, the key and the `qtest` case; `enc_block` may stay in the engine.

## 4. Bytes and VRAM

| | Qwen4 | Qwen3.6 |
|---|---|---|
| dense bytes read per token, today | 2765 MB | 2086 MB |
| with the full mask | 2055 MB (-25.7%) | 1675 MB (-19.7%) |
| VRAM freed | 710 MB (677 MiB) | 411 MB (392 MiB) |
| slot size | 70.8 MB (67.5 MiB) | 76.5 MB |
| resident slots | 8 -> about 18 | current + 5.4 |
| hit rate (simulated +1.2 points per slot, Qwen3.6, 2026-11-18) | 32% -> about 44% | 45% -> about 51% |

The slot count is what the budget rule gives; nothing is reserved by hand. On Qwen4 the freed space may partly go to
the KV mirror or temporary batch slots depending on the context setting; print the final split in the load line and
record it with every measurement.

## 5. Speed estimate and its basis

Basis for the per-weight gain of Q8_0 -> Q6_K, both measured on this card:

- `tools/vkmv` (synthetic, large matrices): `mv_q8` 153-158 G weights/s, `mv_q6k` 182-201 G weights/s: 6-bit takes
  0.78-0.84 of the 8-bit time.
- In the engine: the Qwen3.6 head (Q6_K, 421 MB) takes 2.5 ms, the Qwen4 head (Q8_0, 572 MB, same shape) 3.1 ms:
  ratio 0.81.

So the 6-bit kernel is **not** fully bandwidth bound: it gains about 19% per product, not the 26% of the bytes.
Ceiling = 26%.

Qwen4, short prompt (loop 27.8 ms, card busy 23.9, measured):

| part | Q8_0/BF16 product time today | expected saving | ceiling |
|---|---|---|---|
| DeltaNet `qkv`+`z` and `out` (1132 MB) | about 6.4 of the 7.4 ms | 1.2 ms | 1.7 |
| attention `q`, `o` (283 MB) | about 1.6 of 3.3 ms | 0.30 | 0.42 |
| shared expert (142 MB) | about 0.8 of 1.3 ms | 0.15 | 0.21 |
| head | 3.1 ms | 0.6 (the Qwen3.6 figure) | 0.85 |
| `hc_ffn_up` BF16 -> Q8_0 (-73 MB) | about 0.9 ms | 0.2-0.4 (`mv_bf16` rate not measured alone) | 0.41 |
| `hc_ffn_down_inject` BF16 -> Q8_0 (-75 MB) | about 3.0 of the 4.64 ms of both `down` | 0.3-1.3 (57 GB/s today: if it is byte bound 1.3, if it is bound per weight 0.3) | 1.3 |
| **card total** | | **2.8-4.0 ms** | 4.9 |

The loop is card bound, but the CPU cold experts (14.1 ms) are already the critical path in some layers (1.9 ms of
card idle today); with a shorter card that share grows, and the 10 extra slots are what moves it back (each hit is
65 us of CPU against about 24 us of card). Taking 90% of the card saving: loop 27.8 -> 24.0-25.3 ms =
**39.5-41.7 tok/s**. Ceiling 23.2 ms = 43 tok/s. Floor (6-bit kernel no faster in the real shapes; only mixers, head
and slots count): 37-38. Long prompt (32.2 ms, card bound in 88% of the layers): 34-36 tok/s.

The extra slots can also make a card-bound Qwen4 slower (a hot expert costs card time). The right number is measured,
not assumed: `q4bench` with the budget as it falls out and with the slots capped at 8 and 12 (existing budget keys),
before the codebench.

Why this is below section 8.2 of the speed-up plan (+6.5 to +9): that row assumed the 6-bit read at the full
bandwidth, put the attention-side mixers in the saving, and counted the slots as time on a card-bound loop.

Qwen3.6, short prompt (27.05 ms measured: card wait 7.9, cold experts 15.3, head 2.5): the card products shrink by
1.7 ms (ceiling 2.3) and 5.4 slots take about 6.4 points of expert uses off the CPU (15.3 -> about 13.5 ms). Cold
experts and card overlap only partly; with 60-100% of the sum effective: 23.5-24.9 ms = **40-42.5 tok/s**.

Prompt speed: the batch product is compute bound, not byte bound, and reads the weights once per batch. Q6_K decodes
more per tile than Q8_0 in `mm.comp` (not measured against each other); more VRAM for temporary slots pulls the other
way. Expect a change within a few percent either way; it is measured (`q4bench` prints both) and a loss against the
prompt bars (74.8 short, 65.0 long) blocks the default like a generation loss would.

Nothing here was measured for this plan.

## 6. Numeric error: what to expect and how to measure it before the codebench

### 6.1 Expected, per tensor family

Round-to-nearest, weights roughly Gaussian inside a block (the usual case; the converter prints the real figures):

| format | step | relative RMS error of a weight |
|---|---|---|
| BF16 | 8 significant bits | about 0.1% |
| Q8_0 (block of 32, 127 levels per side) | max / 127 = about 0.019 sigma | about 0.5% |
| Q6_K by `enc_q6_k` (sub-block of 16, 32 levels per side, 8-bit sub-block scale) | max / 32 = about 0.065 sigma | about 1.9-2.0% |
| Q4_K (the routed experts today) | range / 15 | about 7-8% |

Requantizing from Q8_0 instead of from the original 16-bit weights adds the two errors in quadrature
(sqrt(1.9^2 + 0.5^2) = 1.97%): negligible, no need for the original checkpoint.

The error of a product `W x` is the weight error times the norm of `x`, compared with an output that can be much
smaller than `|W| |x|`; so the relative error of an output can be several times the 2%. Per family:

| family | what the error does | expected risk |
|---|---|---|
| head | each logit moves by about 2% of `|row| |h|`; flips only near-ties. Qwen3.6 ships this tensor in Q6_K | low |
| FFN-side mixers BF16 -> Q8_0 | 0.1% -> 0.5%; same precision the attention-side mixers already have; but they feed sigmoid/SiLU coefficients and write the residual in all 40 layers | low to medium, unknown: the file kept them in BF16 |
| shared expert | adds to an FFN output whose routed part is already Q4_K | low |
| attention `q`, `o` | `q` is normalized before the dot product (angle error about 2%); `o` is a plain output projection; 10 layers | low to medium |
| DeltaNet `ssm_out` | plain output projection, 30 layers | medium |
| DeltaNet `qkv`+`z` | keys, values and gate of the recurrence: the error enters the state and stays for many tokens. The deferral study found that DeltaNet layers carry 85% of that technique's drift, and that state residue decays in a few tokens | highest; biggest saving too (224 MB) |

Possible cheap improvement, only if 6.2 asks for it: a least-squares scale per sub-block in the 6-bit encoder (try a
few scales around max/32 and keep the one with the smallest squared error; the source is already 8-bit integers, so
the search is cheap). Typical gain 10-20% of the error. It belongs in `enc_q6_k`, so `katana quantize` gets it too.

### 6.2 Measurements (all with existing diagnostics; each run through `tools/heavy.sh`)

Yardstick already accepted by the owner's rule: cold-expert deferral ("defer all", on by default) measured mean KL
4.1e-2 to 4.9e-2 per token and argmax agreement 0.90-0.96 against exact (Qwen3.6, 96 forced tokens, 3 prompts), and
passed the codebench (75 x 74 on 100 tasks). The old precedent (about 1e-3 KL, 0-1 argmax changes in 16-24 tokens) is
reported but no longer decides.

1. **Weight space (free, at load).** The converter prints, per family: relative RMS error against the source, worst
   block, time. Expected about 2% and 0.5%; a family far above that has outlier blocks and is looked at before going on.
2. **Card against CPU with the mask on.** `q4bdiff` 512 with `KATANA_BDIFF_EXACT=1 KATANA_MOE_DEFER=0` (Qwen4) and
   `bdiff` 512 (Qwen3.6) must give the verdicts they give today: this checks the kernels on the new types and shapes,
   not the quality.
3. **Logit drift, teacher forced, per family and full.** `katana run`, greedy, `KATANA_MOE_DEFER=0` and
   `KATANA_NOHEAT=1` on both sides so only the weights differ:
   - side A (mask 0): `KATANA_SAVE_TOKENS=a.tok KATANA_DUMP_GENLOGITS=a.lg`;
   - side B (mask m): `KATANA_FORCE_TOKENS=a.tok KATANA_DUMP_GENLOGITS=b.lg`;
   - a small script (Python, hand tool, kept out of the binary) reads the two float32 dumps and prints per run: mean
     and 95th percentile KL(A || B), argmax agreement, how many of A's argmax tokens fall out of B's top-2, mean top-1
     margin of A at the positions that flipped, and the same figures for the first and the last third of the
     generation (growth along the generation = state accumulation).
   - prompts: at least four, 256 generated tokens each: code writing, an agent turn that ends in a tool call (real
     system prompt), free prose, and the 3330-token long prompt of `q4bench` (sparse attention regime, long DeltaNet
     history). 96 tokens x 3 prompts gave a resolution of about 1% in agreement in the deferral study; 4 x 256 gives
     about 0.1-0.3%.
   - masks: 1, 2, 4, 8, 16, 32 alone, then 63, on Qwen4; 4, 8, 16, 32, 60 on Qwen3.6. Seven and five runs per prompt,
     about one minute each plus the load.
4. **The real configuration.** Mask 63 against mask 0 with the default deferral and the heat file on both sides
   (deferral makes each side non-reproducible against exact, so here only agreement and KL between the two are
   reported, with a second A run as the noise floor: A against A').
5. **Same greedy text.** 64 greedy tokens free-running on the short and long prompts, A and B: where they first
   differ and whether B's continuation is sensible. Read by a person; not a criterion.

Proposed reading (the owner's rule is the codebench; this only decides what is worth 30 hours of it):

- full mask with mean KL <= 2e-2 and agreement >= 0.95 on every prompt (half the deferral's drift or better), and no
  growth along the generation: go to the codebench with mask 63;
- above that: drop families from the top of the measured drift list until the sum is under the line (the drift of
  separate families adds roughly; confirm with one run of the chosen mask), try the least-squares scale of 6.1 on what
  was dropped, and take the resulting mask to the codebench. That mask is the intermediate option of section 8;
- any family whose alone-run shows growth along the generation on the long prompt is dropped regardless of its mean.

## 7. Speed measurement and the codebench A/B

### 7.1 The evaluation key

`KATANA_DENSE6=<mask>` (bits of 3.2; unset = 0 = the file as it is). Read once in the loader. It exists only while
the evaluation runs: it lets one pinned binary run both sides, alternated, and lets step 2 measure the families one
at a time. It is added to `pfx_env_pre`. When the owner decides, the key is removed in the same commit that either
makes the approved table unconditional or deletes the hook. It is not documented as a user setting.

### 7.2 Speed (before the codebench; a loss here ends the work)

- **Kernel first** (`katana q4gpu`, best of 8 per product, mask 0 against 63): the lines `deltanet qkv`, `deltanet z`,
  `deltanet out`, `atencao q`, `atencao out`, `mixers: down`, `mixers: up` and the total. Criterion to go on: DeltaNet
  and attention products at least 12% faster, the mixer lines not slower. If the 6-bit products are not faster in
  these shapes, look at `NR`/`NSEG` for the Q6_K pipelines once; if still not, only bits 1 and 2 remain worth testing
  on Qwen4 and the Qwen3.6 side is closed.
- **Generation and prompt** (`katana q4bench`, the method of the handoff: S and L prompts, 100 tokens, 3 alternated
  rounds of mask 0 and mask m on the same binary, heat file restored inside the `heavy.sh` lock before every run,
  load < 1, mains power, `KATANA_Q4_PROF=3` once per side for the breakdown). Then the slot sweep of section 5
  (budget as it falls, capped at 12, capped at 8). Qwen3.6: the same prompts with its own bench (`katana bench` /
  `katana run` as in the 2026-12-11 measurement), 3 alternated rounds.
- Report medians, the slot count, the hit rate and the cold-expert time of each side. Per project rule, MoE speed is
  only measured with the card active.

### 7.3 Codebench A/B (the decision)

How it runs (read in `src/app/codebench.c`, `tools/codebench/README.md` and the previous A/B runs): `katana codebench
run` starts the agent as a child process per task, in a fresh folder under `$TMPDIR`, with `--env K=V` passed to the
agent; 132 tasks (code, terminal, web, news, writing, conventions, questions, history, live research, larger C/Python,
33 forged); 900 s per task; results appended to a JSONL file and resumable; `katana codebench compare a.jsonl b.jsonl`
gives solved, gained, lost, the exact sign test and the secondary measures.

Measured durations: Qwen3.6 full A/B 13 h 12 min (about 6.5 h per side). Qwen4 on 2026-12-10/11: 70 tasks in 6.4 h
on one side (5.5 min per task, 10 timeouts) at the generation speed of that week; at today's speed estimate 7-9 h per
side. **Total: about 14-18 h for Qwen4 and about 13 h for Qwen3.6**, machine otherwise idle.

Script (same shape as the deferral A/B of 2026-12-10, which worked):

```
B=<work dir on disk>/katana            # private copy of the binary, never the live ./katana
M=models/Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf
export TMPDIR=<work dir on disk>/tmp   # not /tmp (tmpfs)
# tasks in blocks of 10; the order of the two sides is inverted every block; wait while load >= 12
tools/heavy.sh $B codebench run --katana $B --model $M --out base.jsonl  --label base  --tasks "$set" \
    --timeout 900 --keep keep/base
tools/heavy.sh $B codebench run --katana $B --model $M --out dense6.jsonl --label dense6 --tasks "$set" \
    --timeout 900 --keep keep/dense6 --env KATANA_DENSE6=<mask>
$B codebench compare base.jsonl dense6.jsonl
```

Needs: internet (the `news-*`, `research-*` and `web-*` tasks are written as skipped without it and do not count),
`python3` for the hidden tests, mains power, no other `heavy.sh` job and no open katana console/desktop (the lock
waits for them), the heat file of each model in place, defaults otherwise (deferral on: the comparison is between the
two real configurations). After the run: every kept task log must show the card line (`GPU: Vulkan`) and the load
line with the expected slot count on its side; a task without it is rerun.

Order: Qwen4 first (reference model, bigger change). Qwen3.6 only if Qwen4 passes or its numeric step looked clearly
better than Qwen4's.

Reading the result. The benchmark's own variation is known: the same binary against itself on 41 tasks differed in 5
(1 gained, 4 lost); an unrelated A/B on 132 tasks moved 14. A single pass therefore only shows a loss of about 9 or
more net tasks. Proposed rule, for the owner to confirm before the run:

- **pass**: solved(B) >= solved(A) - 3, and failed calls, format errors, repeated calls and timeouts of B not more
  than 10% above A;
- **grey** (B behind by 4 to 8): rerun the discordant tasks on both sides with `--repeat 3` (about 1-3 h) and decide
  on the summed result;
- **fail**: B behind by 9 or more, or behind after the repeats: go to section 8.

B is faster, so it hits the 900 s limit less often; that is a real effect of the change and stays in the count, but
the report lists the tasks that changed side only through the time limit.

## 8. Intermediate option

Same code, smaller mask; no extra implementation. Chosen from the per-family drift of step 2 and, after a failed
codebench, from the tasks that were lost.

| tier | mask | families | Qwen4: MB / slots / estimated tok/s | Qwen3.6 |
|---|---|---|---|---|
| A | 3 | head + FFN-side mixers at 8 bits | 299 MB / +4.2 / 36.0 -> 37.5-39 | nothing changes |
| B | 15 | A + shared expert + attention `q`, `o` | 411 MB / +5.8 / 38-39.5 | 112 MB / +1.5 / 36.2 -> 37.7-38.3 |
| C | 31 | B + DeltaNet `ssm_out` | 486 MB / +6.9 / 38.3-39.9 | 187 MB / +2.4 / 38.3-39.2 |
| full | 63 | C + DeltaNet `qkv`+`z` | 710 MB / +10 / 39.5-41.7 | 411 MB / +5.4 / 40-42.5 |

(Estimates by the same arithmetic as section 5, scaled by bytes; not measured.)

Two finer cuts inside the DeltaNet input, if it is the family that fails and its 224 MB are wanted (both are small
additions to the table, not new kernels):

- **by rows**: `attn_qkv_gate` is `qkv` (8192 rows) followed by the gate `z` (4096 rows). Convert only the gate, or
  only `qkv`; the fused tensor then becomes two `Mat`s of different types, which `q4g_mat` already uploads as two
  matrices when they are not contiguous (one more dispatch per DeltaNet layer on Qwen4; Qwen3.6 has them separate
  already);
- **by layer**: keep the first and last eighth of the layers at 8 bits (the rule `docs/convert.md` uses for the
  expert `down` tensors), convert the middle: 75% of the saving.

Each intermediate mask that changes the output goes through the same codebench A/B before it is a default; with the
alternated blocks already scripted, a second pass costs the same hours as the first, so the choice of the mask should
lean on step 2 to get it right the first time.

## 9. Steps for the implementer (in order; build after each; nothing here is on by default until the last step)

1. **Conversion hook.** Move `enc_block` and its encoders into the engine; add `dense_requant` (3.1) with the table
   of 3.2 and the `KATANA_DENSE6` mask; call it from `get_mat_x`; page-aligned buffers; `shards_mark_dirty`; print
   per family: weights, relative RMS error, seconds. Add `KATANA_DENSE6` to `pfx_env_pre`. `qtest` case. Build;
   `qwen4exp_test.sh` green (tiny model untouched by the hook); `rawlogits` and 64 greedy tokens with the mask unset
   identical to the previous binary on both models.
2. **Kernels on the new types.** With mask 63: `q4bdiff` exact 512 and `bdiff` 512 with today's verdicts; load line
   shows every product still on the card, the head on the card, and the new slot count. `katana q4gpu` mask 0 against
   63 (7.2, kernel criterion). Stop here if the criterion fails.
3. **Logit drift** (6.2, measurements 1, 3, 4, 5) per family and full, both models. Choose the mask by the proposed
   reading; write the table into `docs/comparisons.md`.
4. **Speed** (7.2): `q4bench` S and L, 3 alternated rounds, slot sweep; Qwen3.6 rounds. Stop if generation is not
   faster or a prompt bar is lost.
5. **Report to the owner** with the drift table, the speed medians and the proposed pass rule; then the codebench
   A/B of 7.3 (Qwen4, then Qwen3.6). It is a heavy job of more than a day in total: announce what runs, for how long
   and how to stop it before starting.
6. **Decision.** Approved: delete the key, make the approved table unconditional, add the pack file of 3.4 to
   `katana prepare`/`pack`, hash the table version into `pfx_key`, rerun step 1's checks against the evaluation
   binary with the mask (same output), update `handoff.md`, `comparisons.md`, `knowledge.md`, `new-models.md` (size
   table). Rejected and no intermediate mask passes: remove hook, key and `qtest` case; record the measurements.

Engine work: steps 1 and 6 touch `src/engine/model.c`, `src/app/main.c`, `src/engine/shards.c` /
`src/engine/prepare.c`, `src/agent/prefix_cache.c`, `src/engine/qtest.c`. No shader and no change in
`vk_qwen4exp.c`, `vk_dense.c` or `vk_moe.c` is expected; if step 2 shows a product that left the card, that is a bug
of this change, not a reason to add a path.

## 10. Risks and open points

- **The 6-bit kernel may not pay in the engine's shapes.** The 19% comes from a synthetic bench and from the head.
  The DeltaNet products are 12288 x 2048 with a different row/segment set. Step 2 measures it before anything else.
- **`hc_ffn_down_inject`** runs at 57 GB/s today for a reason that was never isolated. If the limit is per weight
  (few rows, one group per row), 8 bits there saves bytes and VRAM but little time.
- **More slots on a card-bound Qwen4** can cost card time. Covered by the slot sweep; the budget rule may need a cap
  chosen by that measurement (a number, not a key).
- **Round to nearest, no importance weighting.** The Qwen3.6 file was quantized with an importance matrix; our 6-bit
  copy of its dense part is not. The Qwen4 file carries no such metadata.
- **Drift through the DeltaNet state** on long contexts is the least predictable part; the long prompt and the
  first-third / last-third split in 6.2 are there for it.
- **Codebench resolution.** One pass cannot see a loss of fewer than about 9 tasks; the pass rule of 7.3 accepts that
  explicitly. A small real loss can pass, and a noise loss can fail the first pass (hence the repeats).
- **Prompt speed** with Q6_K tiles in the batch product was never compared with Q8_0 tiles.
- **Not read for this plan:** the exact place where `katana pack` enumerates the dense tensors of qwen4exp (their
  uploads all use the shard name `q4`), the session-snapshot key, and the Qwen3.6 generation bench command line used
  on 2026-12-11.
- Unrelated and untouched: the tool-result turn format of Qwen4.
