# katana: all measured comparisons

Everything measured on 2026-11-15 on the same machine: i7-11800H, 64 GB, RTX 3050 Laptop 4 GB, Windows 11.
Reference engine: official binary b12418, in the CUDA and Vulkan versions. Speeds in tokens per
second (tok/s), unless stated otherwise. The machine drifts over the day; where it says "alternating", the
engines were measured in sequence A, B, A, B in the same hour.

## 1. Dense models: end-of-day situation (alternating, 64+64 benchmark)

| Model | | katana OpenCL | katana Vulkan | reference Vulkan | reference CUDA* |
|---|---|---|---|---|---|
| SmolLM2 135M Q8 | prompt | 1,227 | 5,972–8,478 | 7,995–8,408 | 6,708 |
| | generation | 119–139 | 385–409 | 198–223 | 402 |
| Qwen2.5 1.5B Q4_K_M | prompt | 212 | 1,349–1,364 | 2,362–2,374 | 2,776 |
| | generation | 98 | 98–100 | 113–115 | 117 |
| Llama 3.2 3B Q4_K_M | prompt | 108 | 753–761 | 1,357–1,364 | 1,685 |
| | generation | 57 | 56 | 63–64 | 69 |

\* CUDA measured earlier the same day, without alternating with the others.

Who wins where:

| | Result |
|---|---|
| Generation, 135 M model | katana Vulkan ~2x the reference Vulkan; tie with CUDA |
| Generation, 1.5 B and 3 B | reference ahead: ~13–15% (Vulkan), ~20% (CUDA) |
| Prompt, 135 M model | tie with the reference Vulkan |
| Prompt, 1.5 B and 3 B | reference ahead: ~1.7–1.8x (Vulkan), ~2.1–2.2x (CUDA) |

## 2. Dense models: how it was before the Vulkan backend (64+64 benchmark)

| Model | | katana OpenCL | reference CUDA | reference Vulkan | distance on the prompt |
|---|---|---|---|---|---|
| SmolLM2 135M | generation | 127 | 402 | 224 | |
| | prompt | 1,222 | 6,708 | 8,638 | 5–7x |
| Qwen2.5 1.5B | generation | 96 | 117 | 90 | |
| | prompt | 212 | 2,776 | 2,343 | 11–13x |
| Llama 3.2 3B | generation | 57 | 69 | 63 | |
| | prompt | 108 | 1,685 | 1,375 | 13–16x |

Note: the reference Vulkan generation on Qwen 1.5B was 90 in this measurement and 113–115 in the later
alternating measurement. The later one holds; the difference shows how misleading an isolated measurement is.

## 3. katana prompt evolution (Qwen2.5 1.5B, 64+64 benchmark)

| Version | Prompt |
|---|---|
| OpenCL, batch of 16 (float) | 212 |
| Vulkan, one token at a time (step 4) | 121 |
| Vulkan, batch with tensor cores (step 5) | 1,349–1,364 |
| Vulkan, 512-token prompt (agent measurement) | 1,544–1,563 |
| reference Vulkan | 2,362–2,374 |

## 4. Qwen3-30B-A3B (mixture of experts, 18.6 GB on a 4 GB card)

Real text, 200 tokens generated, three alternating rounds, katana on OpenCL:

| | katana | reference with expert cache on the GPU | reference with experts on the CPU only |
|---|---|---|---|
| generation | 12.5–14.9 | 13.2–14.4 | 6.7–8.6 |
| short cold prompt | 9–11 | ~5.5 | ~5.5 |

Synthetic 64+64 benchmark (reference with experts on the CPU only; katana before and after the batch):

| | katana before | katana after | reference |
|---|---|---|---|
| prompt | ~22 | 28–33 | 26.7 ± 8.5 |
| generation | 16–17 | 15–18 | 14.0 |

Other reference configurations on the same model: CPU only 5.2 generation; 9 layers on the GPU 7.7.

Comparison history: we first measured against the reference without an expert cache and
concluded "1.6x in our favor on generation". Then we discovered that it has its own cache
(`--moe-cache-mib`, `--moe-cache-cpu-share`); with it turned on, generation is tied.

Output check: katana's greedy text matches the reference's for ~60 tokens (one test).

## 5. Isolated batched product (trillions of multiplications per second)

| Version | batch 64 | batch 256 |
|---|---|---|
| katana OpenCL (any batch) | ~0.32 | ~0.32 |
| Naive Vulkan (one tile per subgroup) | 0.51 | — |
| + tile in shared memory, 4 accumulators | 1.17 | 1.36 |
| + loads of 4 values, 64x64x64 tile (fp16 weights) | 1.88 | 2.4–2.6 |
| Q4_K weights in the katana layout | 1.96–2.50 | 2.65–2.83 |
| Q6_K weights in the katana layout | 2.17–3.27 | 3.23–3.34 |
| reference Vulkan (estimated from the prompt) | ~3.5 | — |

Batch of 16 on Q4_K: 0.57 padding up to 64; 1.40 with a narrow tile.

## 6. Cost per kernel dispatch

| | µs per dispatch |
|---|---|
| OpenCL, enqueueing one kernel (host) | 22–25 |
| Vulkan waiting on every dispatch | ~156 |
| Vulkan recording the queue live | ~4.7 |
| Vulkan with a recorded and resubmitted graph | 1.5–2.4 |

Effect on the engine: 135 M model, generation 119–139 (OpenCL) → 385–409 (recorded Vulkan). On
models of 1 B or more it changes nothing, because the limit is the computation on the GPU.

## 7. katana evolution on mixture of experts (OpenCL)

| Change | Before | After |
|---|---|---|
| OLMoE: one kernel for the token's experts | 20 | ~88 |
| OLMoE CPU only: experts in one dispatch | 20 | 31 |
| OLMoE with 25% of the experts in VRAM: cold ones run on the CPU | 16 | 35 |
| OLMoE, batched prompt | ~90 | 110–155 |
| OLMoE, prompt, norm inside the kernel | ~145 | ~174 |
| Qwen3-30B, real text: page warm-up and less agitated swapping | 8.4 | 13.9–14.4 |

OLMoE with the VRAM cache deliberately reduced:

| Experts in VRAM per layer | Uses served from VRAM | Generation |
|---|---|---|
| 51 of 64 (default) | 95% | 55–90 |
| 32 of 64 | 83% | 42 |
| 16 of 64 | 62% | 35 |
| 8 of 64 | 45% | 32 |
| CPU only | — | 20–31 |

## 8. The idea "only what matters to the topic goes into the GPU"

Dense model (Qwen 1.5B, `katana sparsity`): predictions that stay the same when keeping only part of the
feed-forward neurons.

| Neurons kept | same topic | other topic | at random | ideal per-token choice |
|---|---|---|---|---|
| 10% | 6% | 4% | 0% | 49% |
| 30% | 30% | 17% | 1% | 84% |
| 50% | 55% | 38% | 8% | 94% |
| 70% | 72% | 49% | 21% | — |

MoE model (`katana routing`): uses served with part of the experts in VRAM.

| In VRAM | OLMoE: ceiling | OLMoE: calibrated on the same topic | OLMoE: other topic | Qwen3-30B: ceiling | Qwen3-30B: same topic | chance |
|---|---|---|---|---|---|---|
| 5% | 28% | 28% | 5% | 34% | 31% | 5% |
| 10% | 40% | 39% | 13% | 52% | 47% | 10% |
| 15% | 49% | 48% | 21% | 65% | 60% | 15% |
| 25% | 64% | 63% | 34% | 83% | 79% | 25% |
| 35% | 76% | 74% | 46% | 93% | 89% | 35% |
| 50% | 89% | 87% | 59% | 99% | 96% | 50% |

Qwen3-30B with equal slots per layer: ceiling of 64.4% with 15% in VRAM, against 65.1% with free slots.

## 9. The engine's first numbers (OpenCL, start of the day, without alternating)

| Model | Situation | Prompt | Generation |
|---|---|---|---|
| Qwen2.5 1.5B | 28/28 layers on the GPU | ~212 | ~94 |
| TinyLlama 1.1B | GPU | ~287 | ~115 |
| SmolLM2 135M | GPU | ~1,150 | ~105 |
| Llama 3.2 3B | 28/28 on the GPU | 107 | 55 |
| Qwen2.5 7B | 26/28 on the GPU | ~32 | ~15 |
| Mistral 7B Q5_K_M | 23/32 on the GPU | 12 | 8.5 |
| Qwen2.5 14B (9 GB) | 21/48 on the GPU | 4.5 | 3.3–3.6 |
| Qwen2.5 1.5B | CPU only, 12 threads | 26 | ~22 |

## 10. What was tested and gave no gain

| Attempt | Result |
|---|---|
| 8 threads instead of 12 | ~20% worse |
| Pinning threads to cores; turning off Windows power throttling | no effect |
| Fast math in OpenCL; busy-wait on read; queue dispatch per layer | no effect |
| One-token attention fused into a single launch (OpenCL) | correct, no gain above 1 B |
| Using 97% of VRAM instead of 92% | generation drops from 13.5 to 7.9 |
| Uneven VRAM slots per layer | 0.7 points below the ceiling |
| Converting only experts used twice | got worse (50 against 60) |
| 128x128 batch tile with 16 accumulators | 0.4–0.7 T/s against 2.5 |
| Half-precision accumulator in the batch | no gain and a 2–6% error |
| Q4_K scale table in shared memory | slower (2.54 against 2.79 T/s) |
| Reading fp32 activations directly in the batch | 2–6% slower than converting once |

## 11. Linux (Ubuntu, NVIDIA driver 595.99, 2026-11-15)

Vulkan, previous binary against the new one (tiles with at most 2 accumulators per subgroup),
alternating, round 3, tok/s:

| Model, benchmark | | previous | new |
|---|---|---|---|
| Qwen2.5 1.5B, 512+128 | prompt | 851–854 | 1,512–1,518 |
| | generation | 80.5–81.0 | 80.8–81.1 |
| Llama 3.2 3B, 512+128 | prompt | 411–412 | 749–752 |
| | generation | 47.2–47.4 | 47.2–47.4 |
| Qwen2.5 1.5B, 64+64 | prompt | 900–903 | 1,561–1,562 |
| | generation | 98.0–98.8 | 98.4–99.0 |

In the same hour, OpenCL on Qwen2.5 1.5B 64+64: prompt 211–212, generation 100.7–101.5.
The "Vulkan slower on generation" seen at the start (86–88 tok/s) was thermal drift: measured again,
it is 2–3% below OpenCL, as on Windows. Fence wait in a loop (`KVK_SPIN`, default on):
generation +2–3% in a 512+256 test (13.1 → 12.8 ms/token), within what drift also explains.

## 12. Batched MoE prompt on Vulkan (Linux, 2026-11-16)

`bench`, previous binary (Vulkan token by token on the MoE prompt), new and OpenCL, alternating in the same hour, two series,
rounds 2 and 3, tok/s. Wait until the GPU is at 72 °C or less before each run.

| Model, benchmark | | previous | new | OpenCL |
|---|---|---|---|---|
| Qwen3-30B-A3B, 256+16 (`KATANA_KV16=0 KATANA_CTX=1024`) | prompt | 48.1 / 48.5 / 48.7 / 49.0 | 140.7 / 144.2 / 145.5 / 149.4 | 57.6 / 57.9 / 57.9 / 58.1 |
| | generation | 26.4–26.7 | 23.5–41.8 | 34.3–34.8 |
| Qwen3-30B-A3B, 64+64 | prompt | 44.6–45.2 | 66.4–68.1 | 60.3–60.6 |
| | generation | 41.8–42.6 | 42.3–42.9 | 41.6–41.8 |
| OLMoE 1B-7B, 256+16 (`KATANA_KV16=0`; Vulkan with `KATANA_VK_MOE=1`) | prompt | 139.8–141.3 | 362.5–375.5 | 209.0–212.0 |
| | generation | 121.6–122.4 | 118.4–122.5 | 126.6–127.0 |

Sweep of the temporary slots (Qwen3-30B 256+4, not alternating, GPU heating from 81 to 85 °C over the series: only
indicative): 16 slots 144–146, 32 slots 113–121, 48 slots 97–108 tok/s.


## gemma4 26B-A4B: batched prompt on Vulkan (2026-11-17, worktree agent-abec)

`katana bench <gemma4> 128 32`, RTX 3050 4 GB, alternating in the same hour (two rounds of each; rounds 2 and 3 of the
bench). Before = `KATANA_VK_G4=0` (batch on the CPU only), after = hybrid batch (dense on the GPU, MoE on the CPU). Measured:

| case | prompt tok/s | generation tok/s |
|---|---|---|
| before, r1 | 4.8 / 3.2 | 7.7 / 7.8 |
| after, r1 | 3.4 / 3.2 | 8.2 / 8.0 |
| before, r2 | 3.3 / 3.3 | 7.9 / 7.9 |
| after, r2 | 3.3 / 3.3 | 7.9 / 6.6 |

No difference beyond noise. An earlier series with 256+32 (one round of each, sequential, not alternating:
only indicative) gave prompt 4.2 (before) x 5.7 (after, MoE on the CPU) x 6.1 tok/s (MoE in the slots, inexact).
Generation does not change (the batch only affects the prompt).

## 13. qwen35moe on Vulkan with ctx 131072: full attention on the CPU (Linux, 2026-11-17)

bench 512+32, Qwen3.6-35B-A3B Q4_K_M, `KATANA_CTX=131072`, main binary and new one alternating in the same hour
(GPU free at the start of each run; CPU with other agents).

| | main (hybrid mode) | new (graph + attention on the CPU) |
|---|---|---|
| prompt (rounds 2-3) | 18.8-18.9 tok/s | 83.6-85.0 tok/s |
| generation (rounds 2-3) | 17.3 tok/s | 27.0-27.3 tok/s |

The first series of main gave 3.7-5.3 / 3.1-17.8 (cold). DeltaNet in blocks x exact: inconclusive (high load), see handoff 0d.

## 14. MoE router on the GPU in generation (Linux, 2026-11-18, worktree agent-a516)

Generation profile (`KATANA_VK_GENPROF=1`, bench 16+128, 3 rounds, ctx 4096, GPU free, load 4-9 on the shared
machine: indicative). Averages per MoE layer, generation only:

| | Qwen3.6-35B-A3B (40 layers, Vulkan graph) | gemma4 26B-A4B (30 layers, hybrid mode) |
|---|---|---|
| slots per layer | 17 of 256 | 9 of 128 |
| expert uses in VRAM | 36% | 74% |
| layers with all 8 chosen in the slots | **0.3%** | 25% |
| blocking read per layer (includes the GPU computation) | 0.43 ms | (none: layers on the CPU) |
| router on the CPU | 0.053 ms (~2.1 ms/token) | 0.038 ms (~1.1 ms/token) |
| cold on the CPU | 0.27-0.35 ms (~11-14 ms/token) | 0.64 ms (~19 ms/token) |
| generation | ~34 ms/token | ~46-48 ms/token |

One-token router on the GPU in qwen35moe (`KATANA_VK_GPUROUTER=1`; removed from the code on 2026-12-08), alternating 0/1 in the same hour, 3 series,
rounds 2-3 (ms/token):

| series | off | on |
|---|---|---|
| 1 | 33.56 / 33.80 | 33.22 / 33.36 |
| 2 | 34.27 / 34.27 | 33.50 / 33.76 |
| 3 | 34.68 / 34.84 | 34.65 / 34.55 |
| average | 34.24 | 33.84 (-1.2%, within noise) |

The router leaves the CPU (0.053 -> 0.002 ms) but the read grows 0.03 ms (one more dispatch and 1 KB more).
Greedy generation of 80 tokens identical. Stays off by default.

## 15. MoE experts on the CPU, one token (Linux, 2026-11-18, worktree agent-a5fc)

Microbenchmark `tools/moebench` (no GPU): 8 experts drawn per layer, all MoE layers, as in a
token with all experts cold. OLD = the previous path (its switch was removed). Alternating OLD/NEW in the same hour,
with another katana process using 8 threads (load 11-18): **indicative**. Read bandwidth measured by the
microbenchmark itself: 33-37 GB/s (8 threads), 30-40 GB/s (16).

| Model | bytes/token | ceiling (35 GB/s) | previous ms/token | new ms/token |
|---|---|---|---|---|
| Gemma 4 26B (down Q5_1) | 897 MB | ~25 ms | 214 / 208 | 34.4 / 37.8 |
| Qwen3.6-35B (down Q5_K) | 611 MB | ~17 ms | 42.4* / 23.1 / 24.2 | 22.7 / 21.5 / 21.2 |

\* run with a load spike. Phases on Qwen3.6 (new): gate/up ~12.3 ms, activation+quantization 0.3 (before 1.2),
down ~8.8 (before ~10). Threads (previous, Qwen3.6): 8 = 31-32 ms, 12 = 48-50, 16 = 49-50.

CPU-only generation (`KATANA_CPU=1 katana chat ... 64 0`), Gemma 4: 2.8 -> 6.3 tok/s; Qwen3.6: 7.5 -> 7.6 tok/s.
Generated text identical in both. Full model with GPU: not measured (command in handoff 0i).

## 16. Expert slots: policies and swap margin (Linux, 2026-11-18, branch worktree-agent-a518)

Offline simulation (measured on real routing records, `KATANA_EXPLOG`; hits only in generation, 3 agent
prompts). Qwen3.6 current policy by number of slots (conversation / code / tool):

| slots | 8 | 12 | 17 | 18 | 20 | 23 | 34 |
|---|---|---|---|---|---|---|---|
| Qwen3.6 margin 4 | 30.9/25.4/22.5 | 39.2/32.3/29.1 | 47.1/39.2/35.9 | 48.4/40.3/37.1 | 50.7/42.5/39.4 | 54.0/45.6/42.4 | 63.1/54.3/51.3 |

| slots | 9 | 10 | 12 | 18 |
|---|---|---|---|---|
| gemma4 margin 4 | 51.0/47.2/46.6 | 53.7/49.8/49.1 | 58.8/54.1/53.6 | 70.4/64.2/63.9 |

Policy comparison: table in `handoff.md` section 0j.

Measured on the GPU, alternating, loaded machine (load 5-8, another agent on CPU microbenchmarks): indicative.

| Qwen3.6 `bench 256 128` (ms/token, rounds 2 and 3 of each run) | margin 4 | margin 8 | margin 16 |
|---|---|---|---|
| run 1 | 37.1 / 36.9 | 34.9 / 34.9 | 34.8 / 35.1 |
| run 2 | 37.6 / 37.9 | 36.5 / 36.1 | 35.8 / 35.6 |
| run 3 | 38.3 / 39.6 | 35.9 / 35.9 | 35.8 / 36.0 |
| uploads / hits (with the prompt) | 3950 / 22.5% | 2130 / 27.4% | 1030 / 27.3% |

| Qwen3.6 `chat` 128 generated (tok/s, 2 rounds) | margin 4 | margin 8 |
|---|---|---|
| conversation (1067 of prompt) | 26.1 / 26.4 | 28.3 / 28.3 |
| code (1891) | 24.9 / 25.2 | 26.9 / 26.8 |
| tool (2154) | 24.2 / 24.4 | 24.8 / 25.1 |

gemma4 `bench 64 128`: margin 4 66.1-76.3 ms, margin 8 68.4-73.4 ms (equal). Margin 1 on Qwen3.6 (`bench 16 128`):
36.1-39.2 ms against 33.3-36.9 with 4 (worse, despite +1.6 p.p. of hits). Command: `handoff.md` section 0j.

## 17. Final measurements with the machine free: GPU, MoE on the CPU and swap margin (Linux, 2026-11-18)

Machine free of other agents (load measured before each run: 3.7 to 8.6; the script's own load
explains the rise). Vulkan GPU, script `final.sh` (text in `handoff.md` section 0k). Each run has
rounds 2 and 3 (round 1 is warm-up); 3 alternating runs per condition, so 6 measurements per row. Range in
parentheses (minimum-maximum).

Selftest with GPU (batch, token by token and batch 16, against the exact CPU, 23 tokens): all OK. Gemma 4: products
relative error 5e-8, batch 0.0056 and token by token 0.0058 of logit difference, argmax equal. Qwen3.6: batch 0.00040,
token by token 0.00043, batch 16 0.00035. Qwen3-30B (`KATANA_KV16=0 KATANA_CTX=512`): batch 0.00044, token by token
0.00046, batch 16 0.00049. Argmax equal in all.

Gemma 4 26B-A4B, `bench 64 64`, the old MoE path (since removed) against the new one:

| metric | old | new | ratio new/old |
|---|---|---|---|
| generation tok/s | 13.5 (12.7-14.3) | 23.7 (23.1-24.5) | 1.76x |
| generation ms/token | 74.3 (70.1-78.6) | 42.2 (40.9-43.2) | 0.57 (-43%) |
| prompt tok/s | 22.9 (22.2-24.3) | 60.7 (58.1-65.1) | 2.65x |

The 3 pairs give 1.72x, 1.77x and 1.79x on generation. Order within each pair fixed (old first), not
randomized.

Qwen3.6-35B-A3B, `bench 256 128`, swap margin 4 (old) against 8 (new default):

| metric | margin 4 | margin 8 | ratio 8/4 |
|---|---|---|---|
| generation tok/s | 24.2 (24.0-24.7) | 24.9 (24.4-25.3) | 1.03x |
| generation ms/token | 41.2 (40.5-41.6) | 40.2 (39.6-40.9) | 0.97 (-2.6%) |
| prompt tok/s | 59.6 (55.9-61.9) | 68.0 (65.0-69.8) | 1.14x |

Margin 8 was faster than 4 in all 3 pairs (+4.0%, +2.9% and +2.1% on generation), but the gain on generation is small:
about 3%, smaller than the 4-8% estimated earlier (section 16, handoff 0j). The generation ranges touch (24.4-24.7),
so the gain on generation is a hint, not proof. The prompt gain (+14%, ranges without overlap) is the clearest.

Measured and estimate: everything above is measured (katana bench, rounds 2 and 3, free machine, 3 alternating runs).
There is no estimate in this section; the 1.76x ratio and the ms/token reading come straight from the rounds. Not measured: real
conversation (`chat`), long prompts, other models and the comparison of old MoE against new with the CPU alone (already in
15).


## 18. Expert tier: RAM budget and SSD against plain mmap (Linux, 2026-11-22, branch worktree-agent-af15cd690dba92f7d)

Qwen3.6-35B-A3B-UD-Q4_K_M on the CPU path (`KATANA_CPU=1`), prompt of 30 tokens, 96 tokens generated greedily
(`katana run`). Machine shared (load 9-37 from other jobs), measurement lock held; each cell is one run, noise about
+-0.4 tok/s. The tier and the cgroup-limited mmap read a copy of the model that was not in the page cache (the copy lives
outside `models/` and was deleted afterwards); the tier uses O_DIRECT. The mmap limit is the expert budget plus 3 GB for
the other weights and buffers.

| case | prompt tok/s | generation tok/s |
|---|---|---|
| tier 4 GB (2,092 slots, 75% of expert requests in RAM) | 4.8 | 5.8 |
| tier 8 GB (4,185 slots, 86.5%) | 6.6 | 8.3 |
| tier 12 GB (6,278 slots, 87.6%) | 6.6 | 8.9 |
| mmap, cgroup MemoryMax 7 GB | 5.0 | 4.4 |
| mmap, cgroup MemoryMax 11 GB | 4.1 | 6.0 |
| mmap, cgroup MemoryMax 15 GB | 4.1 | 7.2 |
Ceiling for reference (not a tier case, the whole 22 GB file is in the page cache): plain mmap on the original file,
alternating with the 8 GB tier in the same hour, 2 rounds: generation 10.7 and 11.2 tok/s (prompt 16.2, 16.8) against
7.8 and 8.4 for the 8 GB tier (prompt 5.1, 6.8). So with 40% of the experts in RAM the tier keeps about 73-75% of the
generation speed of a fully resident model. The prompt phase is the weak point: a batch of 16 tokens touches most
experts of a layer, so prefill is bound by the disk (reading whole layers) and is 2.4-3x slower than resident.

Variants at 8 GB, 128 tokens (single runs, differences inside the noise): no prediction 7.8; early router 8 predicted/layer,
1 ahead 8.1; 12 predicted 8.1; 2 ahead 8.1-8.4; co-occurrence 7.8; previous token 7.9; LRU + early router 8.7. At 4 GB, 64
tokens: no prediction 4.9, early router 1 ahead 5.7, 2 ahead 5.4 (LRU 5.4). The prediction helps about 0.5-0.8 tok/s at 4 GB and is
hard to see at 8-12 GB, where few requests miss. At 4 GB the run is disk-bound (about 1.2 GB/s read, token stall 9-11 s of 17 s).
What did not help: slower frequency decay (worse), predicting 12 or 16 experts instead of 8 (more reads wasted, no speed
gain), co-occurrence and previous-token prediction (recall 49% and 40%).
Selftest (`katana selftest`, option off) on Qwen3.6 and Gemma 4: the CPU lines are identical to the binary built from the base
commit; the GPU-vs-exact lines move by a few 1e-4 between runs of the same binary because they depend on the free VRAM and
swap timing (another job used the GPU), the argmax agrees (OK) in all.


## FLUX.2 klein: CPU, Vulkan and CUDA (2026-11-24, RTX 3050 Laptop 4 GB, 8-thread host)

Same session, GPU serialised with a lock, other jobs on the CPU. `katana render flux-dit bench Ni Nt` (second forward, weights already resident) and `flux-vae bench` (second decode). Vulkan is the `feat-vulkan` branch built from a clean export. CUDA is `feat-cuda`, default exact mode (verified against the float32 references, see `docs/render.md`, "CUDA path").

| item | CPU | Vulkan | CUDA exact | CUDA fast (not verified: fails 1e-3) |
|---|---|---|---|---|
| transformer step, 720 + 64 tokens | 9.9 s | 1.62 s | 1.42 s | 0.58 s |
| transformer step, 720 + 512 tokens | | 2.62 s | 2.07 s | |
| VAE decode 576x320 | 4.8 s | 1.6 s (reported by the Vulkan branch) | 0.68 s | 0.30 s |
| `render generate --engine flux --steps 2 --size 576x320`, end to end | | 18.3 s (reported by the Vulkan branch) | 13.9 s | |

Single runs; noise was not measured. The Vulkan end-to-end and VAE numbers are the ones its branch reports, not re-measured here.

## 19. Cold-expert deferral, Qwen3.6 (Linux, RTX 3050 4 GB, 2026-12-05 to 2026-12-07)

Deferral changes the output. On by default since 2026-12-05; `KATANA_MOE_DEFER=0` is the exact mode. Since 2026-12-07 the default
defers all cold experts (`KATANA_MOE_DEFER_MASS=1`); from 2026-12-06 to 2026-12-07 it was the mass budget 0.5.

**Speed and drift.** Q4_K_M, three prompts, 96 generated tokens, greedy, the exact run's tokens forced on every variant,
`KATANA_NOHEAT=1`, single runs (speed noise about +-1 tok/s).

| variant | mean KL per token (p1 / p2 / p3) | argmax agreement | tok/s (p1 / p2 / p3) |
|---|---|---|---|
| exact | - | - | 22.2 / 22.6 / 24.0 |
| defer all cold experts (default) | 4.1e-2 / 4.6e-2 / 4.9e-2 | 0.958 / 0.948 / 0.896 | 28.4 / 30.5 / 29.3 |
| mass budget 0.5 | 1.3e-2 / 4.6e-3 / 2.1e-2 | 0.958 / 0.969 / 0.948 | 27.7 / 28.6 / 29.8 |

Mass 0.5 is +24% to +27% over exact on these runs and defer all +25% to +35%. The other budgets and variants are in `handoff.md`.

**Speed in the agent configuration** (2026-12-07). `KATANA_CTX=131072` (attention on the CPU), the real heat file (a copy, restored
before each run), a 1833-token prompt (a codebench C task with its sources), 300 generated tokens, the exact run's tokens forced on
every variant, order a b e e b a under one hold of the model lock, machine load 6-7.

| variant | tok/s (two runs) | over exact |
|---|---|---|
| exact | 22.4 / 22.0 (the unforced reference run: 22.1) | - |
| mass budget 0.5 | 25.6 / 26.2 | +17% |
| defer all cold experts (default) | 27.4 / 27.4 | +24% |

One prompt, two runs per variant. Per-token verification of the deferred step (branch `worktree-agent-a7ee09b8f832b57e7`, not
merged) measured 0-10% over exact in agent trajectories and was dropped.

**Task level (`katana codebench`).** Exact and deferred sides alternate in blocks, one attempt per task, 900 s limit.

| run | tasks | exact | deferred | only deferred / only exact | exact sign test | mean seconds per task, exact / deferred |
|---|---|---|---|---|---|---|
| defer all cold experts (default) | 100 | 74 | 75 | 5 / 4 | p = 1.00 | 147.5 / 166.2 |
| mass 0.5: the 32 newest tasks and 9 earlier time-outs | 41 | 29 | 25 | 3 / 7 | p = 0.34 | 270.7 / 296.3 |
| exact against exact (both columns exact), the same 41 tasks, 2026-12-07 | 41 | 29 | 26 | 1 / 4 | p = 0.38 | 311.0 / 385.7 |

Neither difference is significant, and two runs of exact mode differ from each other as much as the mass 0.5 run differs from
exact. The second set is not a random sample of the benchmark. Defer all was not run on the 41-task set. Wall time per task was
not lower with deferral: the two sides take different paths and generate different amounts of text, and in the exact-against-exact
run the two sides differ by 25% in mean seconds, so wall time per task does not measure the engine here.

## 20. Qwen4-35B-A3B against Qwen3.6-35B-A3B, speed and codebench subset (Linux, RTX 3050 Laptop 4 GB, 2026-12-09)

Owner decided on 2026-12-09 that Qwen4-35B-A3B replaces Qwen3.6-35B-A3B as the reference model (`CLAUDE.md`), after
the template and pre-tokenizer blockers were fixed (`handoff.md`, same date). This section checks that Qwen4 is not
worse before trusting it as the default: speed with the same real prompt, then a codebench subset covering code,
news, qa and web. Everything under `tools/heavy.sh`, one model at a time.

**Speed.** `katana chat <model> @prompt 200 0` (greedy), same ~500-token Portuguese agent-task prompt (a real
`mdhtml` task instruction plus the file stub), `KATANA_CTX=4096`. Two alternating rounds per condition (A B B A);
Qwen3.6's heat file was snapshotted and restored before each of its rounds (Qwen4 had no heat file yet: first real
use of the shard/tier path on this model). The qwen4exp loader reports `mixers e DeltaNet nao foram para a placa (8
de 3604 MB): geracao na CPU` on every run: on this card, Qwen4's Q8_0 dense mixers and DeltaNet are not supported by
the Vulkan path yet, so generation runs on the CPU even when the GPU is free; Qwen3.6 uses the GPU (Vulkan expert
cache plus dense products) normally.

| condition | Qwen3.6 prompt tok/s | Qwen3.6 gen tok/s | Qwen4 prompt tok/s | Qwen4 gen tok/s |
|---|---|---|---|---|
| default backend, round 1 | 77.4 | 24.1 | 22.3 | 4.3 |
| default backend, round 2 | 22.4 | 4.2 | 77.8 | 31.4 |
| `KATANA_CPU=1`, round 1 | 18.8 | 11.4 | 21.5 | 4.1 |
| `KATANA_CPU=1`, round 2 | 3.4 (outlier, see below) | 1.8 (outlier) | 16.0 | 2.5 |

(Rows show A1/B1 then B2/A2 in run order; read Qwen3.6 and Qwen4 columns independently, not left-to-right as a
single round.) The `KATANA_CPU=1` round 2 Qwen3.6 numbers are an outlier: machine load average was 18-20 and swap
was at 100% (8/8 GB) during that run, against 6-9 load and partial swap for every other row; excluded from the
conclusion below, not hidden (raw lines in `chat_speed_results.txt`, not committed, scratch only).

Reading the clean rows: under the **default backend** (GPU present, as a real user would run it), Qwen4 generates
at 4.2-4.3 tok/s against Qwen3.6's 24.1-31.4 tok/s - **about 6-7x slower** - because Qwen4 falls back to the CPU
entirely while Qwen3.6 uses the GPU. Under **`KATANA_CPU=1` forced on both** (apples to apples, same backend), the
one clean pair (round 1: Qwen3.6 11.4 against Qwen4 4.1 tok/s) still shows Qwen4 **about 2.8x slower**, so part of
the gap is the Vulkan path missing Qwen4's Q8_0 mixers and part is the architecture itself (55.5B total parameters
against 34.7B, same 256-expert/8-active MoE shape and layer count, but heavier dense projections per the
qwen4exp loader; matches the open item already in `handoff.md`, "dense Q8_0 projections take more time than the
experts on the CPU").

**Quality (codebench subset).** Full 132-task codebench did not fit this session (one task alone, `c-ini-quotes`,
used its full 900 s budget on both models); ran the 8-task subset that covers the four categories the owner asked
for (2 tasks each): `mdhtml`, `c-ini-quotes` (code), `news-kernel`, `news-python` (news), `qa-math`, `qa-units`
(qa), `web-json`, `web-report` (web). One attempt per task, `--timeout 900`.

| category | task | Qwen3.6 | Qwen4 |
|---|---|---|---|
| code | mdhtml | fail (148s) | **PASS (889s)** |
| code | c-ini-quotes | fail, TIMEOUT (901s) | fail, TIMEOUT (902s) |
| news | news-kernel | PASS (76s) | PASS (171s) |
| news | news-python | PASS (88s) | PASS (211s) |
| qa | qa-math | PASS (37s) | PASS (84s) |
| qa | qa-units | fail (34s) | **PASS (108s)** |
| web | web-json | PASS (129s) | PASS (194s) |
| web | web-report | PASS (71s) | PASS (266s) |

Solved: Qwen3.6 5/8, Qwen4 7/8 (`katana codebench compare`: newly solved by Qwen4 `mdhtml` and `qa-units`, nothing
lost; exact sign test p = 0.50, the tool's own line says to treat it as noise at 8 tasks). Mean seconds per task:
Qwen3.6 185.7, Qwen4 353.1 (slower, consistent with the CPU-fallback speed above). Mean tool calls: Qwen3.6 15.2,
Qwen4 9.6 (fewer calls). Mean generated tokens: Qwen3.6 1122.2, Qwen4 911.5. By the project's own rule for
lossy-technique defaults (no task-level loss is enough to keep something on), Qwen4 shows no loss and two gains
here, but 8 tasks is far too few to call this a real quality result; a full codebench pass is still open.

**Verdict.** Speed: Qwen4 is clearly slower than Qwen3.6 on this machine, by about 6-7x under default settings
(no Vulkan support yet for Qwen4's Q8_0 mixers/DeltaNet, so it never touches the GPU) and by about 2.8x even
forcing both to the CPU. Quality: on this small 8-task sample Qwen4 did not lose on any task and solved two more
than Qwen3.6, but the sample is too small to be a real measurement either way. Per the owner's instruction, this is
reported as is; whether the speed regression blocks using Qwen4 as the default is the owner's call, not made here.
Open follow-up (not done in this session): Vulkan/CUDA support for Qwen4's Q8_0 mixers and DeltaNet, and a full
132-task codebench pass on both models once that exists or once the CPU path is faster.

**Superseded by section 21.** The Vulkan fix listed as a follow-up above was done the same day (commit `b52062a`);
section 21 redoes this comparison with the GPU actually in use on both models. Short version: the speed gap shrank
(about 6-7x to about 3.4x on generation) but did not close.

## 21. Qwen4-35B-A3B against Qwen3.6-35B-A3B, redone with the Vulkan fix (Linux, RTX 3050 Laptop 4 GB, 2026-12-09)

Section 20 measured Qwen4 falling back entirely to the CPU; that was a bug (`vk_qwen4exp.c` refused the Q8_0/F32
tensor types Qwen4 needs on the card), fixed the same day (commit `b52062a`). This section redoes the same
comparison with the fix in place, GPU on by default for both models, per the owner's instruction never to compare
an unfinished path. Same method as section 20: `katana chat <model> @prompt 200 0` (greedy), the same ~500-token
Portuguese agent-task prompt (`mdhtml` instruction plus the file stub), `KATANA_CTX=4096`, Qwen3.6's `.heat` restored
from a snapshot before each of its rounds. Everything under `tools/heavy.sh`.

**Speed.** Every round confirmed the GPU path is real now: Qwen4 prints `GPU: Vulkan ... qwen4exp, geracao: mixers e
DeltaNet, atencao de 10 camadas, roteador de 40, compartilhado de 40, 2177 MB` (no more CPU-fallback line), and
Qwen3.6 prints its usual `GPU: Vulkan ... grafo completo do qwen35moe ..., 2850 MB usados`. Qwen4 still has no
`.heat` file of its own: the expert-heat mechanism (`heat_save`/`heat_load` in `src/engine/vk_dense.c`) belongs to
the dense/qwen35moe Vulkan path; Qwen4 uses a different one (`vk_qwen4exp.c`/`q4g`) that does not write one, so
"restore the `.heat` before each round" only applies to Qwen3.6 here - not a bug, an architecture difference.

The machine was shared with two unrelated CPU-heavy builds during this session (first a `cc1plus` job, then a
`clang++` one; neither is katana - `pgrep -af "katana agent|katana chat|katana serve"` found no real katana process
before starting). Per the owner's standing instruction for outliers, every round measured while 1-minute load
average was above ~15 was treated as contaminated and dropped from the conclusion, kept only as a note; the clean
rounds were re-run once load fell back under 10 (the same range, 5-9, used as "clean" in section 20 and earlier
sections).

Dropped as contaminated (not used below, kept for the record): first full alternation A1/B1/B2/A2 at load 21.76 to
37.42 (Qwen3.6 fell to 14.6/5.3 tok/s, Qwen4 to 7.2/4.2 and 8.3/3.6 tok/s prompt/generation - even Qwen3.6, unchanged
code, was far below its own clean numbers, so the contamination explains it, not the model); then, in the retry, the
B2/A2 pair at load 14.71/21.43 (Qwen3.6 fell to 5.9 tok/s generation at load 21.43). Raw lines: `speed_results2.txt`
and the B2/A2 rows of `speed_results3.txt`, scratch only, not committed.

Clean rounds kept (load 1-minute between 7.08 and 9.14, same range as section 20's clean baseline):

| round | model | load (1m) | prompt tok/s | generation tok/s |
|---|---|---|---|---|
| A1 | Qwen3.6 | 8.11 | 54.6 | 28.8 |
| A3 | Qwen3.6 | 9.14 | 40.7 | 28.4 |
| B1 | Qwen4 | 7.08 | 19.2 | 5.0 |
| B3 | Qwen4 | 8.96 | 19.9 | 12.0 |

Mean generation: Qwen3.6 28.6 tok/s (28.4-28.8, tight), Qwen4 8.5 tok/s (5.0-12.0, much noisier - 2.4x spread between
its own two clean rounds, against Qwen3.6's two clean rounds differing by 1.4%). Qwen4 is **about 3.4x slower on
generation on average** (range 2.4x-5.8x across the two pairings) and **about 2.4x slower on prompt** (mean 47.6 x
19.6 tok/s). Against section 20's broken measurement (about 6-7x slower under default settings, because Qwen4 never
touched the GPU there): the fix roughly **halved the gap, but did not close it**. Qwen4's own architecture note
(`docs/new-models.md`, "Qwen4-35B-A3B") already flagged the likely reason - the dense Q8_0 projections
(`attn_qkv_gate` alone is 25M weights per DeltaNet layer) cost more than the routed experts, and the Vulkan fix only
moved the mixers/DeltaNet/attention/router/shared-expert onto the card, not the rest of the dense path.

**Quality (codebench, 19 of 132 tasks).** The full 132-task pass still does not fit a session at these speeds (one
task, `c-ini-quotes`, used its full 900s budget on both models again). This time the subset is larger than section
20's 8 tasks and covers every `qa-*` and `web-*` task that exists (4 of 4 each - there is no larger qa or web subset
to run), 4 of the 9 `news-*` tasks, and all 7 of the original code/terminal tasks that need no internet (`mdhtml`,
`c-ini-quotes`, `kvstore`, `ledger`, `sh-backup`, `find-port`, `log-top`): 19/132 tasks overall, not a full pass.

| category (n in catalog) | tasks run | Qwen3.6 | Qwen4 |
|---|---|---|---|
| code (7 of 7 no-internet tasks) | mdhtml, c-ini-quotes, kvstore, ledger, sh-backup, find-port, log-top | 5/7 | 5/7 |
| news (4 of 9) | news-kernel, news-python, news-dolar, news-selic | 4/4 | 3/4* |
| qa (4 of 4, all that exist) | qa-math, qa-units, qa-ptbr, qa-world | 3/4 | 4/4 |
| web (4 of 4, all that exist) | web-json, web-report, web-follow, web-longdoc | 4/4 | 4/4 |
| **total** | 19 tasks | **16/19** | **16/19** |

\* `news-selic` failed for Qwen4 only because its setup step hit `HTTP Error 304: Not Modified` (a conditional-GET
cache artifact from fetching the same URL twice in the same session) - the agent never got a real task, 0 tool
calls, 0 tokens. It is not a model failure; dropping it from both sides (it passed cleanly for Qwen3.6 the first
time) gives Qwen3.6 15/18 and Qwen4 16/18 on the 18 tasks that both actually attempted.

`katana codebench compare`: newly solved by Qwen4: `mdhtml`, `qa-units` (both also newly solved in section 20's
8-task sample). Lost by Qwen4: `kvstore` (new, section 20 did not test it), `news-selic` (the artifact above, not a
real loss). Exact sign test p = 1.00 (19 tasks, the tool's own line says to treat this as noise either way). Mean
seconds per task: Qwen3.6 204.4, Qwen4 262.5 (ratio 1.28x, down from section 20's 1.90x - consistent with the speed
gap shrinking). Mean tool calls: Qwen3.6 14.5, Qwen4 10.4 (fewer, same pattern as section 20). Mean generated
tokens: Qwen3.6 1412.8, Qwen4 822.1. Wall clock for the whole run: Qwen3.6 ~65 min, Qwen4 ~83 min for 19 tasks each.

**Verdict.** Speed: the Vulkan fix is real and worth keeping (Qwen4 now actually uses the GPU, and the gap went
from about 6-7x to about 3.4x slower on generation), but it did **not** make Qwen4 competitive with Qwen3.6 on this
card - it is still clearly slower, with much noisier generation speed round to round (5.0-12.0 tok/s clean, against
Qwen3.6's steady ~28.5). Quality: same total (16/19 both), different tasks (Qwen4 gains `mdhtml`/`qa-units`, loses
`kvstore`; the apparent `news-selic` loss is a setup artifact, not the model) - at 19 of 132 tasks and p=1.00 this is
still noise, not a real quality verdict either way. Whether the remaining 3.4x speed gap blocks using Qwen4 as the
default is the owner's call; this section only measures and reports, same as section 20. Open follow-up (not done
here): the rest of the dense Q8_0 path on the card (would likely close more of the gap), and a full 132-task
codebench pass once speed allows it.
