# Research: data movement across the hardware and algorithms that activate only what matters

Written on 2026-11-28. Research and proposals: most of this document is unimplemented. Exceptions tagged
**[measured]** below: P8, point (d) (a standalone kernel benchmark on the real phone, not wired into the engine), and
P1+P2+P3, implemented behind switches (all off by default) the same day, with a correctness check (KL and top-1
agreement of the next-token distribution against the unmodified engine, `katana selftest --deep`) in each of their
own sections and the full writeup in `docs/optimization-roadmap.md` section 4. P5, P6 and P7 were implemented and
measured the same day too (also in `expert_tier.c`/`vk_moe.c`/`vk_dense.c`; see their own sections and
`docs/optimization-roadmap.md` section 4) - none of the three changes what the router picks or what gets computed,
only cache residency, prefetch targets and page/thread placement, except two sub-switches that measurement found
do change output (`KATANA_EXPERT_HEATW`/`KATANA_EXPERT_GHOTW` under P5(b)), which default off because of that.
Every other number is tagged as one of:

- **[katana]** measured earlier in this project (source: `knowledge.md`, `optimization-roadmap.md`, `handoff.md`);
- **[paper]** reported by the cited paper, on its own hardware and baselines (not comparable across papers);
- **[spec]** from a public specification or data sheet (theoretical ceiling, not what a program gets);
- **[estimate]** my own arithmetic or an order-of-magnitude figure from general knowledge; treat as a hypothesis.

Naming: research systems are cited by the title of their paper, because that is the only way to cite them. Shipping
inference engines are not named, as in the rest of the docs ("reference engine").

The request behind this document, in the owner's words: *"ativar o que realmente importa para responder a pergunta,
não é ativar todos os neurônios, mas enviar direto para o neurônio certo"*.

Target hardware (the proposals are judged against these two machines only):

| | Notebook | Phone |
|---|---|---|
| CPU | i7-11800H, 8 cores / 16 threads, AVX-512 VNNI | Exynos 1580 (s5e8855): 1 Cortex-A720 at 2.9 GHz + 3 A720 at 2.6 GHz + 4 A520 at 1.95 GHz [spec] |
| GPU | RTX 3050 Laptop, 4 GB VRAM, behind PCIe | Xclipse 540 (Vulkan, no cooperative matrix), shares the system memory |
| RAM | 64 GB DDR4 | 7.6 GB total, about 5.4 GB free |
| Storage | NVMe | UFS 3.1 [spec] |
| Working model | Qwen3.6-35B-A3B Q4_K_M: 22 GB, of which 18.3 GB are routed experts; 40 layers x 256 experts, 8 active, 1.96 MB per expert | same file |

---

## 1. How the data moves, and where the latency is

### 1.1 The tiers, with numbers

| Hop | Throughput | Latency of one access | Source |
|---|---|---|---|
| L1d (48 KB per core, notebook) | n/a | about 1 ns (4-5 cycles) | [spec] size, [estimate] latency |
| L2 (1.25 MB per core, notebook) | n/a | about 3-4 ns | [spec] size, [estimate] latency |
| L3 (24 MB shared, notebook) | n/a | about 10-15 ns | [spec] size, [estimate] latency |
| RAM, sequential stream (notebook) | 20-24 GB/s effective; 27-33 G weights/s on cold Q4_K weights | n/a | [katana] |
| RAM, DDR4-3200 dual channel ceiling | 51.2 GB/s | n/a | [spec] |
| RAM, random access that misses cache and TLB | n/a | about 70-100 ns, plus a page walk | [estimate] |
| First touch of a mapped-file page already in the page cache | n/a | about 2.5 us per 4 KB page | [katana] |
| NVMe, one 0.59 MB direct read, 1 in flight | 0.69 GB/s | about 0.85 ms | [katana] |
| NVMe, 16 reads in flight | 1.3 GB/s (0.59 MB blocks), 2.2 GB/s (1.77 MB blocks) | n/a | [katana] |
| NVMe, 8 experts of one layer through the `.exb` bundle | 3.2 GB/s | 4.4 ms for the 8 | [katana] |
| NVMe, a 4 KB random read at queue depth 1 | n/a | about 50-100 us | [estimate] |
| RAM to VRAM over PCIe, one expert (2.8-3.6 MB) | about 4 GB/s effective | about 0.75 ms | [katana] |
| PCIe ceiling | 7.9 GB/s (Gen3 x8), 15.8 GB/s (Gen4 x8) | n/a | [spec]; the link of this card was not read (`lspci -vv`) |
| VRAM, weights read by the product kernels | about 78 GB/s (Qwen 1.5B: 0.85 GB per token) | n/a | [katana] |
| GPU kernel launch, OpenCL | n/a | 22-25 us host time each | [katana] |
| GPU dispatch, Vulkan, recorded graph | n/a | 1.5-2.4 us each; 156 us if the host waits after each | [katana] |
| Expert on the CPU (already in RAM) | n/a | 0.15-0.5 ms | [katana] |
| Phone RAM (LPDDR5) | 25.6 GB/s ceiling at 6400 Mb/s x 32 bits; 10-20 GB/s is what programs usually get | n/a | [spec] ceiling, [estimate] practical; **not measured on the A56** |
| Phone UFS 3.1 | 2.9 GB/s line rate (2 lanes x 11.6 Gb/s); the SliceMoE paper models it at 1.25 GB/s | about 100-200 us for a small random read at depth 1 | [spec], [paper], [estimate]; **not measured on the A56** |
| Energy per bit, flash vs. DRAM (phone) | 103 pJ/bit vs. up to 1.5 pJ/bit, about 70x | n/a | [paper] SliceMoE's hardware model |

### 1.2 What these numbers say

1. **The latency cliffs are at the tier boundaries, not inside a tier.** Running a cold expert on the CPU costs
   0.15-0.5 ms; uploading it to VRAM costs 0.75 ms; reading it from NVMe costs about 0.5-1 ms *when eight are read in
   parallel* and about 3 ms alone [katana, 3 x 0.85 ms before the bundle]. The engine already follows the right rule
   ("the token never waits for a load"). The remaining stall is the SSD tier, where the token has no alternative but to
   wait, and that is the case on the phone for almost every token (1.4).
2. **One expert matrix fits in L2, one expert does not.** Gate, up and down are 0.59 MB each [katana]; L2 is 1.25 MB.
   The eight experts of a layer are 15.7 MB against 24 MB of L3. A Q2_K cold copy of a whole expert is about 1.1 MB
   [estimate from 2.6 vs. 4.85 bits per weight] and fits in L2 whole. This is why prefetching one layer ahead into L3
   (`expert_pf.c`) is the right granularity and why a smaller cold format helps even when the bytes are in RAM.
3. **An expert is almost exactly one 2 MB huge page.** With 4 KB pages an expert spans about 480 pages; a token touches
   320 experts, about 150,000 distinct pages, far more than a second-level TLB holds (about 2,000 entries [estimate]).
   Every expert product therefore starts with a run of page walks. See proposal P7.
4. **PCIe is not a throughput problem here, it is a decision problem.** At about 4 GB/s effective the bus could move
   the 627 MB of experts a token uses in about 150 ms, which is longer than the token itself (70-90 ms). So experts can
   never follow the token over PCIe; only a *prediction* of the topic can live in VRAM. That is what the heat cache does,
   and `knowledge.md` section 4 measured its ceiling (83% of uses with 25% of the experts resident, same topic).
5. **On unified memory "where the bytes are" stops being the question.** The phone has no PCIe hop: a buffer visible to
   the GPU is the same DRAM the CPU reads. Three consequences: (a) there is no upload cost, so a VRAM-style expert
   cache with eviction is pure overhead there; the decision becomes "which device runs this product"; (b) CPU and GPU
   compete for the same memory bandwidth, so running cold experts on the CPU "while the GPU works" is no longer free;
   (c) a second copy of a weight in a GPU layout doubles its cost against the 5.4 GB budget. See proposal P8.
6. **The fixed cost per GPU launch matters only for tiny models** [katana, roadmap section 1]. For the working model
   the limit is weight bytes read per token, on both devices. Any technique that does not reduce *bytes read per token*
   or *bytes that miss a tier* has a low ceiling.

### 1.3 Where the bytes of one token go (Qwen3.6, [estimate] from the model's shape)

| Part | Weights read per token | Share |
|---|---|---|
| Routed experts: 40 layers x 8 x 3.1 M | about 1.0 G | about 1/3 |
| Attention / DeltaNet projections and the shared expert | about 1.5 G | about 1/2 |
| Output head: 248,320 x 2,048 | about 0.5 G | about 1/6 |

This agrees with two project measurements: the routed experts were 24% of a 5-position CPU pass and the dense
projections 56% [katana, roadmap 7.1], and a logits row costs about 0.15 of a plain token on the CPU [katana, roadmap 7.1].
Two readings: the routed experts are the only part the model itself already makes sparse, and they are only a third
of the reads; the output head is the largest *single* dense product and nothing in the roadmap targets it (P4).

### 1.4 The phone is an I/O-bound machine for this model ([estimate], to be confirmed by the phone tests)

The non-expert part of the file is about 3.7 GB (22 - 18.3). With 5.4 GB free, about 1.5 GB is left for experts:
roughly 750 experts at Q4_K, 7% of the 10,240. The project's own hit-rate table gives about 62% at 10% residency
(LRU, one shared set) [katana, `knowledge.md` 5c (a)], so at 7% at least 40% of the 320 expert uses of a token miss:
about 130 reads, about 250 MB per token at Q4_K (about 140 MB with Q2_K cold copies). At 1-2 GB/s that is 70-250 ms of
storage time per token before any arithmetic. On the phone, **the only techniques that matter first are those that
remove misses or make a miss smaller**: P1, P2, P3, P5 and P6. On the notebook (64 GB, everything resident) the same
techniques matter for a different reason: they move work from the CPU cold-expert path (11-14 ms per token [katana,
roadmap 3.2]) to the GPU, or remove it.

---

## 2. "Activate only what matters": the levels at which a model can be made selective

| Level | What is selected | Literature | State in katana |
|---|---|---|---|
| Which experts | the router's top-K | MoE itself | native; heat cache (roadmap 4), tiers (`expert_tier.c`) |
| Which experts are *worth a miss* | routing biased toward what is resident | Cache-Prior (2412.00099), CECAR (NeurIPS 2026) | absent: **P2** |
| How many experts | fewer than K when the gate is concentrated | HOBBIT (2411.01433), LExI (2509.02753), "Don't Skip the Baseline" (2610.28369), MoBiLE (2510.12357) | absent: **P1, P3** |
| At which precision | bits per expert, per use | HOBBIT, SliceMoE (2512.12990), EdgeMoE (2308.14352) | by heat only (KTNEXB02, handoff 2026-11-28): **P1** extends it |
| Which bytes are resident for a topic | per-domain expert sets | MoE-Infinity (2401.14361), task-specific expert pruning (2206.00277), SliceMoE warm-up | per-model heat file only; per-session heat evaluated and dropped (`knowledge.md` 5b): **P5** |
| Which neurons inside an expert | rows of gate/up/down | CATS (2404.08763), Deja Vu (2310.17157), PowerInfer (2312.12456) | measured as **not viable on a dense model** (`knowledge.md` 4); not measured inside experts: **P9** |
| Which vocabulary rows | shortlist of the output head | SVD-softmax (NeurIPS 2017), Learning to Screen (ICLR 2019) | absent: **P4** |
| Which layers | early exit, layer skipping | LayerSkip (2404.16710), SWIFT (2410.06916), DEL (2504.05598), FlexEE (2609.17008), Mixture-of-Depths (2404.02258), Router-Tuning (2410.13184) | absent; the draft/verify machinery exists (`lookup.c`): **P12, P13** |
| Which tokens are computed at all | drafts from the context | prompt lookup | done, off by default (roadmap 7.1) |

The honest summary of the literature: on a model that was **not trained for it**, selectivity works where the model
already has a discrete choice (experts, vocabulary shortlist, cache residency) and works poorly where the choice has to
be imposed afterwards (neurons of a SiLU network, layers of a network without exit training). The project's own
measurement on a dense model (50% of neurons kept, 45% of predictions change) is the same result the sparsity papers
get: Deja Vu and PowerInfer depend on ReLU-family activations or on models retrained to be sparse (ProSparse,
2402.13516). So the proposals below spend the effort on the first kind.

---

## 3. Proposals, in priority order

Effort: small = days, one file; medium = a week or two, several files; large = a format or a backend.
"Changes output" means the logits differ from today's by more than rounding, so the proposal needs a switch and a
quality check (KL of the next-token distribution and top-1 agreement against the unmodified engine, on the project's
own text; `selftest --deep` already computes both) before the owner decides its default.

### P1. Gate-weight-aware treatment of experts that are not resident (precision and skip by importance)

- **Solves.** The cost of a miss. Today a selected expert that is not in VRAM always runs in full on the CPU, and one
  that is not in RAM is always read; the cold Q2_K copy is chosen by the expert's *heat*, not by how much this token
  needs it.
- **Idea.** The 8 gate weights of a token are far from equal. Sort the selected experts by gate weight and define, for
  the expert at rank i, s_i = the sum of the (normalized) gate weights of the experts ranked above it. Then:
  s_i <= T1: run at full precision whatever it costs; T1 < s_i <= T2: if it is not resident, use the low-precision
  copy; s_i > T2: if it is not resident, skip it. The top-ranked expert is always full precision. Resident experts are
  never degraded, so a token whose experts are all hot is bit-identical to today.
- **Grounding.** HOBBIT (2411.01433): the gate weight correlates 0.99 with the norm of the expert's output; with
  T1 = 0.6 and T2 = 0.9 on a top-2 model about 67% of the misses load at high precision, 30% at low and 3% are
  skipped; accuracy loss at most 1% on its two benchmarks; 2.3-3.9x over prior offloading systems on a 24 GB card
  and 3.6-9.9x on a unified-memory board [paper]. SliceMoE (2512.12990) applies the same rule on a phone-class memory
  model: only the 0-2 highest-scoring experts of a token get the full-precision slice [paper]. EdgeMoE (2308.14352) is
  the earlier form (bit width per expert by importance). The thresholds of those papers are for K = 2 and do not
  transfer to K = 8; they have to be chosen here.
- **Already in katana.** The two copies exist (`.exb` hi and Q2_K cold records), the Q2_K kernel is in the fast path
  (commit `07c539c`), and `et.ghot` tracks heat per (layer, expert). Missing: the gate weight reaching the arena's
  choice of record, and the skip.
- **Applicability.** Notebook: applies to the CPU cold path (an expert not in VRAM can run from a Q2_K copy kept in
  RAM: about 1.8x fewer bytes through a bandwidth-bound kernel [estimate]) and to the skip. Phone: directly reduces the
  bytes per miss and the number of misses; this is where it is worth the most.
- **Effort.** Small to medium: `moe_route` already has the weights; the arena read path already picks between two
  records. Open point: whether to renormalize the remaining gate weights after a skip (decide by the KL check).
- **Changes output.** Yes, only on tokens with a miss.
- **Priority: 1.**
- **Update [measured] (2026-11-28): implemented behind `KATANA_GATE_SKIP` (default off), `KATANA_GATE_T1`/`_T2`
  (default 0.6/0.9), in `moe_route` (`src/engine/vk_dense.c`) plus the arena side (`et_bx_pick`/`et_wrap` in
  `src/engine/expert_tier.c`). The open point above is resolved: renormalize (scale the survivors back up to the
  mixture's mass before the skip) rather than let the sum drop, for the same reason `moe_norm` renormalizes in the
  first place — a systematic shrink would bias every skipped token's residual update low, which is a worse and less
  defensible failure mode than a renormalized mixture over fewer experts. Skip is realized for real: a skipped,
  non-resident expert is never queued for a fetch in `et_wrap` (confirmed by a new counter, `KATANA_GATE_SKIP:
  N especialistas pulados` in `expert_tier.c`'s report); it reuses another already-fetched expert's Mats as a
  placeholder (weight already zero, so the result is discarded, and nothing uninitialized is ever read). Cold is
  realized by overriding the arena's existing heat-based hi/cold choice for that one fetch; both only apply to calls
  with one token (`n_x == 1`, i.e. decode, not batched prefill, where the same fetch would otherwise have to serve
  several tokens' conflicting decisions). Resident experts are untouched by construction (the arena's hit path never
  consults `et_bx_pick`). **Correctness check** (`katana selftest --deep`, CPU-only, `KATANA_EXPERT_RAM=2`, 16 tokens
  of the project's own text, comparing against a reference saved by a separate process with every switch at default):
  gate-skip alone (T1/T2 default) gave KL 2.00e-01 mean / 5.33e-01 max, 9 of 16 top-1 choices flipped (6 by more than
  the margin `selftest --deep` treats as a tie), and the arena's own counter showed 204 experts actually skipped
  (never fetched) over the run — the mechanism is real and its effect is large, not negligible. Combined with P2+P3
  (section 6's order): see P3's update for the joint table. **Decision: stays off by default** — this is far past the
  `katana selftest --deep` precedent for "too risky" (`KATANA_MOE_ROWS8`, roadmap 3.3, stayed off at KL ~1e-3 and 1
  flip in 16; this is two orders of magnitude worse at the thresholds tried). Milder thresholds were not swept; see
  `docs/optimization-roadmap.md` section 4 for the full writeup and a second, degenerate run (gate-skip alone with no
  resident experts at all) that confirms the mechanism's sensitivity to T1/T2 directly (0 effect at 0.6/0.9, KL 7.96e-01
  and 10/16 flips at 0.3/0.5, same tokens).

### P2. Cache-aware routing: let residency break near-ties in the router

- **Solves.** The number of misses, at the source. Many router decisions are near-ties (the deep `selftest` already
  counts "router near-ties"); choosing the resident expert among near-equal candidates costs almost no quality and
  removes a miss.
- **Idea.** Before the top-K: z' = z + lambda * D * m, where m is the mask of resident experts (VRAM slots on the
  notebook, arena on the phone), D is a running average of the layer's logit range (max - min), and lambda in [0, 1]
  is the single knob. Select the top-K by z'; compute the mixing weights from the **unmodified** z. Optionally the
  top-J by z are always kept.
- **Grounding.** "Mixture of Cache-Conditional Experts" (2412.00099, Qualcomm AI Research): training-free; at
  lambda = 0.5 the miss rate went from 35% to 16% on one model and from 28% to 7% on another, for a perplexity increase
  of 0.1% to 3% depending on the model; up to 2x tokens/s on two Android phones against plain routing with an LRU
  cache; a *learned* prior was not notably better than this one [paper]. CECAR (NeurIPS 2026 poster) argues that the
  hit rate is bounded even under the optimal (Belady) eviction and that a binary resident/not-resident bias can make
  routing unstable; it predicts reuse distance instead [abstract only; not read in full].
- **Already in katana.** No. The hit-rate ceiling measured here (83% of uses at 25% residency, same topic) is the
  ceiling *with the router untouched*; this proposal is the only item in this document that moves that ceiling.
- **Applicability.** Both. On the phone it attacks the dominant cost (1.4). On the notebook it shifts expert work from
  the CPU to the GPU. Caveat on the notebook's Vulkan path: when the router runs on the GPU the mask must be a small
  buffer updated when slots change.
- **Effort.** Small on the CPU router (one add before the selection); medium where the router is on the GPU.
- **Changes output.** Yes, every token, by an amount set by lambda. lambda = 0 is today's behavior.
- **Interaction with P1.** They compose: P2 lowers how often a miss happens, P1 lowers what a miss costs. Tune P2 first;
  it changes which experts are missed.
- **Priority: 1.**
- **Update [measured] (2026-11-28): implemented behind `KATANA_MOE_CACHE_LAMBDA` (float, default 0 = off), in
  `moe_route` (`src/engine/vk_dense.c`). m is read straight from whichever residency source is active and
  authoritative for that layer/expert at the time of the call — the VRAM heat cache (`gx.slot`) when the GPU path is
  up, else the RAM arena (`et.where`, via a hook `expert_tier.c` registers) when `KATANA_EXPERT_RAM` is on, else 1
  for everyone (no tier, no bias, lambda is a true no-op) — never D's own layer-local range as a stand-in for "no
  information". D is an EMA of the per-layer range of the *selection* score (post gate-bias, pre top-K), decay 0.95.
  mixing weights are untouched (come from the unmodified softmax/sigmoid probabilities, as specified). **Correctness
  check**, same method as P1 (CPU-only, `KATANA_EXPERT_RAM=2`, 16 tokens, separate-process reference): lambda = 0.5
  alone gave KL 1.06e-01 mean / 3.35e-01 max, 3 of 16 top-1 flips (1 past the tie margin) — and, as intended, raised
  the arena's hit rate for that run from 80.5% (off) to 97.7%, confirming the bias does pull routing toward resident
  experts, at a real and non-negligible quality cost at lambda = 0.5. **Decision: stays off by default** (lambda = 0),
  same reasoning as P1 — not swept for a milder lambda that might be safe; see `docs/optimization-roadmap.md` section 4.

### P3. Static reduction of K, per layer, as the baseline every dynamic rule must beat

- **Solves.** Establishes how much of the 8-expert budget this model needs at all, with almost no code.
- **Idea.** A global and a per-layer override of the number of active experts (K = 8 -> 7, 6, ...), weights
  renormalized over the kept ones.
- **Grounding.** "Don't Skip the Baseline" (2610.28369) compares four dynamic expert-skipping methods (importance
  scores, expert similarity, learned per-token allocators) against exactly this static reduction at matched compute, on
  Qwen3-30B-A3B and Gemma4-26B-A4B among others: the static baseline "is hard to outperform consistently", and the
  dynamic methods often lose to it [abstract; no numbers on the page read]. It also notes that skipping only saves
  time at small batch sizes, which is this project's case. LExI (2509.02753) chooses a different K per layer without
  data. NAEE (2402.14800) is the per-token skipping the comparison includes.
- **Why it is here and not P1.** A static cut degrades every token, hot or not. P1 degrades only misses. But without
  this baseline nobody can tell whether P1's thresholds are doing better than "just use K = 6", and the paper above says
  that is the usual mistake.
- **Already in katana.** No (`n_used` comes from the model).
- **Applicability.** Both. On the phone a "K = 6" mode is a 25% cut of expert reads with one integer.
- **Effort.** Small.
- **Changes output.** Yes.
- **Priority: 2** (do it together with P1, as its control).
- **Update [measured] (2026-11-28): implemented behind `KATANA_MOE_K` (global) and `KATANA_MOE_KL` (per layer,
  `"layer:k,layer:k,..."`, overrides the global), in `moe_route` (`src/engine/vk_dense.c`). Realized as a weight mask
  over the unchanged top-K selection (the K - Keff lowest-weight experts get weight 0, survivors renormalized back
  to the mixture's pre-cut mass) rather than a smaller top-K in the selection loop itself, so `sel[]` always keeps K
  distinct experts (no duplicate-selection or weight-sum invariants broken) and nothing downstream of `moe_route` had
  to change. This is the control's one real limitation as implemented: the masked experts are still fetched and
  computed, so **this does not yet save any bytes or time** — it only establishes, as intended, how much the model's
  output degrades from using fewer than 8 experts, as a number to compare P1/P2 against. Wiring an actual skip of the
  K - Keff experts' reads (same technique P1 uses for its own skip) is follow-up work, not done here. **Correctness
  check**, same method as P1/P2: K = 6 alone (CPU-only, `KATANA_EXPERT_RAM=2`, 16 tokens) gave KL 1.56e-01 mean /
  6.77e-01 max, 5 of 16 top-1 flips (3 past the tie margin) — the single biggest individual contributor of the three
  in this sample, confirming the paper's point that the static baseline is "hard to beat", though here that cuts the
  other way: P1 and P2 both have to do *at least* this well to be worth their extra complexity, and at the settings
  tried neither clearly beats it (P1 alone: 9 flips; P2 alone: 3 flips; see their own sections). **Decision: stays
  off by default** (`KATANA_MOE_K` unset), same reasoning as P1/P2. All three together (K = 6, lambda = 0.5,
  `KATANA_GATE_SKIP=1` at T1/T2 default): KL 4.67e-01 mean / 1.46e+00 max, 8 of 16 flips (7 past the tie margin) —
  worse than any single one alone, and P1's own skip counter dropped from 204 (alone) to 1 (combined): P2's bias
  already pulls resident experts into the surviving ranks and P3's cut removes two more before P1 even runs, so with
  all three on P1 has almost nothing left to do, yet the combination is still the worst case measured. Full writeup,
  the per-switch table and the testing-methodology note (a pre-existing confound in using the arena with
  `selftest --deep`'s own single-run reference, unrelated to P1/P2/P3, found while measuring this): `docs/optimization-roadmap.md` section 4.

### P1/P2/P3 revisited: why K = 8 of 256 degrades more than the papers suggest, and corrected formulas (2026-11-28)

Analysis only; nothing here is implemented or measured. It explains the measurements recorded in the P1-P3 updates
(paper settings: gate-skip alone KL 2.00e-01 / 9 flips in 16; lambda = 0.5 alone 1.06e-01 / 3; K = 6 alone
1.56e-01 / 5; all three 4.67e-01 / 8) and proposes formulas whose knob means the same thing at any K and N
(N = experts per layer).

**What the papers actually ran (checked in the full text today).** HOBBIT: Mixtral-8x7B and Phi-MoE, both K = 2;
T1 = 0.6 / T2 = 0.9 were chosen by profiling the score distribution of Mixtral only, with no sweep and no word on other
K [paper]. Cache-Prior (2412.00099): *not* only top-2. Mixtral (2 of 8), Phi-3.5-MoE (2 of 16), Qwen1.5-MoE
(4 of 60, plus shared experts) and DeepSeek-V2-Lite (6 of 64, plus shared experts). D is the per-layer running mean of
max(z) - min(z). The paper gives no rule linking lambda to K or N, and notes lambda = 0.8 already over-reuses cached
experts [paper]. The earlier statement in this document that it was measured only on top-1/top-2 models is wrong for
P2. SliceMoE: DeepSeek-V2-Lite and Qwen1.5-MoE, with a "single-head" threshold whose value is not stated [paper].
None of the three ran N = 256.

#### P1: the cumulative score is a statement about the *removed tail mass*, and K = 8 has many more tails

Let the normalized top-K weights be w_(1) >= ... >= w_(K), sum 1, and s_i = sum_{j<i} w_(j). HOBBIT's rule skips
rank i when s_i > T2. Because s_i is increasing, the skipped set is always a suffix {i0, ..., K}, and its mass is

    delta = sum_{i>=i0} w_(i) = 1 - s_{i0} < 1 - T2.

So the mass bound per (token, layer) is the same at any K: at most 0.1 for T2 = 0.9. The difference is in **how often**
the bound is reached and **how many experts** fall under T1:

- K = 2: the only candidate is rank 2, skipped iff w_(2) < 0.1, i.e. iff the router is nearly top-1 already. HOBBIT
  measured that on 3% of misses. Low precision applies iff w_(2) < 0.4: one expert, with at most 0.4 of the mass.
- K = 8: rank 8 (and often 7) is in the skipped suffix whenever the last one or two weights sum to < 0.1. For a
  top-8 renormalized softmax that is the *common* case, not the exception. If the weights were near-uniform
  (w ~ 1/8), the bottom expert alone is 0.125 and nothing is skipped. But the Qwen router is peaked: a typical profile
  such as (0.30, 0.20, 0.14, 0.10, 0.08, 0.07, 0.06, 0.05) already gives s_8 = 0.95 > 0.9, so rank 8 is skipped on
  every such token, and s_4..s_8 = 0.64..0.95 > 0.6 puts five of the eight experts in the low-precision class. The
  arena's 204 skips in 16 tokens agree with this: skips are routine, not rare.

The output error is what drives KL, not the mass bound itself. With renormalization, skipping suffix S changes the
expert-mixture output y = sum w_i y_i by

    dy = (delta / (1 - delta)) * (ybar_kept - ybar_S),   ybar_A = weighted mean of y_i over A.

To second order, KL(p || p') ~ (1/2) dlogits^T F dlogits (F = Fisher of the next-token distribution). If the
per-layer perturbations are roughly independent, they add:

    KL ~ c * sum_l E[delta_l^2 * ||ybar_kept - ybar_S||^2]                                  (1)

So what transfers between models is a **per-layer error budget times the event rate**, not a threshold on s. Under
K = 2, E[delta^2] is about 0.03 * (<0.1)^2, because 97% of the events are empty. Under K = 8 it is about
p_skip * (0.05..0.1)^2 with p_skip near 1, and it is summed over 40 layers. That is one to two orders of magnitude more
in (1), which matches the measured jump. The low-precision class adds a second term,
sum_{i in low} w_i^2 eps_q^2 ||y_i||^2 (eps_q = relative error of the Q2_K copy). At K = 2 it has one term with
w <= 0.4. At K = 8 it has up to five terms, each small, but they come with every miss.

**Corrected rule (candidate A, budgeted mass).** Replace the two absolute thresholds with a target KL and the
calibration constant of (1):

    skip the suffix S only while  delta_S <= delta_max,   delta_max = sqrt(KL_target / (c * L * p_miss))

(L = MoE layers, p_miss = fraction of (token, layer) pairs where the tail is non-resident). c is measured once from
data this project already has. P3's static cut is exactly a skip of the suffix {7, 8} on every token, so
c = KL(K=6) / sum_l E[delta_l^2 ||.||^2], with delta_l = w_(7) + w_(8) logged per layer. With KL_target = 1e-3 (the
project's "safe" line), and since the K = 6 run had delta around 0.1 on every layer for KL 0.156, (1) gives
delta_max ~ 0.1 * sqrt(1e-3 / 0.156) / sqrt(p_miss) ~ 0.008 / sqrt(p_miss) [derived, not measured]. That is
T2_eff = 1 - delta_max ~ 0.99 at p_miss = 0.5, far from 0.9. The same budget sets the low-precision cut: put rank i
in the Q2_K class only while sum_{low} w_i^2 <= (KL_target / (c_q L p_miss)), with c_q calibrated by forcing every
expert to the cold copy once.

**Corrected rule (candidate B, rank-fraction preserving, no calibration).** If the goal is to degrade the same
*fraction of ranks* that HOBBIT degraded instead of the same fraction of mass, compare each weight with the token's
effective number of experts, K_eff = exp(H(w)) (H = entropy of the normalized top-K weights):

    skip i (if not resident) iff  w_(i) * K_eff < tau2;    low precision iff  w_(i) * K_eff < tau1.

w * K_eff is an expert's weight relative to a uniform share, so it is scale-free in K. Mapping HOBBIT's Mixtral
operating point: the skip boundary w_(2) = 0.1 has K_eff(0.9, 0.1) = 1.38, so tau2 = 0.14; the low-precision
boundary w_(2) = 0.4 has K_eff(0.6, 0.4) = 1.96, so tau1 = 0.78. On the K = 8 example profile above,
K_eff = 6.6: rank 8 (0.05 * 6.6 = 0.33) is *kept*, and only experts below 0.021 would be skipped. This is a much
stricter rule than T2 = 0.9 by construction. It is per-expert, not cumulative, so several small experts cannot
reach the skip class only because the experts above them are large.

Of the two, A is the one with a guarantee (it bounds the quantity that (1) says matters). B is the faithful
translation of the papers' intent. Both reduce to HOBBIT at K = 2 up to the calibration.

#### P2: D grows with N, while the gap at the selection boundary shrinks with N

The bias lambda * D * m moves a resident expert up by a fixed number of logit units. Whether that changes a
decision depends on how many ranks that distance spans *at the boundary between rank K and rank K+1*, not on the
range. Model the N logits of a layer as roughly normal with scale sigma (an approximation; the shape enters only
through the ratio below):

- D = E[range of N] ~ 2 sigma sqrt(2 ln N): about 2.8 sigma for N = 8, 5.6 sigma for N = 256.
- the spacing between consecutive order statistics at quantile p = K/N is g ~ sigma / (N phi(Phi^-1(1 - p))):
  for Mixtral (K = 2, N = 8; p = 0.25) g ~ 0.39 sigma. For Qwen3.6 (K = 8, N = 256; p = 0.031) g ~ 0.055 sigma.

So the bias in units of boundary ranks is

    r = lambda * D / g:   Mixtral 0.5 * 2.8 / 0.39 ~ 3.6 ranks;   Qwen3.6 0.5 * 5.6 / 0.055 ~ 50 ranks.   (2)

At lambda = 0.5 on this model, any resident expert ranked up to about 50 places below the cut can enter the top-8.
That is a routing replacement, not a tie-break. It explains why the hit rate jumped from 80.5% to 97.7% while KL went
to 1e-1. The same lambda is about 14x stronger here than on Mixtral. The intermediate models of the paper sit
between the two (Qwen1.5 4/60: p = 0.067, g ~ 0.12 sigma, D ~ 4.1 sigma, r ~ 17 at lambda = 0.5). This matches
its finding that the quality cost depends strongly on the model.

**Corrected formula.** Measure the bias in boundary gaps, not in logit range:

    z' = z + lambda * G * m,   G = running mean (per layer) of  (z_(K) - z_(K+kappa)) / kappa

G is the mean logit drop per rank just below the cut. lambda then reads directly as "how many ranks below the cut a
resident expert may jump" (lambda = 1 means one rank, a true near-tie break). It is independent of N and K by
construction. To keep the papers' operating point, lambda_new ~ r: lambda_new ~ 3.6 reproduces Mixtral at
lambda = 0.5. The equivalent conversion of the old knob for this model is lambda_old ~ lambda * (g / D) ~ 0.01 * lambda
[derived]. The paper's own safe range was "near ties". On Qwen3.6, an independent measurement exists: Prefetch-Steered
Routing (2610.34721, Table 8, Qwen3.6-35B-A3B FP8, 64 of 256 resident) reports Cache-Prior at lambda = 0.2 with a KL
of 0.051 from exact routing and a significant MMLU loss (-1.27 after correction) [paper]. The authors chose 0.2
as "the largest lambda without a significant loss on a generative task" on OLMoE. That is consistent with (2): even
lambda = 0.2 spans about 20 ranks here. Expect the safe value with the old formula to be around 0.01-0.03, not 0.1-0.2.
The same paper's own method (PSR: the router may pick only from a deterministic logical cache filled with the next
layer's predicted experts, at most 1-2 per token) had 0.56x Cache-Prior's KL at equal latency on this model [paper].

Optional, as in the paper: always keep the top-J by z (J = 2 was their choice for top-4/top-6 models). With K = 8,
J = 4 protects the half of the mixture that holds most of the mass (s_5 ~ 0.74 on the example profile).

#### P3: what "Don't Skip the Baseline" says about K = 8 (full text read today)

The paper runs static top-k reduction against NAEE, DiEP, MoDES and Ada-K on Qwen3-30B-A3B and Gemma4-26B-A4B
(text) and Qwen3-VL-30B-A3B (multimodal). For the two text models, the per-k results are given **only as figures**
(Figures 2, 3 and 8). There is no per-k table and no perplexity. What the text states [paper]:

- Reducing k from 8 to 6 "provides a measurable inference speed-up with only a minor quality loss". The paper's
  recommendation is k_text = 6. Going lower is "heavily model-dependent".
- Qwen3: GSM8K "collapses sharply once K_eff falls below a model-dependent threshold (~2 for Qwen3)". Gemma4: no
  strategy keeps reasonable performance below 3 active experts, and some fail at 4.
- Numbers given for K = 8 -> 6 (Qwen3-VL-30B-A3B, same text tower family): GSM8K 68.8% vs 71.5% full (-2.7 points,
  -3.8% relative). k_text = 6 with k_vision = 1 on MVBench: 69.95 vs 71.40.
- Dynamic methods beat the interpolated static baseline by at most ~2.6 points (NAEE, Ada-K). DiEP and MoDES mostly lose
  to it. MoDES's measured K_eff can differ from its calibrated value by more than 50%.
- Speed (Qwen3-30B-A3B, vLLM, A100): K_eff 8 -> 1 raises batch-1 output from 111 to 135 tokens/s (1.22x).

What this means for the measurement here: K = 6 costing a few accuracy points on benchmark *accuracy* is fully
compatible with KL 0.156 and 5 flips in 16 *next-token* comparisons. Benchmark accuracy only checks the final answer
and absorbs most per-token changes. The KL test checks every token. So the K = 6 result is not a sign of a bug: it is the
expected per-token cost of a cut that the paper calls "minor" at the task level. Under the project's 1e-3 KL criterion,
no static cut from 8 is expected to pass. The paper gives no evidence for K = 7 specifically. By (1), its cost is
roughly a quarter of K = 6's (delta about halves, and the cost goes with delta^2), i.e. KL ~ 4e-2 [derived from the
measured K = 6 point; not measured].

#### Summary for whoever tests next

1. P1: do not sweep T1/T2. Implement candidate B (w * K_eff against tau1 = 0.78, tau2 = 0.14) or candidate A with c
   calibrated from the K = 6 run. Either one is stricter than 0.8/0.95 by construction.
2. P2: change D to the boundary gap G and read lambda as ranks (start at lambda = 0.5-1). With the old formula, try
   0.01-0.03, not 0.1-0.2.
3. P3: K = 7 is the only static setting with a chance near the line. The paper offers no evidence that a static cut
   passes a per-token KL criterion.

#### Measured (2026-11-28): the corrected formulas on the real model, a real implementation bug found and fixed,
and a deeper gap in P10's exactness guarantee that the fix does not close

Same method as the original P1-P3 table (`katana selftest --deep`, CPU-only, `KATANA_EXPERT_RAM=2`, 16 tokens of
the project's own text, each row its own process against a separately-saved off reference) unless noted. Both
corrected-formula knobs from the summary above are now implemented behind switches, in addition to (not replacing)
the original ones: `KATANA_GATE_SKIP=2` selects candidate B (entropy, per-expert, invariant in K) with its own
thresholds `KATANA_GATE_EB0`/`KATANA_GATE_EB1` (default 0.14/0.78, exactly the tau2/tau1 derived above from
HOBBIT's own Mixtral operating point); `KATANA_MOE_CACHE_MODE=1` switches P2's bias statistic from D (layer range)
to G (mean logit drop per rank just below the cut, `KATANA_MOE_CACHE_KAPPA`, default 4 ranks).

| configuration | mean KL (1-by-1) | KL max | argmax flips (of 16) | note |
|---|---|---|---|---|
| P3, K = 7 alone | 1.00e-01 | 7.22e-01 | 1 (1 past the tie margin) | worse than (1) predicted from the K=6 point (~4e-2); no static cut from 8 passes, not even the mildest one |
| P2, formula G, lambda = 0.01 | 2.57e-07 | 3.03e-06 | 0 | **inside the project's safe line (~1e-3)** |
| P2, formula G, lambda = 0.015 | 3.90e-02 | 2.20e-01 | 1 (0) | already unsafe - the boundary sits between 0.01 and 0.015 |
| P2, formula G, lambda = 0.02 / 0.03 | 3.96e-02 | 2.32e-01 | 1 (0) | unsafe, no worse than 0.015 either |
| P2, formula D (old), lambda = 0.1 (control; only 0.5 had been tried before) | 7.76e-02 | 2.08e-01 | 2 (0) | unsafe; the old formula was never safe at any value tried (0.1, 0.2, 0.5) |
| P1, formula B, tau0/tau1 = 0.14/0.78 (the values derived above) | 1.88e-01 | 6.66e-01 | 6 (3) | unsafe; only 8 experts actually skipped (vs 204 for formula A's default T1/T2) - 25x fewer events, same order of magnitude of KL |
| P1, formula A, T1/T2 = 0.6/0.9 (already documented; regression-confirmed after the bug fix below) | 2.00e-01 | 5.33e-01 | 9 (6) | unchanged - the bug fix below is behavior-preserving for everything already measured |
| P1, either formula, thresholds that never degrade anything (found while isolating the bug) | ~2.19e-01 | ~1.02e+00 | 6 (3) | the floor the bug below explains - not the cost of any real degradation, an unrelated side effect |
| P10, threshold 0.85 and 0.95, WITHOUT KATANA_EXPERT_RAM (clean measurement, see below) | 5.36e-03 | 2.17e-02 | 0 | ~5x the mean line, 0 flips - the mechanism's real cost, without the arena leak |
| P10, threshold 0.85 and 0.95, WITH KATANA_EXPERT_RAM (how the original P10 table measured it) | ~2.14e-01 | ~1.08e+00 | 6 (3) | the arena state leak (new finding, not fixed, see below) dominates the measurement |

**P3 alone, the mildest possible setting (K = 7): still bad, and worse than predicted.** Formula (1) predicted
KL ~4e-2 from the measured K = 6 point (assuming delta halves and the cost scales with delta^2). The real
measurement gave 1.00e-01 - two and a half times the prediction, with one argmax flip past the tie margin. Cutting
a single rank-8 expert (the mildest thing P3's static cut can do) is already unsafe on this model. This closes the
P3 question: no static cut from 8 passes the ~1e-3 criterion, not even the K = 7 the math pointed at as "the one
static setting with a chance".

**P2 corrected (G instead of D): the corrected formula WORKS - a real finding, not just caution.** The analysis
predicted a safe lambda of 0.01-0.03 for the old formula's equivalent (or lambda ~ 1 for the new one, read as "how
many ranks below the cut"); the measurement matches it closely: lambda = 0.01 is **indistinguishable from off**
(KL 2.57e-07, zero flips, the same order of magnitude as the pure quantization noise the project already accepts
on other paths), while lambda = 0.015 already falls into the unsafe regime (KL 3.90e-02). The transition is sharp
(like every other sweep on this model - the router decides by threshold, it does not smooth), but this time there
is a real, non-trivial safe side: the arena (`KATANA_EXPERT_RAM=2`, 16 tokens, 2 GB of slots) had its residency hit
rate measured at 87.2% off vs 87.6% at lambda = 0.01 (4465 vs 4484 of 5120 requests, same call, same tokens) - a
small improvement, within what 16 tokens can show, but consistent and in the right direction (never reversed).
This is the **first real candidate for default ON** found in this round: inside the project's safety line, with a
measured (not hypothetical) effect on the hit rate, from a formula correction (not from trial-and-error on a
milder value of the old formula, which was never safe at any point tried - 0.1, 0.2 or 0.5). The default decision
stays with the owner; the engine keeps `KATANA_MOE_CACHE_MODE=1` and `KATANA_MOE_CACHE_LAMBDA=0.01` available,
both off by default (see roadmap section 6). Update (2026-12-08): measured for speed with this setting (no gain when
the same text is generated) and removed from the code; `docs/optimization-roadmap.md`, "Removed techniques".

**P1 corrected (formula B, entropy): the correction did NOT solve the problem - a real answer, not "we tested too
little".** Formula B is strictly more conservative by construction (tau0/tau1 = 0.14/0.78 against formula A's
T1/T2 = 0.6/0.9): on the same text, it degraded only 8 experts against formula A's 204 (25x fewer events). If the
hypothesis were "formula A degrades too much, a more principled formula fixes it", formula B should sit much
closer to the safe line. Instead its KL stayed in the SAME order of magnitude (1.88e-01 against 2.00e-01), still
with 3 argmax flips past the margin. This is evidence that the problem is not "degrading too many experts" - it is
that this model (K = 8 of 256, 40 layers) is sensitive enough that **even a single mis-read expert among the eight
of one token, in one layer out of forty, can already flip the final argmax**. Tightening the thresholds further
(tested: tau0/tau1 = 0.02/0.1, down to zero real skips) does not reach a floor lower than the one the bug below
explains - i.e. no safe window is visible in this space for P1, in either formula.

**The real bug, found while isolating why "never degrade anything" still cost ~0.22 of KL.** Testing formula B with
thresholds that by construction never trigger skip or cold (`KATANA_GATE_EB0=KATANA_GATE_EB1=0`), and testing
formula A with `KATANA_GATE_T1=KATANA_GATE_T2=1.0` (s_i never exceeds 1, nothing ever degrades), the measured KL
did not fall to the noise floor (~1e-8): it stayed at ~2.19e-01, almost as large as the "default T1/T2" row of the
original table (2.00e-01)! Traced to `moe_route` (`vk_dense.c`): the generic reset of `moe_tier` before any cut
(original comment: "so a SKIP from an earlier K/2 pass never lingers") wrote `MOE_TIER_FULL` - the SAME value
`et_bx_pick` (`expert_tier.c`) reads as "P1 decided: force the full-precision copy, override the arena's own heat
choice". Since `moe_tier` is a static pointer that, once allocated, never goes back to NULL, this meant that from
the FIRST time P1 or P10 ever touched it - in ANY later call, even one where neither was making a real decision
(P10's own fallback pass, or any later token with P1 off) - EVERY expert selected in that layer got forced to a
full-precision read, even where the arena's own pre-existing "mixed quantization" feature (`expert_tier.c`,
unrelated to this work, already existed before P1/P2/P3) would naturally have read that expert cold (Q2_K) for
being below-average heat. This is not a small side effect: on its own, with zero real degradation, it already cost
almost as much KL as the entire "default T1/T2" row of the original table - meaning a large part of what that
table attributed to "the cost of skipping/cold-reading a few experts" was actually this unrelated effect (forcing
full precision where the arena would have read cold on its own), not the degradation mechanism itself.
**Fixed** (`vk_dense.c`, `expert_tier.c`, next commit): new `MOE_TIER_NONE`; the generic reset now writes
`MOE_TIER_NONE` instead of `MOE_TIER_FULL`; `et_bx_pick` already treated anything other than COLD or FULL as "no
opinion, fall through to the usual heat-based choice" - nothing needed to change there. P1's own decision loop
(formula A or B) still writes `MOE_TIER_FULL` deliberately for whoever it decides deserves guaranteed full
precision ("no matter the cost") - that is intentional, documented, and untouched by the fix. **Regression
confirmed**: K=6 alone and gate-skip alone (default T1/T2) reproduce the original table's numbers exactly
(1.56e-01/5 and 2.00e-01/9) - the fix is behavior-preserving for everything already measured and shipped; it only
changes the case where P10's reset interacted with a `moe_tier` that would otherwise sit idle.

**A deeper leak, found while isolating the bug above for P10, NOT fixed in this round.** Even after the
`MOE_TIER_NONE` fix, running P10 with `KATANA_EXPERT_RAM=2` at threshold 1.01 ("never accepts K/2, 100% fallback" -
by definition this has to be numerically identical to running with P10 fully off, exactly what the original P10
table measured without the arena) still gave KL ~2.20e-01 instead of the ~1e-8 floor. Root cause:
`halfk_state_save`/`halfk_state_restore` (`lookup.c`) only checkpoint the DeltaNet recurrent state (`m->ssm`) or
the Vulkan graph's state (`lk_state`) - never expert_tier.c's own RAM arena: which slots hold which experts, their
heat/usage counters, in-flight reads. The discarded K/2 pass still does real fetches (for its 4 surviving experts
per layer, across 40 layers) before its result is thrown away - those fetches evict whatever occupied those slots
and bump the heat counters - and none of that is undone. Confirmed by isolating the variable: the same measurement
(threshold 1.01) WITHOUT `KATANA_EXPERT_RAM` reproduces the expected floor exactly (KL 1.38e-08, matching to three
significant figures the "off/1.01" pair the original P10 table already found without the arena). **Conclusion:
P10's documented exactness guarantee ("the fallback pass has to be indistinguishable from a call that never ran
K/2") only holds without the RAM arena; combining P10 with `KATANA_EXPERT_RAM` breaks it, and the break is not
noise - it is a real, large divergence (~0.22 of KL), present from the very first layer of the very first token.**
Not fixed here: a real fix needs a cheap way to snapshot and restore the arena's own occupancy and heat state per
speculative token, which is a bigger undertaking (and snapshotting a multi-GB arena once per token could, by
itself, erase most of the savings P10 is trying to gain) - left as follow-up work, out of scope for this round.

**Clean P10 numbers (without the leak above, i.e. without `KATANA_EXPERT_RAM`), thresholds 0.85 and 0.95.** In the
default 16-token text there is a single near-certain token (p = 1.000, position 7); raising the threshold from 0.7
(default) to 0.85 or 0.95 changes nothing on this text (the one accepted token already clears 0.95). Mean KL
5.36e-03, max KL 2.17e-02, **zero argmax flips in 16** - still ~5x the project's safety line on the mean, but no
flips at all. Per-position trace: positions 0-6 (before acceptance) sit at the noise floor (~1e-8, as expected);
the accepted position (7) is at 2.81e-04 (safe, near-certain); positions 8-15 (after acceptance) range from
2.5e-03 to 2.17e-02 - exactly the cascading-drift cost the docs already predicted (the state genuinely changed
once, and that propagates), not a sign of broken exactness. This is the cleanest P10 measurement made so far: it
isolates the mechanism's real cost from the arena leak above.

### P4. Two-stage output head with a certified shortlist (exact top-k without the full product)

- **Solves.** The largest single dense product of a token: 248,320 x 2,048, about 0.5 G weights, about 0.15 of a CPU
  token [katana]. Nothing in the roadmap addresses it. It is also the "send straight to the right neuron" idea applied
  where it can be made **exact**.
- **Idea.** Offline, factor the head once: W = U S V^T, B = U S (same shape as W). At run time h' = V^T h (one
  2,048 x 2,048 product). The logit of row i is B_i . h'. Compute only the first r coordinates (the *preview*,
  r = 128-256): z~_i = B_i[0:r] . h'[0:r]. By Cauchy-Schwarz the error is bounded:
  |z_i - z~_i| <= ||B_i[r:]|| * ||h'[r:]|| = e_i, where the row norms ||B_i[r:]|| are precomputed and ||h'[r:]|| is one
  number per token. Let L be the k-th largest of (z~_i - e_i). Every row with z~_i + e_i < L is **proved** outside the
  top-k. Compute the exact logit, from the original quantized rows, only for the survivors. Because the singular values
  decay, most of the energy of h' is in the first coordinates and the bound is tight for most rows.
- **Grounding.** SVD-softmax (Shim et al., NeurIPS 2017) introduced the preview window plus exact rescoring of the top
  candidates, as an approximation. Learning to Screen (Chen et al., ICLR 2019, 1810.12406) learns clusters instead.
  The certification by the norm bound is standard maximum-inner-product-search pruning; combining it with the preview
  is my proposal and its shortlist size on this model is **unknown** (it depends on the spectrum of this head). If the
  shortlist comes out large, fall back to the full product for that token; correctness never depends on the bound
  being tight.
- **Cost model [estimate].** Preview at r = 256, 8-bit: 248,320 x 256 = 64 MB read instead of about 300 MB (Q4_K-class
  head), plus the survivors. If survivors are a few thousand rows the head drops to roughly a quarter of its cost,
  about 10% of a CPU token.
- **Sampling.** The engine samples with temperature and top-k; an exact top-k set with exact logits is sufficient.
  Top-p/min-p applied inside the top-k set stay exact as well.
- **Already in katana.** No. The lazy per-position logits of `lookup.c` reduce *how many* head products are done, not
  the cost of one. Roadmap section 7 has "top-k by histogram", which speeds the selection, not the product.
- **Applicability.** CPU paths on both machines; phone especially (the head is 0.5 GB of DRAM traffic per token).
  Irrelevant where the head runs on the GPU with the whole graph. Extra storage: the preview matrix (64 MB at 8 bits)
  and V (4 M floats). The factorization is a one-time offline step (an SVD of a 248,320 x 2,048 matrix needs only the
  2,048 x 2,048 Gram matrix and a symmetric eigen-solver, which is writable in C).
- **Effort.** Medium.
- **Changes output.** No for greedy and top-k sampling (the kept logits are the exact ones).
- **Priority: 2.**
- **Update [measured] (2026-11-28, implemented and run on the real model; `src/engine/headshort.c`, `src/app/svdhead.c`, `docs/optimization-roadmap.md` section 7.2 has the full write-up).** Built end to end (offline Jacobi eigensolver and factorization, `katana svdhead`; run-time bound in `cpu_head`; validation tool `katana svdheadtest`) and run on Qwen3.6-35B-A3B Q4_K_M (vocab 248,320, dim 2,048). **Correctness confirmed exactly:** 64 synthetic positions, 0 of the top-64 logits (the engine's whole sampling ceiling, `TOP_K` in `base.c`) differ from the unmodified full product — both paths call the identical row kernel (`dot_row`) for every row that gets an exact logit, so this is bit identity, not approximate agreement. **The open question this document flagged — the shortlist size — came out large: every one of the 64 tested positions fell back to the full product (0 of 248,320 rows excluded) at r = 256.** Root cause, measured directly from the saved factorization (independent of any input h): the preview captures only 32.45% of each row's `||B_i||^2` energy at r = 256 of 2,048 (top 5 eigenvalues of W^T W: 2.1e4, 701.9, 434, 313.8, 303.8 — a sharp drop after the first direction, then a spectrum flat enough that a 12.5%-wide preview is nowhere near sufficient). So, on this model's actual output head, the technique is correct but currently provides no pruning; `KATANA_HEAD_SHORTLIST` stays off by default for a substantive reason now (not just "unconfirmed"), and turning it on only adds the preview's cost on top of the full product it always falls back to.

### P5. Domain heat profiles chosen before the first token, and prefill-informed warm-up

- **Solves.** The cold start of each topic: the cache warms "by use within tens of tokens" [katana, 5b], which on the
  phone means tens of tokens at the miss rate of an empty cache.
- **Idea.** (a) Keep several heat vectors per model, one per domain (C code, Portuguese prose, tool calls, ...), built
  from the routing traces the engine already produces; the pre-LLM layer (UIOE) already classifies the request before
  the model runs, so its label picks the vector that drives preload, pinning, and which experts get the hi record.
  (b) During prefill the router outputs of every prompt token are known before generation starts: use their counts to
  reorder the cache and start the reads for generation while the prompt is still being processed.
- **Grounding.** MoE-Infinity (2401.14361) matches each request against stored expert-activation traces to drive
  prefetch and caching (2-20x latency against offloading baselines, on servers) [paper]. SliceMoE's predictive cache
  warm-up reshapes the cache from prefill statistics: 1.96x decode speed against an empty cache in its model [paper].
  Task-specific expert pruning (2206.00277) and NAEE (2402.14800) show that a task uses a stable subset of experts.
  The project's own numbers say the same: a set calibrated on the same topic serves 79% of uses at 25% residency
  against 25% by chance, and on another topic 34% (OLMoE) [katana].
- **Already in katana.** One heat file per model (`.ktn.heat`), preload of the hottest. Per-session heat was evaluated
  and not built because no gain could be measured on a machine where the model fits in RAM (`knowledge.md` 5b). What
  changed since: the UIOE layer gives a topic label for free, and the phone is a machine where the start of a session
  is expensive. Whether prefill routing already feeds the heat was not checked in the code.
- **Applicability.** Both; small on the notebook (the VRAM cache warms quickly), large on the phone.
- **Effort.** Small.
- **Changes output.** No.
- **Priority: 2.**
- **Update [measured] (2026-11-28):** (a) implemented on the engine side only, as planned if the UIOE integration
  turned out large: `heat_path` (`src/engine/vk_dense.c`) now reads `KATANA_HEAT_DOMAIN=<name>`, and when set, the
  per-model heat file used by `heat_save`/`heat_load`/`heat_apply` becomes `<model>.ktn.heat.<name>` instead of the
  single `<model>.ktn.heat` - unset, the file name and behavior are exactly what they were before. The engine now
  supports any number of named heat vectors per model, picked at session start by one variable; nothing wires the
  variable to UIOE's own label yet (`k->domain[0]`, `g_uioe_domname` in `src/uioe/types.c`: "code", "files", "data",
  "legal", "finance", "research", "memory", "system", "chat") - that hook belongs where the session/model loads, in
  `src/app/main.c`, out of scope for this change (another change was moving through that file at the same time).
  (b) Checked in the code, as the "not checked" note above asked: the GPU batched prefill path (`vk_moe_n`,
  `src/engine/vk_moe.c`) already decays and bumps `gx.heat` once per real prompt token inside the batch loop
  (`for (int b = 0; b < B; b++) { ... heat[e] *= gx.decay; heat[moe.sel[j]] += 1.0f; ... }`), and already issues
  `expert_load`/`loader_request` for misses as the batch is scored - prefill was already feeding the persisted
  heat file and already starting reads for generation while the prompt is still being scored; no gap there to
  fix. A real gap was found instead in the CPU RAM arena (`expert_tier.c`, `KATANA_EXPERT_RAM`): a prefill batch
  reaches `et_wrap` with every (token, expert) pair of the batch already flattened into one call, and the per-
  expert heat used to go up by a flat amount per *unique* expert touched, regardless of how many of the batch's
  tokens actually picked it (an expert used by 20 of 24 tokens warmed exactly as much as one used by 1). Fixed by
  counting real occurrences per unique expert in the batch (`cnt[]` in `et_wrap`) and weighting the heat update by
  that count - two separate knobs, because they carry different risk once measured: `KATANA_EXPERT_HEATW` weights
  only the per-slot heat `et_victim` uses to pick an eviction candidate (pure cache management); `KATANA_EXPERT_GHOTW`
  weights the same way the *global*, cross-session `et.ghot` counter that also feeds `et_bx_pick`'s hi-vs-cold
  decision for mixed quantization. Measured on the real model (`katana run`, CPU, `KATANA_EXPERT_RAM=2`, the
  Q2_K-cold `.exb` bundle already built for this model, 24-token greedy generation): turning on either knob changes
  the generated text starting at the first token (confirmed by diff against the unmodified engine on the same
  prompt) - not only through the direct, expected path (`GHOTW` shifts the hi/cold threshold itself), but also
  through an indirect one found while measuring `HEATW` alone: changing eviction order changes *when* `et_wrap`'s
  eviction loop fails to find a free slot and falls back to the bypass/mapped path, which always reads the hi copy
  regardless of `et.ghot` - so a "pure re-prioritization" of residency ends up changing, by way of that fallback,
  which precision some experts are read at. Both knobs therefore **default off**; with both off, `katana run` on
  the same prompt/settings reproduces the pre-change engine byte for byte (checked against a build from the
  commit before this change, not just against `HEATW=0`/`GHOTW=0` on the new binary). Without a cold-copy bundle
  (`KATANA_BUNDLE_COLD=0` at `katana bundle` time, or no `.exb` at all) neither knob can change output, only
  residency order - not reverified on that specific configuration here, since it did not apply to the model
  actually used. Full mechanism note in `src/engine/expert_tier.c` (`et_wrap`).

### P6. A fitted predictor of the experts 2-4 layers ahead

- **Solves.** Lead time for the SSD tier. The early router is good one layer ahead (78.8 / 89.7 / 93.5% recall at
  N = 8 / 12 / 16) and decays with distance (70.0 / 81.0 / 85.8 at two layers, 64.1 / 74.8 / 80.0 at three) [katana].
  One layer of lead is about 2 ms on the notebook; reading 8 experts takes 4.4 ms there and more on UFS. The reads
  have to be issued two to four layers early to finish in time.
- **Idea.** For each layer l and distance d, fit offline a linear map from the residual at layer l to the router
  logits of layer l + d: ridge regression on recorded (residual, router logits) pairs, closed form through the
  2,048 x 2,048 normal equations, solvable in C with a Cholesky factorization. Reusing layer l + d's own router on the
  residual of layer l (what the early router does) is the special case "map = that router"; the fit corrects for the
  drift of the residual stream. A low-rank version (rank 64-128) keeps the cost per layer below the router's.
- **Grounding.** HOBBIT stacks the next p gating modules on the current input: about 96% top-1 for the next layer and
  about 90% for the next two or three [paper; top-1 on 8-expert layers, not comparable with recall of 8 among 256].
  PreScope / LayerScope (2509.23638) trains a layer-aware predictor and schedules prefetch across layers against PCIe
  contention: +141% throughput against prior systems [paper, servers]. A 2026 paper (2603.19289) studies small neural
  estimators on intermediate states for the same purpose [abstract only]. Pre-gated MoE (2308.12066) moves the
  decision one block earlier by training; Read-ME (2410.19123) decouples the router entirely, also by training.
- **Already in katana.** Early router one layer ahead (`expert_tier.c`), prefetch during the GPU wait
  (`expert_pf.c`); "prefetch 2 layers ahead with a smaller N" is listed as a next step in roadmap section 4. The fitted
  map is the new part.
- **Applicability.** Phone first (storage latency is the longest hop); on the notebook only with a small RAM budget.
- **Effort.** Medium (trace recording, the solver, a small file of maps per model).
- **Changes output.** No (prediction only reads).
- **Priority: 3.**
- **Update [measured] (2026-11-28):** implemented in `src/engine/expert_tier.c`, behind `KATANA_EXPERT_PRED=fit`
  (the existing predictor switch gains a fourth value; default stays `early`, so the file below is never even
  opened unless asked for). `katana tiersim fit <model> <text> <out.ktn.pred> [rank] [min_traces]` needs no
  separate trace file: it hooks `et_hook_route` during one plain forward pass and, for each layer `l`, keeps a
  5-layer ring buffer of the pre-FFN residual (the same quantity `et_early` already uses); when the pass reaches
  layer `l + d` (`d` = 2, 3, 4), that layer's own real router score (`moe.lg`, after the sigmoid/softmax -
  `moe_route`'s normal output, no separate computation) is the regression target for the residual still sitting
  in the ring at `l` - both come from the *same* token's forward pass, so nothing needs to line up across tokens.
  This accumulates the ridge-regression normal equations online (`A_l`, 2,048 x 2,048 double, one per source layer,
  shared across its three distances; `B_{l,d}`, 2,048 x 256 double) instead of writing a trace file to disk. Each
  `A_l` is factored once (Cholesky, ridge `lambda` set to 1% of `A_l`'s own mean diagonal plus a floor, so it
  scales with the residual's magnitude at that layer) and reused for all three distances' back-substitutions
  (256 columns each). The low-rank step is a truncated SVD done through the small `E x E` (256 x 256) Gram matrix
  `W^T W`, eigen-decomposed with a classical cyclic Jacobi solver (also written here; about 25-30 sweeps to a
  tight-enough convergence at this size) - cheaper than an SVD of the `2,048 x 256` matrix directly and accurate
  enough for a rank cut, not for exact singular values. Saved as `<model>.ktn.pred`; at inference, `pfm_apply`
  computes `t = x^T U` (rank-size) then `y = t^T V` (expert-count-size) and only ever substitutes for
  `et_early`'s call when both a map exists for `(l, KATANA_EXPERT_PFD)` and the file matches the loaded model
  (layer count, expert count, `dim` all checked) - any mismatch, or no file at all, falls back to the unmodified
  `et_early` with no error. Measured on the real Qwen3.6-35B-A3B-UD-Q4_K_M (CPU, a ~250-token Portuguese
  calibration paragraph mixing C pointers, MoE routing and a short story, rank 48, `min_traces=8`, ~280 s total
  including the model load and the fit): 111 of the 120 possible (layer, distance) entries got a map; the 9
  missing ones are layers 36-39 at the longer distances, where fewer than `min_traces` tokens in this short
  calibration text ever reached both ends of the (layer, layer+d) pair (expected and handled, not a bug - a
  longer calibration text would fill them in). **Correctness check:** `katana run` on the same prompt with
  `KATANA_EXPERT_PRED=fit` reproduces `KATANA_EXPERT_PRED=early`'s output byte for byte when both run at the same
  `KATANA_EXPERT_PFD` (checked at `PFD=3`, where the fitted maps are actually used instead of falling back) and
  also reproduces the unmodified engine's output at the default `PFD=1` (where none of the fitted distances
  apply and every call falls back to `et_early`) - prediction never changed what the router picked or what got
  computed, only which experts got prefetched. One finding worth recording precisely because it surprised this
  measurement: comparing `fit` against `early` at `PFD=3` directly, instead of against the engine's own default
  (`PFD=1`), mattered - **`KATANA_EXPERT_PFD` itself** (an existing switch, unrelated to this change) already
  changes the generated text on the unmodified engine when a mixed-quantization (cold-copy) bundle is loaded,
  through the same bypass/cold-copy interaction documented under P5(b)'s measurement; `fit` vs. `early` only
  reads as output-neutral once that pre-existing confound is held constant. Full mechanism note in
  `src/engine/expert_tier.c` (`pfm_load`, `pfm_apply`, `pff_run`).

### P7. Page and memory-class discipline for expert bytes (huge pages, clean pages, pinning)

- **Solves.** Hidden per-expert latency that is not arithmetic: page walks, first-touch faults, and on Android the
  reclaim path.
- **Idea.** (a) Notebook: back the expert arena with 2 MB pages (`madvise(MADV_HUGEPAGE)` on a 2 MB-aligned
  allocation; one expert is 1.96 MB, so one expert is one TLB entry instead of about 480). (b) Phone: prefer
  **file-backed, clean** pages for expert bytes over an anonymous copy. Under memory pressure Android drops clean file
  pages for free and they are re-read from UFS, but anonymous pages are compressed into zram by the kernel, costing CPU
  on both directions and competing with the engine's own threads. An anonymous arena filled by `pread` is the right
  design on the notebook and possibly the wrong one on the phone; a mapped `.exb` with `mlock` on the hot set and
  `MADV_POPULATE_READ` for prefetch (already used in `qwen4exp.c`) may behave better. (c) Keep threads on the four
  A720 cores for bandwidth-bound work; the four A520 add little to a memory-bound loop and heat the package.
- **Grounding.** Standard operating-system behavior; the paging cost is this project's own measurement (2.5 us per
  first-touched 4 KB page; cold start of an MoE "dominated by pages touched for the first time") [katana]. The
  smartphone paper PowerInfer-2 (2406.06282) organizes its whole storage engine around the same facts (compute and UFS
  I/O pipelined at small granularity, a segmented cache) and Alibaba's mobile LLM paper (2506.10443) balances work
  across unequal cores [paper]. The zram point is an **[estimate]** about this phone, to be checked with
  `/proc/meminfo` and `/proc/vmstat` during a run.
- **Already in katana.** No huge-page or `mlock` use in `src/engine/` (checked by search). The thread pool already
  hands out blocks by an atomic counter, which adapts to unequal cores by itself.
- **Applicability.** (a) notebook; (b) and (c) phone. Transparent huge pages may be disabled on the phone's kernel.
- **Effort.** Small.
- **Changes output.** No.
- **Priority: 2** (cheap, no quality risk).
- **Update [measured] (2026-11-28):** all three implemented in `src/engine/expert_tier.c`, behind switches, default
  on for (a)/(c) and default off for (b) (see below). (a) The arena's `mmap` is now over-allocated by 2 MB and
  aligned by hand to a 2 MB boundary (plain `mmap` only guarantees 4 KB), then `madvise(MADV_HUGEPAGE)` on the
  aligned region (`KATANA_EXPERT_HUGE=0` turns it off; a failed `madvise`, e.g. THP disabled in the kernel, just
  leaves it off, never an error). Measured on the notebook (THP mode here is `madvise`, confirmed from
  `/sys/kernel/mm/transparent_hugepage/enabled`): running `katana run` with `KATANA_EXPERT_RAM=2` and reading
  `/proc/<pid>/smaps` mid-run shows the whole ~2 GB arena mapping as `AnonHugePages: 2095104 kB` - effectively the
  entire budget landed on 2 MB pages (about 1023 of them) instead of about 524,000 4 KB pages. (b) New
  `KATANA_EXPERT_MMAP=1` (off by default: phone-specific, no asymmetric-core/Android hardware to validate the real
  gain against here), package-only (`.exb`): each arena slot gets its own `mmap(MAP_PRIVATE, PROT_READ)` straight
  onto that expert's record in the package instead of a `pread` into a shared anonymous buffer; a worker thread
  still does the prefetch, now with `madvise(MADV_POPULATE_READ)` on that mapping instead of a `pread`; eviction
  `munmap`s the slot's old mapping before it takes a new key. Grouped neighbor-reads are skipped in this mode (one
  mapping per slot, not per group; combining several slots into one shared mapping would need reference counting,
  left as follow-up). Measured on the notebook, standing in for the phone's reclaim path: `katana run` with
  `KATANA_EXPERT_RAM=1 KATANA_EXPERT_MMAP=1` for 150-400 generated tokens, then `/proc/<pid>/smaps` summed over
  every `.exb` mapping, shows `Private_Clean: 958244 kB` total and `Private_Dirty: 0 kB` / `Anonymous: 0 kB` - every
  resident byte of the expert cache is a clean, file-backed page (the arena's own bytes, under the plain
  `pread`-into-anonymous mode, are anonymous `Private_Dirty` by construction - not re-measured here, since the
  point was confirming (b)'s own pages, not re-deriving what the default path already is by construction). `mlock`
  on the hot set was not added (the base mechanism - mapping instead of copying - was the larger unknown and is
  what got measured; pinning a subset is a smaller follow-up on top of it). (c) `et_detect_big` reads
  `/sys/devices/system/cpu/cpu<N>/cpufreq/cpuinfo_max_freq` for every CPU and builds a mask of the ones within 5%
  of the top frequency; `expert_tier.c`'s own IO/memcpy worker threads pin to that mask via a raw
  `sched_setaffinity` syscall (not the glibc wrapper, which needs `_GNU_SOURCE` defined before the first system
  header in the translation unit - too late to add from this file, since `katana.c` is one compilation unit and
  `base.c` already includes `pthread.h` first). `KATANA_EXPERT_PINBIG=0` turns it off. On this notebook every
  logical CPU reports the same `cpuinfo_max_freq` (4.6 GHz, confirmed by reading all of them), so the mask covers
  every core and the feature is a confirmed no-op here, by design (never reduces parallelism on a machine without
  unequal cores) - the real effect on the phone's 1+3 A720 / 4 A520 split is not testable in this environment.
  All three checked against unmodified generation on the same prompt: (a) and (b) reproduce the default path's
  output byte for byte (diffed), since neither changes which bytes are read, only how the pages behave or where
  they live; (c) cannot change output by construction (it only sets CPU affinity).

### P8. A unified-memory execution model for the phone

- **Solves.** The notebook design (pin attention in VRAM, cache experts in VRAM, cold ones on the CPU in parallel)
  assumes two memories and a bus. On the phone that design pays for copies and eviction that buy nothing (1.2, item 5).
- **Idea.** (a) One copy of each weight, in a layout both the CPU kernel and the shader can read, in memory that is
  both host-visible and device-local; import instead of copy where the driver allows it (`VK_EXT_external_memory_host`
  or Android hardware buffers; **support on the Xclipse 540 is unknown**). (b) Replace "is it in VRAM?" by a cost
  rule per product: rows x columns large and batched -> GPU; one expert for one token -> whichever device is idle,
  because the bytes are equally near to both. (c) Do not run bandwidth-bound CPU work concurrently with
  bandwidth-bound GPU work and expect the sum: measure the pair, they share one bus. (d) Without cooperative matrices
  the batched product needs the packed 8-bit integer dot product (`VK_KHR_shader_integer_dot_product`) or plain
  fp16 arithmetic; probe both.
- **Grounding.** The unified-memory results in the literature are large precisely because the copy disappears: HOBBIT
  reports its largest gains on a 32 GB unified-memory board [paper]; Google's Gemma 3n keeps large, cheap-to-compute
  parameter tables (per-layer embeddings) on the CPU side and only the core weights in accelerator memory, and loads
  modality parameters conditionally [vendor guide]; PowerInfer-2 splits work between a dense accelerator path and a
  sparse CPU path over one memory [paper].
- **Already in katana.** The Vulkan runtime (`vk/kvk.h`) and the MoE Vulkan path exist; the residency logic is the
  notebook's.
- **Applicability.** Phone only (and any future unified-memory machine).
- **Effort.** Medium to large. Another agent is working on the phone now; this item is input for that work, not a
  separate task.
- **Changes output.** No.
- **Priority: 2 for the phone, not applicable to the notebook.**
- **Update [measured] (2026-11-28, on the device, point (d) only):** `katana vkcaps` (new, `d9a1653`) confirms the
  Xclipse 540 has no `VK_KHR_cooperative_matrix` and does have `VK_KHR_shader_integer_dot_product`, `shaderFloat16`
  and `shaderInt8`; `subgroup_size` 64, `max_shared_bytes` 32768. A standalone kernel benchmark
  (`tools/vkgemm_mobile/`, not wired into the engine) reproduced the roadmap's own notebook finding ("Prototype
  tools/vkgemm": tiling + shared memory + vectorized loads, no matrix hardware, gave 3-5x over an unorganized
  shader) on this phone: naive 0.020-0.025 T mult/s, tiled+vectorized fp16 **0.095-0.101 (~4.1x)**, the same tile
  with int8 input and `dotPacked4x8EXT` 0.064-0.068 (~2.8x, *slower* than the fp16 tiled kernel despite being
  bit-exact against a CPU reference — the packed dot product is most likely software-emulated on this driver).
  **So: the tiled/vectorized fp16 path is the one worth integrating; the int8 dot-product extension is present
  and correct but not worth using on this device.** This was a kernel-level measurement only (T mult/s on
  synthetic shapes matching Gemma 4 E2B's dense products); see the next update for the integrated, end-to-end
  number.
- **Update [measured] (2026-11-28, integrated and run on the device):** the swap is done — `mm.comp` gained a
  `COOP=0` build (same `fill()`/weight-decode, the inner 16x16x16 step replaced by the register-blocked scalar
  loop above, `gen.sh` generates it for all 90 variants the engine loads); `vkg.coop` (`src/engine/vk_dense.c`)
  now means "batch path usable" (real coopmat **or** fp16+shared-memory), a separate `vkg.coopmat` flag keeps
  the true capability and picks the SPIR-V set. `katana selftest` on the notebook (coopmat present), normal and
  with the new `KATANA_VK_FORCE_TILED=1` (forces the tiled set anyway, to check it without the phone): same
  argmax, logit differences the same order on gemma4e2b/olmoe/granite either way. On the device: before this
  pass (`vkg.coop` only ever true for real coopmat, so `vk_gemma4.c`'s whole Vulkan graph — not just the batched
  part — returned 0 and gemma4 touched no GPU kernel at all on this phone), `katana run gemma4e2b.gguf` gave
  prompt 3.4-4.2 tok/s / generation 3.3-3.7 depending on prompt length; after, a ~275-token prompt reaches
  **7.0-7.3 tok/s** (generation flat at 3.3-3.8). But isolating the batching itself (`KATANA_VK_BATCH=0` on the
  *same* post-integration binary) only drops that to 6.3-7.0 — most of the win is `vk_gemma4.c` getting to run
  on the GPU at all (both its per-token and its batched paths call the same tiled `mm.comp`), not batching per
  se; a 6-token prompt is actually slightly *slower* after (2.4 vs 3.5 tok/s, dispatch setup not amortized).
  **The isolated kernel's 4.1x does not show up end to end**: `fill()`'s weight decode and VRAM bandwidth for
  the same quantized bytes dominate real runtime, not the final reduction step — the point made in section 1.2
  above ("any technique that does not reduce bytes read per token... has a low ceiling") applies to this
  proposal too, something the kernel microbenchmark alone could not reveal. Full write-up with the complete
  table: `docs/new-models.md`, "Phone (Xclipse 540, Galaxy A56)" under the Gemma 4 E2B section.

### P9. Activation sparsity inside an expert [measured] (2026-11-28, not viable)

- **Solves.** Two thirds of an expert's work (up and down) for the neurons whose gate activation is near zero.
- **Idea.** After the gate product, neurons with |SiLU(gate_j)| below a threshold are dropped: their `up` row is not
  computed and their column of `down` is not accumulated. Row-skipping `up` is trivial (rows are contiguous). `down`
  needs a neuron-major layout (each neuron's 2,048 outputs contiguous, eight Q4_K blocks) so that it becomes a sum of
  scaled columns over the active neurons.
- **Grounding.** CATS (2404.08763): at 50% activation sparsity two 7B models stay within 1-2% of the base model on
  downstream tasks without fine-tuning, and a custom kernel gives about 15% less latency per token [paper]. Apple's
  "LLM in a Flash" (2312.11514) stores row i of the up projection with column i of the down projection for the same
  reason, on ReLU-sparse models. Deja Vu (2310.17157) and PowerInfer (2312.12456) predict the active neurons instead
  of thresholding.
- **Against it.** This project measured the dense case: with the *best* 50% of neurons per token, 6% of predictions
  still change; with a fixed 50%, 45% change [katana, `knowledge.md` 4]. Experts are narrower and more specialized than
  a dense feed-forward, so the answer may differ, but that is a hope, not a result.
- **Already in katana.** `katana sparsity` exists for dense feed-forward layers; not for experts.
- **Effort.** Small for the measurement (extend `katana sparsity` to expert neurons, with the threshold form instead
  of top-N); medium to large for the kernel and the layout, only if the measurement supports it.
- **Changes output.** Yes.
- **Priority: 3 (measurement), 4 (implementation).**
- **Update [measured] (2026-11-28): extended, measured on the real model, kernel NOT built — the window is
  worse than the dense case, not better.** `katana sparsity` now detects a model with experts and runs
  `sparsity_expert` (`src/engine/prepare.c`) instead of the dense path: after the real router choice
  (`moe_route`, unchanged), `moe_cpu_experts_thresh` (`src/engine/vk_dense.c`), wired into `ffn_moe`
  (`src/engine/qwen35.c`) only when the measurement is on, recomputes each selected expert's gate/up/SiLU by
  hand and zeros the neurons whose |SiLU(gate)·up| falls below a **threshold relative to that expert's own
  largest value at that token** (the threshold form the idea above asks for, not a fixed top-N), before the
  down product — exactly as the proposal's "idea" describes, just not yet with the neuron-major layout or a
  kernel. It never touches `moe_cpu_multi`/`et_wrap` (`expert_tier.c`'s RAM arena), so it cannot change which
  expert is resident or any production path; it is a pure side measurement. Four full evaluation passes (one
  per threshold) are run from the same post-calibration state — `m->ssm` (DeltaNet recurrent state) is saved
  once and restored before each pass, the same save/restore `halfk_state_save`/`_restore` (P10, `lookup.c`)
  already uses, since otherwise the state would drift across repeated passes over the same positions (the KV
  cache does not need this: each position is overwritten the same way every pass). Measured on the real
  Qwen3.6-35B-A3B-UD-Q4_K_M, a short two-paragraph project text about katana's own MoE routing (calibration
  125 tokens, evaluation 82 tokens; K=8 of 128 experts/layer, 512 neurons/expert):

  | threshold (% of the expert's own max \|SiLU(gate)·up\| at that token) | neurons zeroed | next-token prediction changes | mean KL |
  |---|---|---|---|
  | 1% | 18.3% | 7 of 82 (8.5%) | 1.44e-02 |
  | 5% | 52.0% | 12 of 82 (14.6%) | 1.03e-01 |
  | 10% | 72.4% | 20 of 82 (24.4%) | 2.53e-01 |
  | 25% | 93.1% | 31 of 82 (37.8%) | 8.77e-01 |

  **Not a viable window — if anything, worse than the dense case it was compared against.** The dense
  per-token oracle (the *best* 50% of neurons for that exact token) changes only 6% of predictions while
  dropping half the neurons (`knowledge.md` 4; comparisons.md 8, "ideal per-token choice", 50% kept -> 94%
  same). Here, the *gentlest* threshold tried (1% of the expert's own max) already zeros 18.3% of neurons —
  a much smaller cut than the dense oracle's 50% — yet 8.5% of predictions already change, with real
  divergence (KL 1.44e-02, not a float-noise tie). The threshold is also not an oracle (it does not pick the
  best neurons, only a per-token-adaptive magnitude cut), so this comparison favors P9 and it still loses.
  The hope in the "Against it" bullet above — that narrower, more specialized expert neurons would tolerate
  this better than the dense feed-forward — is not borne out; the opposite is closer to true.
  **Decision: no kernel.** Per this proposal's own priority order ("3 (measurement), 4 (implementation)"),
  the neuron-major `down` layout and the row/column skip are not built: the measurement is unfavorable, not
  just unproven. Moved to "5. Looked at and not recommended" below. Would only be worth revisiting with a
  *trained or calibrated* cut (as CATS/Deja Vu/PowerInfer do) rather than a plain runtime threshold — that is
  a materially different, larger proposal, not a tuning of this one.

### P10. Confidence-gated half-K token with fallback

- **Solves.** Expert reads on "easy" tokens.
- **Idea.** Run the token with K/2 experts; if the top probability is below a threshold, discard it and rerun with K.
  The discarded pass has already produced the router choices of every layer, so the full pass can prefetch all of them.
- **Grounding.** MoBiLE (2510.12357): threshold 0.7, 11-21% of tokens fall back, 1.6-1.7x on a 16 GB card with
  offloading [paper]. Its own table shows a visible drop on a math benchmark (0.641 -> 0.608 and 0.515 -> 0.448) that
  the text calls negligible; it is not.
- **Ceiling here [estimate].** Routed experts are about a third of the token's reads (1.3). Halving them saves about
  1/6 of a resident token, minus the fallbacks (each costs a whole extra token and, on Qwen3.6, a restore of the
  DeltaNet state; the per-position checkpoint of `lookup.c` can be reused). On the notebook the net is small. On the
  phone, where misses dominate, it is larger, but P1 gets most of the same saving without a second pass.
- **Effort.** Medium. **Changes output.** Yes. **Priority: 4**, after P1-P3 show what is left.
- **Update [measured] (2026-11-28): implemented behind `KATANA_MOE_HALFK_FALLBACK` (default off) and
  `KATANA_MOE_HALFK_THRESH` (default 0.7, this paper's own number); `src/engine/lookup.c` (`halfk_forward`),
  `src/engine/vk_dense.c` (`moe_k_force`); full write-up in `docs/optimization-roadmap.md` section 4. The
  DeltaNet-state restore reuses the Vulkan graph's existing whole-state copy (`lk_state`) or a plain `memcpy` of
  `m->ssm` on the CPU, not a new checkpoint mechanism. **Fallback exactness confirmed bit-for-bit**: forcing
  100% fallback (threshold 1.01) reproduces the switch-off run to the same float noise floor (KL 1.38e-08 both
  ways), and per-position tracing confirms every position before the first acceptance sits on that same floor.
  **Fallback rate at this paper's own threshold (0.7) measured far above its reported 11-21%: 67-94% across two
  short project texts and a 0.5-1.0 threshold sweep** — this project's K/2 (4 of 8) is a much deeper cut than
  the top-2-style models the paper evaluates. Accepted-token KL against the K-complete reference (at a
  not-yet-drifted position) ranged 1.9e-04 (p = 1.000) to 8.5e-02 (p = 0.75), past this project's safe-KL
  precedent for most non-near-certain acceptances. Acceptance also has a cost P1/P2/P3 do not: the state
  genuinely changes, so later fallback tokens (which do reproduce K completo exactly given their own drifted
  input) can no longer match an untouched reference — observed as a real argmax flip several tokens after an
  acceptance, in every one of four threshold sweeps tried. **Decision: stays off by default**, same reasoning
  as P1/P2/P3. The "fallback pass prefetches the discarded pass's router choices" idea above is not implemented
  (follow-up work); the skip is real only for `KATANA_EXPERT_RAM`'s CPU arena (confirmed: 717 experts actually
  skipped, never fetched, in one measured run), same scope limit as P1.

### P11. One nested expert format instead of two copies; low-rank shared-basis experts

- **Solves.** Disk and RAM: the `.exb` now stores a hi record and a Q2_K record of the same expert.
- **Idea A (bit slices).** Quantize so that the low-precision expert is the most-significant slice of the
  high-precision one; "upgrading" a cold expert reads only the missing slice. SliceMoE's AMAT derives the low slice by
  truncating value and zero-point by the same shift, with no calibration (naive truncation degraded badly in its
  table) [paper]. Matryoshka Quantization (2502.06786, Google DeepMind) trains the nesting.
- **Idea B (shared basis).** Factor each expert matrix into a small expert-specific part times a combination of basis
  matrices shared by the whole layer; the basis stays resident, the per-expert part is small. MoBE (2508.05257,
  ICLR 2026) and RFID-MoE (2602.09316) report this on Qwen3-30B-A3B, the second one at 60% compression with rank
  allocated by routing frequency and effective rank; MoE-SVD (ICML 2025) is the training-free ancestor [papers;
  quality numbers not extracted, read before committing].
- **Already in katana.** Roadmap section 8 lists low-rank *attention* (a model family), not low-rank experts.
- **Applicability.** Both; most valuable on the phone (storage is 128-256 GB and the bundle adds 18.3 GB).
- **Effort.** Large (a new on-disk format, a new kernel for A; an offline optimizer for B, which the papers run in a
  training framework). K-quant blocks are not nested, so A cannot reuse Q4_K/Q2_K.
- **Changes output.** A: no for hot experts if the high slice is kept exact; B: yes.
- **Priority: 4.**

### P12. Self-speculative drafting by early exit

- **Idea.** Draft tokens with the first E layers, verify with the full model in one batched pass.
- **Grounding.** LayerSkip (2404.16710, Meta): 1.34-2.16x, but the model is trained with layer dropout and an
  early-exit loss. SWIFT (2410.06916) skips intermediate layers without training. DEL (2504.05598) picks the exit
  layer and draft length at run time (up to 2.5x). FlexEE (2609.17008) targets weight offloading: 1.25-1.27x with
  nothing offloaded, 2.8-3.2x with 50% offloaded, with exit supervision (so, trained) [papers].
- **Why low here.** The project already measured the verification side: a batched position costs 0.65 of a plain token
  and a served draft token 0.85 even at 100% acceptance, a ceiling of about 1.18x [katana, roadmap 7.1], and that was
  with a *free* draft. A draft that costs E/40 of a token and is accepted less often than a verbatim copy cannot beat
  it on the CPU path. The FlexEE result suggests where it would pay: when skipped layers are layers whose weights would
  have had to be *fetched*; that is the phone, and only if the working model's intermediate layers predict well without
  exit training (unknown; a logit-lens measurement per layer would answer it cheaply).
- **Effort.** Medium (the draft/verify/rollback machinery is `lookup.c`). **Changes output.** No (verified).
- **Priority: 5**; revisit when the batched pass costs close to one token.

### P13. Dynamic depth (skip layers per token)

- **Grounding.** Mixture-of-Depths (2404.02258, Google DeepMind) trains the model with per-token routing around
  blocks. Router-Tuning (2410.13184, EMNLP 2025) trains only small routers on a frozen model: 21% faster for 0.2% loss
  in its first version [paper]. AdaInfer (2403.02181) stops early from logit statistics without training.
- **Why low here.** It needs trained routers (the project trains only at night and only tool/planning data), and
  Qwen3.6's DeltaNet layers carry recurrent state that a skipped layer would not update. **Priority: 5.**

---

## 4. What the large labs are doing for constrained hardware, and what transfers

| Who | Direction (2024-2026) | Transfers to katana? |
|---|---|---|
| Google | Gemma 3n: MatFormer nested sub-models, per-layer embeddings kept on the CPU side, conditional parameter loading, KV sharing from the middle layer to the top layers (2x prefill) [vendor guide]; Matryoshka Quantization; Mixture-of-Depths | The memory placement ideas yes (P8). MatFormer, KV sharing and MoD are trained into the model: only by running such a model. |
| Qualcomm AI Research | Cache-conditional routing for MoE on phones | Yes, directly: P2. |
| Apple | "LLM in a Flash": windowing and row-column bundling for flash-backed inference | The bundling is what `.exb` does per expert; the neuron-level version needs sparse activations (P9). |
| Microsoft | BitNet b1.58 2B4T (2504.12285): natively ternary models with lookup-table CPU kernels; small models for NPUs | A model-family decision (ternary kernels would sit next to `cpu_lowbit.c`); outside the "minimum 24 GB class model" catalog today. Their large-scale serving/training stack is data-center work and does not apply. |
| Meta | LayerSkip; sub-billion models designed for phones (2402.14905) | P12, low. |
| NVIDIA | Small hybrid state-space + attention models (Hymba, 2411.13676); on consumer cards the driver's system-memory fallback | The fallback is the cliff the project measured at 92% VRAM. The hybrid direction matches the `granitehybrid` work. |
| Alibaba / Qwen | MoE with a few billion active parameters as the consumer design point; mobile inference paper (2506.10443): embedding rows read from flash on demand, mixed quantization, big.LITTLE balancing | The model family is the working model. The embedding point is already true here (mapped file: only touched rows are resident). Core balancing: P7 (c). |
| DeepSeek | Low-rank attention with compressed KV, sigmoid router, shared expert | Roadmap section 8. |
| SJTU IPADS | PowerInfer / PowerInfer-2: hot neurons on the accelerator, cold on the CPU, I/O pipelined with compute; a 47B model at 11.68 tok/s on a phone [paper], with models retrained for ReLU sparsity | The architecture is the neuron-level twin of katana's expert cache. The neuron level itself needs retrained models. |
| Groq, Cerebras | Custom silicon that removes the memory-bandwidth limit by keeping weights next to the compute | Not applicable as engineering. As a lesson it agrees with 1.2 item 6: the limit is bytes per token per second, so the consumer equivalent is to read fewer bytes (P1-P4), not to compute faster. |
| Mistral | Small dense models for edge devices | No technique to transfer. |

Academic systems specific to "MoE larger than the fast memory", the project's exact problem: Pre-gated MoE
(2308.12066), EdgeMoE (2308.14352), SiDA-MoE (2310.18859), MoE-Infinity (2401.14361), Fiddler (2402.07033; cold experts
on the CPU, what katana does), AdapMoE (2408.10284), HOBBIT (2411.01433), Cache-Prior (2412.00099), PreScope
(2509.23638), MoBiLE (2510.12357), SliceMoE (2512.12990), CECAR (NeurIPS 2026). katana already has the union of what
the 2023-2024 systems proposed (heat cache, CPU fallback, early-router prefetch, bundle, mixed precision by heat). The
two ideas from that line that it does **not** have are the ones ranked first here: making the *router* aware of the
cache (P2) and making the *precision/skip* decision depend on the gate weight (P1).

---

## 5. Looked at and not recommended

| Technique | Reason |
|---|---|
| Contextual sparsity of the dense parts (attention projections, shared expert) | Measured here as not viable on a SiLU model without retraining (`knowledge.md` 4); the literature needs ReLU-family or retrained models. These parts are half the reads of a token and stay dense. |
| Runtime-threshold activation sparsity inside a MoE expert (P9) | Measured here on the real Qwen3.6-35B-A3B: a 1% threshold already zeros 18.3% of an expert's neurons and changes 8.5% of next-token predictions (KL 1.44e-02), worse than the dense per-token oracle's 6% change at a much deeper 50% cut. No kernel built; see P9 above for the full table. |
| Draft trees / several candidate drafts | Already analyzed and rejected with numbers in roadmap 7.1. |
| A second small draft model | Against "minimum 24 GB class, no small dense models"; costs RAM the phone does not have. |
| Per-token learned expert allocators | The controlled comparison (2610.28369) finds they do not beat a static K consistently. |
| Sequence-level top-K (2511.06494), top-p routing trained into the model (2403.07652, 2405.14297) | Need training of the model. |
| io_uring for the SSD tier | Measured here: no faster than the thread pool, the device is the limit (`knowledge.md` 5c (c)). |

---

## 6. Suggested order

1. **P3 + P1 + P2 together, behind switches**, with one quality check (KL and top-1 agreement against the unmodified
   engine on the project's text, as a function of the share of expert uses that were degraded, skipped or rerouted).
   P3 is the control; P2 is tuned before P1. **Done (2026-11-28): all three implemented and checked, all stay off by
   default — see their own `[measured]` updates above and `docs/optimization-roadmap.md` section 4.**
2. **P7** (huge pages on the notebook; page-class check on the phone) and **P5** (domain heat from the UIOE label,
   prefill-informed warm-up): no change of output, small.
3. **P4** (certified two-stage head): first compute the spectrum of the head and the shortlist size on recorded hidden
   states; build only if the shortlist is small.
4. **P8** as input to the phone work in progress.
5. **P6**, then the measurement half of **P9**.
6. P10-P13 only if the earlier steps leave a gap that they address.

Everything above is a proposal. The gains quoted from papers were obtained on other models, other hardware and against
other baselines; none of them is a prediction for this engine.

---

## 7. Sources

Read for this document (abstract page or HTML full text, 2026-11-28):

- Mixture of Cache-Conditional Experts for Efficient Mobile Device Inference. arXiv:2412.00099. https://arxiv.org/abs/2412.00099
- HOBBIT: A Mixed Precision Expert Offloading System for Fast MoE Inference. arXiv:2411.01433. https://arxiv.org/abs/2411.01433
- SliceMoE (bit-sliced expert caching under miss-rate constraints). arXiv:2512.12990. https://arxiv.org/abs/2512.12990
- MoBiLE: Efficient Mixture-of-Experts Inference on Consumer GPU with Mixture of Big Little Experts. arXiv:2510.12357. https://arxiv.org/abs/2510.12357
- Don't Skip the Baseline: A Controlled Comparison of Dynamic Expert Skipping in MoEs. arXiv:2610.28369 (abstract 2026-11-28; HTML full text read 2026-11-28 for the P1-P3 revisit). https://arxiv.org/abs/2610.28369
- Prefetch-Steered Routing: Deterministic Cache-Aware Expert Selection for Offloaded MoE Decoding. arXiv:2610.34721 (PDF full text, 2026-11-28). https://arxiv.org/abs/2610.34721
- HOBBIT, Cache-Prior and SliceMoE re-read in HTML full text on 2026-11-28 for the models, K and threshold definitions.
- PreScope / LayerScope: predictive cross-layer scheduling for MoE inference. arXiv:2509.23638 (abstract only). https://arxiv.org/abs/2509.23638
- FlexEE: Self-Speculative and KV-Compatible Early Exiting for Offloading-Aware LLM Inference. arXiv:2609.17008 (abstract only). https://arxiv.org/abs/2609.17008
- CECAR: Cache & Expert Co-Aware Routing. NeurIPS 2026 poster (search summary only). https://neurips.cc/virtual/2026/poster/152287
- Introducing Gemma 3n: The developer guide (search summary). https://developers.googleblog.com/en/introducing-gemma-3n-developer-guide/
- Exynos 1580 / Galaxy A56 specifications (search summary). https://www.gsmarena.com/samsung_galaxy_a56-13603.php

Seen only as search summaries (title, id and headline claim; not read):

- PowerInfer-2: Fast Large Language Model Inference on a Smartphone. arXiv:2406.06282.
- LExI: Layer-Adaptive Active Experts. arXiv:2509.02753.
- MoE-Infinity. arXiv:2401.14361.
- MoBE: Mixture-of-Basis-Experts. arXiv:2508.05257. RFID-MoE. arXiv:2602.09316. MoE-SVD (ICML 2025). KBVQ-MoE. arXiv:2602.11184.
- Router-Tuning. arXiv:2410.13184 (EMNLP 2025).
- LayerSkip. arXiv:2404.16710. DEL. arXiv:2504.05598.
- CATS: Contextually-Aware Thresholding for Sparsity. arXiv:2404.08763.
- Sequence-level top-K routing. arXiv:2511.06494. Harder Tasks Need More Experts. arXiv:2403.07652. DynMoE. arXiv:2405.14297.
- Expert prefetch with neural estimators on intermediate states. arXiv:2603.19289.

Cited from memory (identifier and claim **not re-checked today**; verify before relying on them):

- Deja Vu: Contextual Sparsity for Efficient LLMs at Inference Time. arXiv:2310.17157.
- PowerInfer. arXiv:2312.12456. ProSparse. arXiv:2402.13516.
- LLM in a Flash. arXiv:2312.11514.
- Mixture-of-Depths. arXiv:2404.02258. AdaInfer. arXiv:2403.02181. SWIFT. arXiv:2410.06916.
- Pre-gated MoE. arXiv:2308.12066. EdgeMoE. arXiv:2308.14352. SiDA-MoE. arXiv:2310.18859. Fiddler. arXiv:2402.07033. AdapMoE. arXiv:2408.10284. Read-ME. arXiv:2410.19123.
- Not All Experts are Equal (NAEE). arXiv:2402.14800. Task-Specific Expert Pruning for Sparse MoE. arXiv:2206.00277.
- Matryoshka Quantization. arXiv:2502.06786. BitNet b1.58 2B4T. arXiv:2504.12285.
- MobileLLM. arXiv:2402.14905. Hymba. arXiv:2411.13676. Alibaba's mobile LLM inference paper. arXiv:2506.10443.
- SVD-softmax (Shim et al., NeurIPS 2017). Learning to Screen (Chen et al., ICLR 2019). arXiv:1810.12406.
- Cache sizes of the i7-11800H, DDR4/LPDDR5/PCIe/UFS line rates: public specifications; cache and DRAM latencies are
  order-of-magnitude figures.

---

## 8. Phone: next techniques after P1-P10 (research, 2026-11-28)

Written the same day, after P1-P10 were implemented and measured. Nothing in this section is implemented and
nothing in it was measured here; it is research and proposals only. Same tags as the rest of the document. Sources
for this section are in 8.7, split by how they were read.

The question behind it, in the owner's words: *"o que podemos fazer para ter um resultado melhor no celular?"*

What the day's measurements established and this section takes as given: on the Galaxy A56 the working model is
I/O-bound (about 7% of the experts fit in the free RAM), the proposals that leave the output untouched (P5, P6, P7)
gave real gains, and the five that cut bytes by changing what is computed (P1, P2, P3, P9, P10) degraded the output
too much at the settings taken from their papers.

### 8.1 Why the paper thresholds failed on a top-8 model

Three independent findings from the 2026 literature explain the day's results, and they point to a change of
*formula*, not only of threshold.

**(a) The thresholds are quantiles of a statistic whose distribution depends on K.** P1 used HOBBIT's rule: with
the selected experts sorted by normalized gate weight, s_i = the sum of the weights ranked above expert i; low
precision if s_i > 0.6, skip if s_i > 0.9. On a top-2 model s_2 = w_1, which lies in [0.5, 1): 0.6 and 0.9 sit in
the *tail* of that distribution, and the paper reports that only 30% of misses go to low precision and 3% are
skipped [paper]. On a top-8 model the same statistic behaves differently by construction [estimate, my arithmetic]:

- w_8 is the smallest of eight weights that sum to 1, so w_8 <= 0.125 always, and s_8 = 1 - w_8 >= 0.875. With any
  concentration at all s_8 > 0.9: **the last expert is skipped on almost every token, in every layer where it is
  not resident.**
- s_5 = w_1 + ... + w_4 >= 0.5 always, and > 0.6 as soon as the top four hold slightly more than their uniform
  share: **ranks 5 to 8 go to low precision on almost every token.**

So the same two numbers move the rule from "degrade one expert on the confident 30% of misses" to "degrade four of
eight and drop one, always". The mass removed per event is similar (at most 0.1 in both cases); the *rate* is what
changed, by more than an order of magnitude. This matches what was measured: 204 experts skipped in 16 tokens x 40
layers = 640 routing decisions, about one skip every three decisions, counting only non-resident experts. The same
argument applies to MoBiLE's K/2 (P10): K/2 on a top-2-style model drops the weaker of two experts, on this model it
drops four, and the measured fallback rate (67-94% against the paper's 11-21%) is the consequence.

**(b) A fine-grained router has a "certain head" and an "uncertain tail".** "Certain Head, Uncertain Tail"
(2602.02443) measured router scores by rank on Qwen3-30B-A3B (128 experts, 8 active; the predecessor of the working
model): scores fall sharply from rank 1 to rank 5 (a gap above 3.9%) and are then almost flat, less than 1.5% of
total difference from rank 5 all the way to rank 32 [paper]. The boundary sits at about K/2. Two consequences:
(1) ranks 5-8 are individually *not* chosen with confidence: the router has about 28 near-equivalent candidates for
those four seats; (2) the head (ranks 1 to K/2+1) is where the decision is real. The paper's own method keeps the top
floor(K/2)+1 experts deterministically and samples the rest from ranks up to 4K, with the original weights
renormalized over the chosen set, and reports *better* best-of-N accuracy, not worse (pass@32 85.4% -> 91.9% on one
benchmark) [paper]. P2 as implemented did the opposite of what this structure allows: it added one bonus
(lambda x the whole logit range) to every resident expert *before* the top-K, so with lambda = 0.5 a resident expert
far outside the candidate set could displace a head expert. The head must be protected and the substitution confined
to the tail (P15).

**(c) Fine-grained experts are less substitutable than coarse ones, and sigmoid routers tolerate less.** "Faster MoE
LLM Inference for Extremely Large Models" (Findings of ACL 2026; the ASET paper) studies skipping on K = 6-8 models:
on a softmax-routed model (K = 6) the task score stays within 1% down to an average of 3.3 active experts and loses
6-7.5% at 2; on a sigmoid-routed one (K = 8) the curve is unstable, which the authors attribute to sigmoid weights
being more uniform across the retained experts, so that removing any of them hurts more; and the best per-layer
pattern *reverses* between the two models (descending for one, ascending for the other) [paper]. Its unifying
formula treats skipping as k(x) = the smallest k whose retained probability mass reaches a token-dependent threshold
tau(x); fixed top-K and fixed thresholds are the special cases where tau ignores the token. "Don't Skip the
Baseline" (2610.28369, now read in full text) agrees from the other side: on Qwen3-30B-A3B and Gemma4-26B-A4B K = 6
is "a minor quality loss", quality collapses below about 2 effective experts (Qwen3) or 3 (Gemma 4), and no dynamic
method beats the static baseline by more than about 2.6 points [paper]. "Super Experts" (2507.23279) adds a hard
exception: Qwen3-30B-A3B has three experts (layers 1, 2 and 3) whose removal alone takes GSM8K from 89.6 to 42.4 and
makes the model loop; they are found by the magnitude of their output, not by gate weight or frequency [paper]. Any
rule that degrades by gate weight or heat can hit them.

**(d) The yardstick differs.** Every paper above reports *task accuracy* ("within 1%"). The project's check is the
KL of the next-token distribution and top-1 flips over 16 tokens against the unmodified engine, with a precedent of
"too risky" at KL ~1e-3. These are not the same bar. K = 6, which the controlled comparison calls a minor loss on
these exact model families, measured KL 1.56e-01 and 5 flips of 16 here. A KL of 0.1 nat is roughly a 10% rise in
perplexity [estimate]; the cache-prior paper accepted 0.1% to 3%. So part of the gap is real (the settings were too
aggressive for K = 8, by (a) and (b)), and part is that the project's bar is one to two orders of magnitude stricter
than the bar under which those papers call a technique "lossless". Which bar applies to the phone is the owner's
decision (8.5, question 1).

### 8.2 Proposals

Same format and effort scale as section 3. Numbering continues from P13.

### P14. Gate-weighted heat: keep the head resident, let the tail churn

- **Solves.** Misses, without touching the router. The arena's heat goes up by a flat 1.0 per use (`heat[e] += 1.0f`),
  so an expert that filled an interchangeable tail seat once counts as much as the token's dominant expert.
- **Idea.** Make the heat increment proportional to the normalized gate weight (for example K x w_i, so the mean
  increment stays 1), optionally with a small floor. Eviction then prefers to keep head experts, the ones whose
  reuse on the next token is likely, and to evict tail experts, whose seat is close to a coin toss among about 28
  candidates (8.1 (b)). A second, independent rule from the same source below: never let the arena budget fall under
  one token's worth of experts plus a margin (more than 320 entries for this model), because recency-based policies
  collapse below that point.
- **Grounding.** "Paging the Experts" (2609.29032) replays cache policies on route traces of *this exact model*
  (Qwen3.6-35B-A3B, 40 layers x 256 experts, top-8) on an iPhone 17 Pro Max: the minimum reuse distance of an expert
  is 312 distinct experts on every trace, so an LRU cache of 303 entries (512 MiB) has a hit rate of 0.00% and one
  of 341 entries (576 MiB) 38.6%; at 606 entries (1,024 MiB) LRU reaches 47.6% while the offline optimum (farthest
  next use) reaches 68.2%, and already 54.5% at 303 entries [paper]. That 20-point gap between LRU and the oracle at
  phone-sized budgets is the room an eviction policy has, with the output untouched. Its only predictor, "the
  previous token's top-weight expert in the same layer", was right 61.3% of the time [paper]: the head persists
  from token to token. FlashMoE (2601.17063) trains a tiny network on recency and frequency toward the oracle's
  choices: hit rate up to 21% above LRU on a small model, but only 7% more tokens/s on Qwen3-30B-A3B [paper], so a
  learned policy is not where to start. That the tail has *lower* reuse probability than the head is my inference
  from 8.1 (b) plus the 61.3% figure, **not a published result**; `katana tiersim` can replay it on recorded routes.
- **Already in katana.** Heat with decay per (layer, expert); P5(b) added counting by real occurrences in a batch.
  The gate weight does not reach the heat update.
- **Applicability.** Phone first (the budget is near the cliff: about 750 entries). On the notebook it changes which
  experts hold the VRAM slots.
- **Effort.** Small.
- **Changes output.** No by design. Caveat already found today under P5(b)/P6: with a mixed-precision (cold-copy)
  bundle, *any* change of eviction order changes which precision some experts are read at through the bypass path.
  That confound has to be closed first (make the bypass path honor the same hi/cold choice), or this must be
  evaluated without a cold-copy bundle.
- **Priority: 1.**

### P15. Tail-only cache-aware substitution (P2 with the formula corrected)

- **Solves.** Misses, at the router, without the damage P2 caused at lambda = 0.5.
- **Idea.** Three changes to P2. (1) **Protect the head**: the top k_keep = floor(K/2) + 1 experts by the unmodified
  score are always selected (5 of 8 here; 3 of 4 on GLM-4.7-Flash). (2) **Confine the candidates**: the remaining
  K - k_keep seats are filled from ranks k_keep+1 to r = 4K only (ranks 6 to 32 here), never from outside.
  (3) **Bound the bonus by the tail's own spread, not by the layer's range**: among those candidates prefer resident
  experts only when their score is within delta of the score of the expert they displace, with delta a fraction of
  the gap between rank k_keep and rank r for that token (so a flat tail allows substitution and a steep one forbids
  it). Mixing weights come from the unmodified scores, renormalized over the selected set, as in P2.
- **Grounding.** 8.1 (b): the paper that measured the flat tail on this model family replaces the tail by *random*
  draws from ranks up to 4K and does not lose accuracy [paper, 2602.02443]; choosing by residency instead of by a
  random draw is the same operation with a useful tie-breaker. The cache-prior paper (2412.00099) already notes the
  option of always keeping the top-J experts; CECAR (NeurIPS 2026, summary only) warns that a binary residency bias
  can destabilize routing, which is what the unbounded bonus did. Combining the two is my proposal; nobody has
  published this exact rule.
- **Already in katana.** `KATANA_MOE_CACHE_LAMBDA` (P2) has the residency mask and the hook; the selection loop needs
  the head/tail split and the bounded test in place of the additive bonus. (2026-12-08: P2 was removed from the
  code, mask and hook included; this proposal would have to bring them back.)
- **Applicability.** All three MoE working models. Largest effect expected on Qwen3.6 on the phone, where the tail
  seats are 3 of 8 uses per layer (37.5% of expert reads) and the tail is the part least likely to be resident.
- **Effort.** Small (CPU router).
- **Changes output.** Yes, but only through tail seats and only when a resident near-tie exists. The ceiling on the
  saving is the tail's share of the reads; it cannot remove head misses (P14 and P6 address those).
- **Priority: 1** among the proposals that change output. Check it against the same control as before (P3 at matched
  bytes), and under whichever yardstick the owner picks in 8.5.

### P16. Rate-calibrated, entropy-adaptive degradation with a protected set (P1/P3/P10 with the formula corrected)

- **Solves.** The cost of a miss, with a rule that means the same thing at K = 2, 4 and 8.
- **Idea.** Replace the fixed cumulative thresholds by four parts.
  (1) **Protected set, never degraded or skipped**: the head (ranks 1 to floor(K/2)+1), the shared expert, the
  experts flagged as "super" by output magnitude (one offline pass: maximum |down output| per expert, flag those
  above the 99.5th percentile and above a tenth of the global maximum), and the first few layers.
  (2) **Token-adaptive threshold** in ASET's form: over the sorted probabilities p_(1) >= p_(2) >= ..., let
  S = the mass of the original top-K, H_norm = the normalized entropy of the candidate set, and
  theta = theta_min + (theta_max - theta_min) x H_norm^gamma; keep the smallest k with
  p_(1) + ... + p_(k) >= S x theta. A peaked token keeps few experts, a diffuse one keeps all K; the budget is never
  exceeded. Ranks between k and K are the ones eligible for the low-precision copy or the skip, and only when not
  resident, as in P1.
  (3) **Calibrate to a rate, not to a number from a paper**: choose theta_min/theta_max by a search on recorded
  routing scores of the working model so that the *expected degraded mass per layer* hits a target (MatMoE does
  exactly this with a binary search for its precision threshold, in under a millisecond). Start from the rate the
  top-2 papers actually ran at: about 3% of misses skipped, about 30% at low precision.
  (4) **Per-layer budgets found on this model**, because the best layer pattern is model-specific and reverses
  between router types (8.1 (c)).
- **Grounding.** ASET (equations 4-9 of the paper, read in the PDF); "Don't Skip the Baseline" (the control and the
  collapse points); Super Experts (the protected experts); MatMoE (2611.01704: threshold found by binary search on
  calibration routing scores; reported against HOBBIT on Qwen3-30B-A3B with offloading, 244-580 ms per token against
  493-661) [papers]. GEMQ (2605.23078, abstract only) adds a warning: low-bit experts shift the router's inputs
  downstream, and it fine-tunes the router to compensate, which this project does not do.
- **Already in katana.** `KATANA_GATE_SKIP`, `KATANA_GATE_T1/_T2`, `KATANA_MOE_K/_KL` and the skip machinery of P1;
  missing are the protected set, the entropy term and the calibration pass.
- **Applicability.** Phone. Whether the working model's router is softmax or sigmoid matters (sigmoid tolerates
  less); read it from the model before choosing the starting rate.
- **Effort.** Medium (one offline statistics pass, the rule itself is small).
- **Changes output.** Yes. The first step is output-neutral and cheap: log the sorted normalized gate weights per
  layer on the project's text and compute, for the current T1/T2 and for candidate settings, the *rate* at which
  each rank would be degraded. That table alone confirms or refutes 8.1 (a) on Qwen3.6 before any quality run.
- **Priority: 2** (after P15; the logging step can be done immediately).

### P17. Core roles and heat: compute on the A720s, I/O and decode on the A520s, GPU for prefill only

- **Solves.** Contention for the one memory bus and the sustained-speed loss from thermal throttling.
- **Idea.** (a) Compute threads = the number of big cores (4 here), pinned to them. (b) Move the expert I/O,
  `MADV_POPULATE_READ`, checksum/decode and memcpy workers to the four A520s instead: they are idle, they are
  adequate for work that waits on UFS, and they do not take a big core away from a product. Today P7(c) pins those
  workers to the *big* cores, the opposite. (c) On the phone use the GPU for prefill and the CPU for decode, and do
  not run both bandwidth-bound at once. (d) Watch `/sys/class/thermal` (or the drop of `scaling_cur_freq`) and step
  the thread count down before the governor halves the frequency, instead of after.
- **Grounding.** The mobile performance study 2410.03613 (v5): decode peaks with the big cores alone and adding
  little cores *reduces* it on three of four SoCs; frequencies on one flagship SoC nearly halve by the 99th
  consecutive inference; decode is memory-bound on mobile GPUs (load-store units above 90% busy, L2 miss rate near
  100%) and is no faster than the CPU, while prefill is several times faster on the GPU; its explicit
  recommendation is GPU prefill + CPU decode and threads = big cores [paper]. This is the same shape as the
  project's own phone number (prompt 3.4-4.2 -> 7.0-7.3 tok/s with the tiled shader, generation flat at 3.3-3.8)
  [katana]. PowerInfer-2 and SERENO (OSDI 2026) were seen only as summaries.
- **Already in katana.** P7(c) (`et_detect_big`, `KATANA_EXPERT_PINBIG`); the hybrid CPU/GPU split per model. No
  thermal input anywhere.
- **Applicability.** Phone only.
- **Effort.** Small (an inverted mask for the I/O workers, a prefill-only GPU mode, a thermal poll).
- **Changes output.** No.
- **Priority: 2.** Note for (c): a prefill-only GPU mode would also keep the GPU out of the decode path where the
  reboot bug lives (8.4), but it does not avoid the setup-time crash itself.

### P18. Entropy-coded expert records, decoded by the idle cores at fetch time

- **Solves.** Bytes read from UFS per miss, with the output bit-identical.
- **Idea.** Store each expert record in the `.exb` with its quantization codes entropy-coded (static Huffman or a
  table-based arithmetic coder per record, in independently decodable chunks so that several cores decode one
  expert in parallel). Decode once, at fetch time, on the I/O workers; the arena and every kernel keep the present
  Q4_K/Q2_K layout. The decode cost is paid only on a miss, where the alternative is waiting for flash anyway.
- **Grounding.** LazyWeights (2611.17108): on GGUF-style 4- to 6-bit codes Huffman coding alone removes 6.2-20.7%
  of the bytes and lands within 1.2-2.1% of the zeroth-order entropy with all overheads; the same paper is the
  warning: *software* decoding in the token path took 54-69% of a token on a small board, which is why it must stay
  out of the hot path and only on misses [paper]. EntroLLM (2505.02380, summary only) is the earlier form with
  parallel decoding on an edge CPU. ZipMoE (2601.21198) does the cache-and-decompress scheduling for MoE on
  unified-memory boards, but compresses BF16 weights (to about 68-74%), not quantized ones, so its ratios do not
  transfer [paper]. "SSD Offloading ... Considered Harmful in Energy Efficiency" (2508.06978, abstract) is the
  reason fewer flash bytes also matter for the battery: flash reads dominate the energy of an offloaded token.
- **Ceiling [estimate].** 6-20% fewer bytes per miss; nothing for resident experts. Whether an A520 decodes faster
  than UFS delivers is unknown and decides the proposal: measure the entropy of the Q4_K and Q2_K code streams of
  this model first (an offline pass over the file, no engine change). If it is under 5%, drop the idea.
- **Already in katana.** No. The `.exb` record format and the worker threads are the place for it.
- **Effort.** Medium (format version, encoder in `katana bundle`, decoder in the fetch path).
- **Changes output.** No.
- **Priority: 3.**

### P19. A nested sub-2-bit slice for the experts that are never resident

- **Solves.** Bytes per miss for the coldest experts, and the duplicate storage of P11.
- **Idea.** Two findings sharpen P11's idea A. (1) MatMoE's "floor and compensation": the low-precision expert is
  the leading bits of the high-precision codes, plus one constant C = (2^(p_h - p_l) - 1) / 2 added at use; naive
  truncation collapsed to 0% accuracy in its table, the constant fixes the bias with no extra reads [paper]. That
  is a concrete recipe for one record with two readable precisions (read the first slice on a miss, the rest only
  when the expert warms up). (2) Below 2 bits: PT2-LLM (2510.03267, ICLR 2026; abstract only) ternarizes a trained
  model post-training and claims parity with 2-bit methods; PTQ1.61 (2502.13179, summary only) reaches 1.61 bits
  with a few 4-bit channels and binary elsewhere.
- **Against it.** Every method here fits its quantizer with calibration data and an optimizer (MatMoE: 128 segments
  and 40 epochs of a gradient method); none is a plain re-encoding. In this project that work would have to be
  written in C or done by an offline tool, and the project only trains at night. MatMoE's own floor is 2 bits with
  shared experts at 4. And today's P1 result says that reading *more* experts at Q2_K already moved the output by
  KL 0.2, so a colder copy starts from a worse position unless P16's protected set and rate are in place first.
- **Already in katana.** The Q2_K cold record and its kernel; `cpu_lowbit.c`.
- **Effort.** Large.
- **Changes output.** Yes.
- **Priority: 4** (not before P16 shows that the cold copy can be used at all at an acceptable rate).

### 8.3 Models better matched to this phone (questions for the owner, nothing downloaded)

Constraint checked first: the project's rule (2026-11-19) is a catalog of expert models for machines with 24 GB,
no small dense models, no old models. None of the candidates below was downloaded or tested.

| Model | Shape | License | Fit for the A56 | Verdict |
|---|---|---|---|---|
| SmallThinker-21B-A3B (2507.20984, July 2025) | 21B total / 3B active, 52 layers, 64 experts, 6 active; router placed **before** attention so expert reads start while attention runs; ReGLU experts (about 60% of neurons inactive, kernels skip them); 1 global + 3 sliding-window attention layers | Apache-2.0 [model card] | Designed for exactly this problem. Its card reports, at Q4_0 limited to 8 GB on a phone SoC, 15.5 tok/s against 0.18 for Qwen3-30B-A3B under the same limit, with its own engine [vendor claim]. 11.5 GB at Q4_0: still twice the free RAM here | The only candidate that changes the phone's situation by design. Costs: a new architecture in the engine (large), a 2025 model (the 2025 models were removed from `models/` by the owner), and its headline speed depends on the two features (pre-attention router, ReGLU skipping) being implemented. **Owner decision.** |
| IBM Granite 4.0 H Tiny | 7B, 64 experts, 6 active, hybrid state-space + attention | Apache-2.0 [from memory] | 4.3 GB: the only MoE that fits whole in the 5.4 GB. **Already supported by the engine and already on the device** (`granite.gguf`) | No download needed. It is below the 24 GB-class rule as a catalog model; as a phone-only profile it is the zero-cost option. **Owner decision** whether a phone profile may use it. |
| GLM-4.7-Flash (already a working model) | 64 experts, 4 active | - | Half the expert reads per layer of a top-8 model, and K = 4 is closer to the regime the papers' thresholds were written for | Already chosen; worth making the phone's default MoE over Qwen3.6 until P14-P16 land [estimate]. |
| MobileMoE S/M/L (Meta, 2026; 2605.27358) | 1.3B/2.8B/5.3B total, 60 experts, 4 active, 0.68-2.75 GB at 4 bits | FAIR Noncommercial Research | Fits easily | **Rejected: non-commercial license**, and far below the model class the project wants. |
| LFM2-8B-A1B (Liquid AI) | 8.3B / 1.5B active, convolution + attention hybrid | LFM Open License v1.0 (not Apache) | Fits at 4 bits | **Rejected:** license is not a standard permissive one, and its own card advises against programming and knowledge-heavy tasks. |

External reference point for expectations: the iPhone study above runs the *same* Qwen3.6-35B-A3B on an iPhone 17
Pro Max at 2.2-3.2 tok/s cold with a 512-1,024 MiB expert cache and 1.8-2.1 tok/s sustained over 512 tokens
[paper]. A flagship with faster flash does not make this model fast either; the model/phone mismatch is structural,
which is the argument for the first two rows.

### 8.4 Notes for whoever fixes the GPU reboot (Gemma 4 26B-A4B, Xclipse 540)

**Negative result first:** no paper, issue or vendor note was found that documents a *whole-device reboot* from
Vulkan compute or LLM inference on an Xclipse GPU. Searches covered the reference engine's issue tracker, Xclipse
and Exynos by name, the Samsung kernel driver, and Android GPU memory accounting. What exists is adjacent:

- Reports that Vulkan LLM inference *works* on Xclipse 940, and one that a vendor runtime's GPU backend fails to
  initialize on Xclipse 960 [search summaries].
- The mobile study 2410.03613: GPU runtimes crashed often enough on some Mali devices that two were excluded and
  one model had to be tested with 32-token prompts [paper].
- A compute shader that wrote past the end of its buffer "caused the GPU to crash entirely" on Android [forum,
  summary]; a per-allocation limit distinct from the heap size rejected a 2.0-2.6 GiB buffer on one desktop driver
  while another accepted it [issue, summary]; Mali returns `VK_ERROR_DEVICE_LOST` when an internal fixed-size
  region (180 MB) overflows even with correct API use [Vulkan docs, read].

Hypotheses, in the order I would test them. All are **[estimate]**; none is confirmed.

1. **An out-of-range access in the path that only this model exercises.** The crash is at setup, right after the
   line that reports 2,570 MB, and the same shaders work for E2B at 2,402 MB, so total size is an unlikely cause by
   itself. What differs is the expert-slot upload for `gemma4`, never run on this driver. Without the
   `robustBufferAccess` feature an out-of-range read or write is undefined, and a mobile driver may hang instead of
   returning an error; a hung GPU on a phone ends in a watchdog reset. Test off the phone: Vulkan validation layers
   and `robustBufferAccess` on the notebook with `KATANA_VK_FORCE_TILED=1` and this model; on the phone, zero expert
   slots.
2. **A limit that the 128-expert buffers cross and the dense ones do not:** `maxStorageBufferRange`,
   `maxMemoryAllocationSize`, `maxBufferSize`, or a 32-bit index x stride overflow inside a shader when one buffer
   holds a whole layer's experts. `katana vkcaps` can print the three limits.
3. **Unified-memory exhaustion at the kernel level.** The heap the driver reports (6.3 GB) is close to the total
   RAM, not to what is free (5.4 GB). GPU buffers are driver pages the low-memory killer cannot reclaim by killing
   the process quickly; the layers that stay on the CPU for this model add anonymous memory on top. If the kernel
   cannot reclaim, the result is a panic or a watchdog reset, not a clean `VK_ERROR_OUT_OF_DEVICE_MEMORY`. Use
   `VK_EXT_memory_budget` if the driver has it, and cap GPU allocations by `MemAvailable` minus a margin instead
   of by the reported heap.
4. **A single dispatch or upload that runs long enough to trip a GPU job watchdog.** Split it.

Evidence to collect before changing code [Android documentation, summary; file paths from memory]: the boot reason
after the crash (`getprop ro.boot.bootreason` and `sys.boot.reason`: `kernel_panic`, `watchdog` and a thermal
shutdown are different answers and each points to a different hypothesis above), and the previous boot's kernel log
if the build exposes it (`/sys/fs/pstore/console-ramoops*`, or the last-kmsg section of `adb bugreport`).

### 8.5 Decisions that belong to the owner

1. **Which yardstick decides a lossy switch on the phone:** the present one (KL and top-1 flips against the
   unmodified engine, precedent about 1e-3) or task-level agreement, as the papers use (8.1 (d)). Under the present
   bar no proposal that changes the router or the precision is likely to pass, P15 and P16 included; under a
   task-level bar K = 6 already passes in the literature on these model families.
2. **SmallThinker-21B-A3B:** download and add its architecture, despite being a 2025 model? (8.3)
3. **Granite 4.0 H Tiny as a phone-only profile**, although it is below the 24 GB-class rule? (8.3)
4. **GLM-4.7-Flash instead of Qwen3.6 as the phone's default MoE** until the miss rate of the top-8 model is dealt
   with? (8.3)

### 8.6 Suggested order for this section

1. Output-neutral and small: **P14** (after closing the cold-copy bypass confound), **P17**, and the logging step
   of **P16** (the per-rank rate table that tests 8.1 (a) on the working model).
2. **P15**, checked against the P3 control at matched bytes, under the yardstick chosen in 8.5.
3. **P16** in full, only if its logging step shows a usable rate.
4. **P18**, after the offline entropy measurement says there is more than 5% to gain.
5. **P19** last.

### 8.7 Sources for this section

How they were read matters more than usual here: every page marked "read" was fetched on 2026-11-28 through a tool
that returns an extraction of the page written by a small model, not the raw text, except the ASET paper, whose PDF
pages 1-9 were read directly. Long pages were cut at about 100,000 characters, noted below.

Read (full text or model card):

- Certain Head, Uncertain Tail: Expert-Sample for Test-Time Scaling in Fine-Grained MoE. arXiv:2602.02443 (first 100,000 of 109,000 characters). https://arxiv.org/abs/2602.02443
- Faster MoE LLM Inference for Extremely Large Models (ASET). Findings of ACL 2026, pages 43133-43151 (PDF pages 1-9 read directly; appendices not read). https://aclanthology.org/2026.findings-acl.2140.pdf
- Don't Skip the Baseline: A Controlled Comparison of Dynamic Expert Skipping in MoEs. arXiv:2610.28369 (HTML; figure values not available as text). https://arxiv.org/abs/2610.28369
- Unveiling Super Experts in Mixture-of-Experts Large Language Models. arXiv:2507.23279 (first 100,000 characters). https://arxiv.org/abs/2507.23279
- Routing-quality analysis of top-k routes on Qwen3-30B-A3B (title not captured). arXiv:2605.07260. https://arxiv.org/abs/2605.07260
- Paging the Experts: A Reproducible Characterization of Flash-Backed MoE Inference on iPhone. arXiv:2609.29032. https://arxiv.org/abs/2609.29032
- FlashMoE: Reducing SSD I/O Bottlenecks via ML-Based Cache Replacement for MoE Inference on Edge Devices. arXiv:2601.17063. https://arxiv.org/abs/2601.17063
- MatMoE: Matryoshka Mixture-of-Experts with Dynamic Mixed-Precision Quantization. arXiv:2611.01704. https://arxiv.org/abs/2611.01704
- LazyWeights: Decode-on-Demand Edge LLMs. arXiv:2611.17108. https://arxiv.org/abs/2611.17108
- ZipMoE: Efficient On-Device MoE Serving via Lossless Compression and Cache-Affinity Scheduling. arXiv:2601.21198 (first 100,000 characters). https://arxiv.org/abs/2601.21198
- Understanding Large Language Models in Your Pockets: Performance Study on COTS Mobile Devices. arXiv:2410.03613 v5 (first 100,000 characters). https://arxiv.org/abs/2410.03613
- SmallThinker: A Family of Efficient LLMs Natively Trained for Local Deployment. arXiv:2507.20984, and the model card. https://huggingface.co/PowerInfer/SmallThinker-21BA3B-Instruct
- MobileMoE-M-SFT model card. https://huggingface.co/facebook/MobileMoE-M-SFT
- LFM2-8B-A1B model card. https://huggingface.co/LiquidAI/LFM2-8B-A1B
- Vulkan samples, "Memory limits with Vulkan" (covers only one Mali limit). https://docs.vulkan.org/samples/latest/docs/memory_limits.html

Abstract page only:

- GEMQ: Global Expert-Level Mixed-Precision Quantization for MoE LLMs. arXiv:2605.23078.
- BEAM: Binary Expert Activation Masking for Dynamic Routing in MoE. arXiv:2605.14438 (trained masks; not used above).
- PT2-LLM: Post-Training Ternarization for Large Language Models. arXiv:2510.03267 (ICLR 2026).
- SSD Offloading for LLM Mixture-of-Experts Weights Considered Harmful in Energy Efficiency. arXiv:2508.06978.

Seen only as search summaries (not read):

- MxMoE. arXiv:2505.05799. MC-MoE. arXiv:2410.06270. MoPEQ. arXiv:2509.02512. QuantMoE-Bench. arXiv:2406.08155.
- EntroLLM. arXiv:2505.02380. PTQ1.61. arXiv:2502.13179.
- SERENO (OSDI 2026). https://www.usenix.org/system/files/osdi26-xin.pdf
- MobileMoE technical report. arXiv:2605.27358.
- Reference engine issue tracker: Vulkan on Xclipse 940 (issue 7351), per-allocation limit (issue 15054); a vendor runtime's GPU backend failing on Xclipse 960; a forum thread on an out-of-range compute-shader write on Android.
- Android documentation, "Canonical boot reason". https://source.android.com/docs/core/architecture/bootloader/boot-reason

From memory, not re-checked today: the license of IBM Granite 4.0 (Apache-2.0); the pstore and bug-report paths in
8.4; HOBBIT's 30% / 3% split is quoted from section 3 of this document, not re-read.

**Result (2026-11-28):** SmallThinker-21B-A3B implemented on the CPU (`src/engine/smallthinker.c`), selftest OK on
notebook and phone, correct chat answers; on the phone the 13 GB Q4_K_M does not fit in RAM and streams from flash
(~0.1 tok/s printed, not measured). Its two speed features (ReGLU skipping, reads during attention) are not
implemented yet. Details in `docs/new-models.md`.
