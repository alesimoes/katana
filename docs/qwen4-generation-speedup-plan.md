# Generation speed of Qwen4 (and Qwen3.6): how to get +10 tok/s, and where that is not possible

Written on 2026-12-13, on `main` at `6ae6628`. Design only: no code was changed, nothing was compiled, no model was
run for this file. Every number marked "measured" is copied from `docs/handoff.md`, `docs/qwen4-beats-qwen3-plan.md`,
`docs/qwen4-prompt-plan.md` or `docs/optimization-roadmap.md` 7.1; everything else is an estimate and says how it was
derived.

Owner goal: at least +10 tok/s in the generation of Qwen4-35B-A3B (today 36.0 short / 31.0 long, RTX 3050 4 GB,
about 60 GB of RAM, 16 threads), with shared code so that Qwen3.6-35B-A3B gains too, card first.

## 1. Summary

- **Lossless, on every kind of text: no.** One-token generation is bound by the card (23.9 of 27.8 ms busy, products at
  the card's memory bandwidth). The lossless trims still open add up to about 1-1.5 ms/token on the short prompt
  (36 -> 37.5-38 tok/s) and about 2 ms on the long one (31 -> 33). +10 needs 6.1 ms/token; it is not there.
- **Lossless, on text that repeats the context (edits, tool calls, quoted code, file rewrites): yes, probably.**
  Speculative generation by repetition can give +10 to +30 tok/s there, **but only with a new verification pass**
  (section 3). Run on the prompt batch path as it is, a pass of 4 positions costs about 3 plain tokens, the same
  ratio that was measured on the CPU on 2026-11-24 (0.65 B + 0.35) and that made lookup decoding lose; the 80 tok/s of
  the prompt come from 256-token passes and do not carry over to passes of 2-8.
- **Free prose: +0 to +2 tok/s lossless** with the context draft; maybe +3 to +5 with a second draft source that is
  not proven (section 4.4). +10 on prose needs a lossy change (section 8, owner decision); the one with the best
  ratio is lower-bit dense weights on the card (estimate +6 to +14 tok/s on all text, quality unknown).
- Everything hangs on three numbers that nobody has measured: the cost of a K-wide card pass for K = 2, 4, 8, how
  many cold experts neighbouring positions share, and the acceptance rate of the draft on real agent output. Step 0
  measures the three with little code and decides whether the rest is built.

Estimates by kind of text (Qwen4, short context, base 36.0 tok/s; derivation in section 5):

| text | expected | pessimistic (step 0 shows a dear card pass) |
|---|---|---|
| verbatim copy (file rewrite, `old_string` of an edit, quotes) | 60-75 tok/s (+24 to +39) | 50-55 (+14 to +19) |
| code edit / rewrite with the source in the context | 43-52 (+7 to +16) | 39-43 (+3 to +7) |
| new code, nothing to copy | 37-40 (+1 to +4) | 36-37 |
| free prose | 36-38 (+0 to +2) | 36 (policy keeps the loss under 1%) |
| long context (base 31.0): copy / edit / prose | 45-58 / 36-43 / 31-32 | 40-45 / 33-36 / 31 |

Qwen3.6 (base 36.2 / 29.8) is bound by the CPU cold experts, not by the card, so a wide pass rides less on idle
hardware: expect about 1.5-1.7x on copy (54-62 tok/s), 1.1-1.25x on edits (40-45), nothing on prose.

## 2. Where a generated token goes today (measured, 2026-12-13, `KATANA_Q4_PROF=3`)

Qwen4 short, loop 27.8 ms: card busy 23.9 (DeltaNet 7.4, hyper-connection reads/writes 5.0, attention 3.3, head 3.1,
hot experts 2.5, shared expert 1.3, router 0.6), card idle 2.8, cold experts on the CPU 14.1 (hidden under the card
by the deferral, except about 1.9 ms), outside the token 0.86. Long: loop 32.2 ms, card bound in 88% of the layers.

Two facts decide the design:

1. **The card is the critical path and the CPU is idle half of the token.** The card products run at 170-180 GB/s of a
   card that has about 190: more positions in the same product read the weights once, so they cost compute, not
   bandwidth.
2. **A cold expert is 1.77 MB read from RAM for one position** (65 us per pair, about 217 pairs per token, 68% of the
   expert uses with 8 resident slots). In a pass of K positions this work grows almost linearly with K, because each
   position picks its own experts. It becomes the critical path from K = 2-3 on.

Qwen3.6 short, 27.05 ms (measured 2026-12-11): card wait 7.9, cold experts 15.3 (55% of the uses), head 2.5.

## 3. The verification pass: a K-wide token, not the prompt batch

### 3.1 Why not the batch path as it is

`q4_forward` already sends 2 or more tokens to the card batch (`vk_batch_min` = 2). Problems for a pass of 2-8:

- No overlap of CPU and card: the batch runs the dense chain, then the experts (the two-pass stagger was not built).
  Estimated serial cost for K = 4: dense 20-35 ms, hot + shared 4, cold experts 40-48, head 4, sync 5: 74-97 ms =
  2.7-3.5 plain tokens. At 100% acceptance that is 1.15-1.5x; at 80% it loses.
- The batch computes the exact sum; default generation defers the cold experts (`vk_moe_ffn_x`, lossy, on by
  default). A token verified by the batch is judged by a different function than a token generated alone.
- The batch kernels (`mm` tiles, `dn_seq`, `att_flash`) sum in another order than the one-token kernels (`q4mv`,
  `mv_*`, `dn_step`, `att1f`): last-digit differences on top.
- Logits: `q4_batch` brings only the last row and the head then runs on the CPU (12.9 ms measured per row).
- The n-gram window goes back to the CPU on every switch (`q4g_ple_home`: 9 blocking reads).
- Tile cost at B = 2-8 is unknown (a 64x16 tile may cost the same for 2 columns as for 16).

### 3.2 Design: `q4g_token` generalized to K positions (K = 1 is today's path)

One code path. `q4g_token(m, tok, pos, want)` becomes `q4g_tokens(m, toks, K, pos, rows)`; K = 1 must record the same
commands and use the same SPIR-V as today (K as a specialization constant, so the K = 1 pipelines are unchanged).

- **Products.** `xK` variants of the one-token kernels (`q4mv`, `mv_q8`, `mv_bf16`, `mv_f32`, the expert kernels behind
  `vk_gmv_multi`, the head): each weight block is decoded once and dotted with K input vectors, **each position with
  its own accumulators and the same reduction tree as the one-token kernel**. Per position the arithmetic is the
  one-token arithmetic, so the result is bit-identical to a plain token (to be proven by the tests of section 7).
  Weights are read once: bandwidth as for one token, compute times K.
- **Sequential parts, per position in order, inside the same layer:** hyper-connection normalization/mix (`q4hc`, one
  group set per position), `dn_step` K times (0.53 ms per token for the 30 layers, measured), attention K times with
  the K new KV rows written first (position i attends over rows < pos + i + 1; same `att1f`/sparse chain as today),
  n-gram shader K times (the CPU gathers the K table rows while the card runs layer 0).
- **Experts.** Routing for the K positions on the CPU in position order (heat decay and counts applied per position,
  as K plain tokens would). Hot pairs on the card (positions that hit the same slot share the weight read). Cold pairs
  on the CPU, grouped by expert (weights opened once per distinct expert; the per-position dot keeps the one-token
  kernel order). **Deferral exactly as today, per layer:** hot + shared sums go to the residual, the next layer's
  mixer block for all K positions is queued, the CPU does the colds, `q4fin` adds them for the K positions. Same rule
  (`q4g_tok_card`, `KATANA_MOE_DEFER`, `KATANA_MOE_DEFER_MASS`), so default and exact modes both keep their meaning.
- **Head.** One `xK` product after the final mixer, K rows of logits in one read (K x 0.6 MB).
- **Qwen3.6.** The same generalization of its one-token card path in `src/engine/qwen35.c` (no mixers, no n-grams, no
  indexer); the `xK` kernels, `vk_moe_ffn_x` with K positions and the DeltaNet snapshot are the shared pieces
  (`vk_moe.c`, `vk_dense.c`, `qwen35.c` `VkDn`). Build the shared pieces once and both models use them.

### 3.3 Estimated cost of a pass (Qwen4, short context; one plain token T1 = 27.8 ms)

- Card: one token is about 15 ms of bandwidth-bound products plus head 3.1, hot 2.5 and per-position work. The large
  batch does about 4 ms of dense compute per token (2.3e9 weights per token, about 575 G multiply-adds per second);
  one token at bandwidth uses about 150 G/s. So a second position should be nearly free in the products and from
  K = 4 on the card becomes compute bound. Estimate card(K) = 24 + (K - 1) x (3 to 6) ms: 28-32 (K = 2), 36-45 (4),
  52-70 (8). This is the least certain number of the design.
- CPU cold experts: 14.1 x K x (1 - s) ms, s = share of cold picks that neighbouring positions have in common
  (unknown; 8 slots catch 32% of the uses, so the choice is skewed; assumed 10-25%): 24-27 (K = 2), 40-48 (4),
  79-96 (8).
- Pass = max(card, colds) + about 4 ms that do not overlap (routing, uploads, reads; the idle 2.8 ms of today).

| K | pass, ms | in plain tokens C(K) | ms per position at 100% acceptance |
|---|---|---|---|
| 1 | 27.8 (measured) | 1.00 | 27.8 |
| 2 | 32-36 | 1.15-1.30 | 16-18 |
| 4 | 46-54 | 1.65-1.95 | 11.5-13.5 |
| 8 | 85-102 | 3.05-3.65 | 10.6-12.8 |

The floor is the cold experts: about 11-12 ms per position, the same floor the prompt has (85 tok/s = 11.75 ms).
Long context: each position adds about 5 ms of sparse attention on the card (q/k/v 1.45, indexer 2.5, core 0.96
measured per token), so C(4) is about 1.9-2.1.

Speedup of a pass with per-token acceptance p (served tokens 1 + p + ... + p^(K-1), rollback about 0.1 T1 on a miss),
with the central costs C(2) = 1.2, C(4) = 1.8, C(8) = 3.4:

| p | K = 2 | K = 4 | K = 8 |
|---|---|---|---|
| 1.00 | 1.67 | 2.22 | 2.35 |
| 0.95 | 1.62 | 2.04 | 1.93 |
| 0.90 | 1.57 | 1.78 | 1.63 |
| 0.80 | 1.48 | 1.51 | 1.19 |
| 0.60 | 1.31 | 1.11 | below 1 |
| 0.40 | 1.14 | below 1 | below 1 |
| 0.30 | 1.06 | below 1 | below 1 |

**K = 2 is the interesting case**: one draft token riding on a card that is bandwidth bound and a CPU that is idle half
the time pays from p of about 0.3. K = 8 pays only on real copies. With the serial batch path instead (C(K) = 0.35 +
0.66 K) the K = 4 column reads 1.33 at p = 1 and 0.97 at p = 0.8: not worth building.

### 3.4 Undoing a wrong bet

State written by a pass over positions pos .. pos+K-1, and what a miss after `a` accepted drafts (positions 0..a
stay) does to it:

| state | where | size | on a miss |
|---|---|---|---|
| DeltaNet state + conv ring, 30 layers | card (`q4g.dn.st`, `ring`) | about 66 MB (measured for Qwen3.6, same backbone) | restore the snapshot, replay `dn_step` for positions 0..a |
| KV rows of the 10 attention layers | CPU cache + card mirror | - | nothing: rows >= committed position are rewritten before they are read; clamp `q4g.kvn` |
| indexer: open block sums (`iacc`), closed block keys (`ikey`, card `iac`/`ky`) | CPU + card | 10 x `ihd` floats + rows | restore `iacc` from a CPU copy, re-add the kept contributions of 0..a in order, set `q4g.ikup`/`q4_ikdirty` back |
| n-gram token history (`q->hist`) | CPU | 8 ints | rebuild from the token list |
| n-gram conv window (ring `pr`, slot = position mod S) | card | about 0.3 MB | copy back only the slots written by positions a+1..K-1 from the snapshot |
| expert heat, slot stamps, clock | CPU | 41 KB | restore heat, re-apply the picks of 0..a; loader requests already made stay (cache policy only) |
| sampler history, grammar state | CPU | - | nothing: only emitted tokens are pushed (as `generate` does today) |
| `q4g_pos`, `q4g.ppos`, prefix-cache bookkeeping | CPU | - | set to the committed position |

DeltaNet, the only expensive one:

- **Snapshot** before the pass: 30 `kvk_buf_copy` in the queue, 66 MB card to card (132 MB of traffic, about 0.8 ms of
  card time). Every pass pays it.
- **Miss:** copy back (0.8 ms) and run `dn_step` again for the accepted positions from the step inputs kept by the
  pass (q/k/v, z, alpha/beta per position and layer, about 12 MB for K = 8): 0.5 ms per accepted position. Same
  shader, same inputs, same order: bit-identical state. No accepted token is recomputed through the model.
- **K = 2 without any copy:** the last position's `dn_step` writes the state to a second buffer (binding 6 split in
  read and write). Accepted: swap the two handles. Rejected: the first buffer already is the state after position 0.
  The arithmetic of `dn_step` does not change. Worth doing since K = 2 will be the most frequent pass.
- **Memory.** About 80-90 MB of VRAM (snapshot 66, step inputs up to 12, K-wide work buffers and logits about 10). The
  card is full (3571 MB). Do not take it from the KV mirror (39 KB per position: 88 MB = 2250 positions) nor from a
  resident slot. The temporary-slot pool (108 MB with 64 slots on Qwen4) is idle during generation and its content is
  rewritten by every prompt layer-pass: use it as the snapshot area. Qwen3.6 at context 4096 has 16 temporary slots
  (27 MB): there the budget rule reserves the difference (about one resident slot of 15). CPU RAM: under 1 MB.
- Cost in the tables above: about 1 ms per pass, 1.5-4.5 ms per miss.

A turn must end with the state of the last emitted token (`spec_finish` before anything else calls `forward` /
`forward_seq`, before the prefix is saved, at the end of each console/agent turn), as the removed `lk_finish` did.

## 4. The drafter

### 4.1 Context n-gram with a copy cursor (stage 1)

- Token history of the conversation (prompt + generated), recorded where `forward` and `forward_seq` are called.
- Index: hash of each trigram to the list of positions where it ends (the linear scan cost 38 us over 100,000 tokens,
  measured; the hash is for the longest-match rule, not for speed).
- Candidate: among earlier occurrences of the last 3 tokens, the one with the longest backward match (up to 64), ties
  to the most recent. The match length is the confidence signal (bucket 3, 4-7, 8-15, 16+).
- **Copy cursor.** After a fully accepted pass the next draft continues from the same source position without a new
  search; after a miss the cursor is dropped and the search runs again (re-sync after an edited token is the common
  case in rewrites).
- `find_draft` of `forward.c` (K fixed at 3, last occurrence) is replaced by this; the old dense-graph loop then
  calls the same driver (one mechanism, no second switch).

### 4.2 Draft length and switching off

- Per bucket, a moving acceptance rate p (start: 0.5 for bucket 3, 0.9 for 16+). The engine times its own passes:
  moving average of C(K) for K in {2, 3, 4, 6, 8} and of the plain token.
- For each K: expected served tokens / (C(K) + miss cost). Take the best K; draft only if the ratio is above 1.05.
  No measurements yet: use the central column of 3.3.
- Safety: if the measured ms per served token with drafts is worse than plain over the last 32 tokens, no draft for 16
  tokens, doubling up to 1024 (the removed policy; it kept the loss on new code at 0-3% on the CPU).
- No draft: inside a constrained-grammar span unless the grammar itself gives the token (4.3), when fewer than K
  context positions are left, when images are in the context, or when the K-wide path is unavailable (model not on
  the card path, VRAM for the snapshot refused).

### 4.3 Grammar-forced tokens (agent, stage 1b)

When the tool-call grammar allows exactly one token, that token is certain: a draft with p = 1 that needs no context
match (JSON punctuation, key names, the call skeleton). Today `generate` turns the draft off under a grammar. The
agent's output is mostly tool calls whose arguments are paths and file text already in the context, so 4.1 + 4.3 cover
its most frequent case. Needs a sampler query "the only allowed token here, if any" (to be checked in
`src/engine/sampler.c`; not read in detail for this design).

### 4.4 A second source for prose (stage 2, unproven)

A K = 2 pass pays from p of about 0.3 (if C(2) is really about 1.2). A cheap predictor of one token could then help
on prose: an n-gram table learned by katana itself from the text it generated and read (suffix counts in
`~/.katana`, no external data), used only when its own confidence is high. If it drafts 30% of the positions at
p = 0.7: (0.7 + 0.3 x 1.7) / (0.7 + 0.3 x 1.2) = 1.14x, about +5 tok/s. Both figures are guesses. It costs nothing to
find out before building: replay saved token streams through the table and count (step 0, item 3).

## 5. Where the estimates of the summary come from

Acceptance measured on 2026-11-24 (Qwen3.6, match of 3, CPU): whole-file reproduction 61% with the adaptive policy
and 216-245 of 217-253 once the policy drafted long (95%+); rewrite of three functions 35%; new code 6 of 26. Those
are per-draft rates with the old "last occurrence" rule; the longest-match rule and the cursor should raise them on
copies and are the reason for K = 2 on the uncertain ones.

- Copy: p = 0.95-0.98, K = 8 and 4: 1.9-2.2x on the copied spans; with 80-90% of the answer inside such spans:
  1.65-2.1x = 60-75 tok/s.
- Edit / rewrite: 40-60% of the tokens served by drafts, mix of K = 2 at p = 0.6-0.8 and K = 4-8 on long matches:
  1.2-1.45x = 43-52 tok/s.
- New code: drafts for 15-25% of the tokens (identifiers, boilerplate) at K = 2: 1.03-1.12x.
- Prose: few matches, low p: the policy mostly refuses; 1.0-1.05x.
- Pessimistic column: card(K) = 24 + (K - 1) x 8 ms and s = 0: C(2) = 1.35, C(4) = 2.3, C(8) = 4.4.
- Qwen3.6: colds 15.3 ms are already the critical path, so C(2) is about 1.25 and C(4) about 2.3.

## 6. Where it is switched on

One driver at the level of `forward`: `spec_next(m, token, pos)` returns the logits after `token`, running a wide pass
when the drafter says so and serving the next calls from the kept rows while the caller's sampled token equals the
draft. The caller keeps sampling exactly as today (temperature, top-k/top-p, penalties, grammar), so with temperature
above 0 the output distribution is unchanged (a deterministic draft accepted only when it is the sampled token).

| loop | file | note |
|---|---|---|
| `katana run` | `src/engine/forward.c` `generate` | replaces the fixed 3-token draft; diagnostics (`KATANA_FORCE_TOKENS`, logits dumps) keep it off |
| chat and agent | `src/app/console.c` `gen_console` (called by `src/agent/loop.c`) | the main target; `spec_finish` at the end of the turn |
| HTTP servers | `src/app/server.c`, `src/app/openai.c` | same call; one conversation per model state, so no extra care |
| summaries, delegation, knowledge | `src/agent/context.c`, `src/agent/delegate.c`, `src/app/knowledge.c` | same call; summaries quote the conversation, so they should gain |

On by default once section 7 passes (project rule: what is new enters switched on); `KATANA_DRAFT=0` remains as the
measurement switch for the A/B, not as a way back to an old path.

## 7. Same output, and how to measure

### 7.1 What "same output" can mean here

Plain generation is not bit-reproducible today: which experts are hot depends on the loader thread's timing; hot
experts run on the card and cold ones on the CPU with different last digits; with the deferral on, the hot/cold split
also changes which terms the next mixer sees. So the guarantee is stated in two levels:

1. **Frozen-slot identity (testable, must hold).** With slot installs frozen (a test switch that stops
   `loader_install` during the run), the logits of every generated position with drafts on are byte-identical to the
   run with drafts off, in default and in `KATANA_MOE_DEFER=0` mode. This is what the `xK` kernels with per-position
   one-token arithmetic, the replayed `dn_step` and the restored heat buy. If a kernel cannot keep the reduction order
   for K > 1, that is a design failure to report, not a tolerance to widen.
2. **Normal runs.** A token is emitted only if the sampler chose it from logits computed over the true prefix; a draft
   token never influences a kept value. Differences from a plain run are the ones two plain runs already have between
   them (slot timing). Greedy near-ties can therefore still flip, as they do today between binaries.

If step 0 forces the fallback of verifying through the batch path, level 1 is lost (exact sum against deferred sum,
other summation order) and the feature changes the output: that would fall under the owner's rule for lossy
techniques. This design does not propose that fallback.

### 7.2 Correctness tests

- Tiny model (`tools/tinymodel/qwen4exp_test.sh`, new cases): forced drafts with a deviation every 11 tokens (the old
  `lookuptest` scheme), K = 2, 4, 8, card path, default and exact mode: logits byte-identical to the plain run at
  every position; after `spec_finish`, one more token identical; state hand-over to a batch pass and to the disk
  prefix identical. Same for the tiny qwen35moe.
- Real Qwen4 (frozen slots): `katana run` 256 greedy tokens on S and L, drafts forced on (policy off), per-position
  logits dump compared with drafts off; then policy on, same check. Passes crossing: a sparse-index block close
  (pos % ratio), the dense/sparse attention switch, the mirror limit `kcap`, the n-gram ring wrap, the context end.
- `q4bdiff` exact 512, `rawlogits 1024`, Qwen3.6 `bdiff 512 64`: unchanged against the previous binary (K = 1 path).
- Temperature 0.7, fixed seed, frozen slots: same tokens with drafts on and off.

### 7.3 Speed measurement

- Texts (fixed files, saved with the results): (1) reproduce a 120-line C file with one added function; (2) an agent
  edit turn (tool call with `old_string`/`new_string` taken from a file in the context); (3) rewrite three functions;
  (4) new code from a description; (5) free prose in English; (6) free prose in Portuguese; (7) question over the long
  context (3330 tokens) with quotes; plus the codebench groups (code, news, qa, web) for wall time per task.
- Method of the project: `tools/heavy.sh`, card in use (never CPU only), mains power, load below 1 at each start, heat
  restored, 3 alternated rounds drafts off / on, medians. To compare speed on the same text even if a near-tie flips,
  the second run of each pair is forced to the tokens of the first (`KATANA_FORCE_TOKENS` extended to work with the
  draft driver: the forced token plays the role of the sampled one).
- Report per run (`[especulacao: ...]` line): plain tokens, passes by K, drafted and accepted per bucket and per
  position in the pass, misses, ms per plain token, ms per pass by K, ms per served token, tok/s, rollback ms.
- Report every text, including the ones that lose. Acceptance without the speed (or the reverse) is not a result.

## 8. Other gains

### 8.1 Lossless (add to the above)

| item | basis | estimate |
|---|---|---|
| hot experts submitted ahead, card waiting on a host event | 0.8 ms idle before the hot experts (measured) | 0.5-0.8 ms/token: +0.7 to +1.0 tok/s short |
| parallel rank in the one-token `att_isel` pick | 1.09 ms/token on long (measured) | 0.8 ms: +0.8 tok/s long, 0 short |
| indexer q fused with the q/k/v read | 1.24 ms/token on long (measured) | 0.3 ms long |
| CPU cold-expert kernel | colds run at about 28 GB/s while the CPU head read 42 GB/s on this machine (both measured); the gap may be Q4_K decode, TLB misses on scattered 1.77 MB blocks, or prefetch restarts. Candidates: software prefetch of the next expert's blocks, experts of the pack in huge pages, one expert per thread group | unknown until the probe of step 0; if 10-25% of the cold time: Qwen4 plain +0.3 to +1 tok/s (colds are mostly hidden), **Qwen3.6 plain +2 to +5** (colds are its critical path), and 5-10% on every wide pass of both models (colds are the floor there) |
| resident slots per layer by measured hit gain instead of 8 everywhere (same VRAM) | hit rate 32% with a uniform split; layers differ in skew (not measured) | 0.2-0.5 ms/token plain, more in wide passes; needs the per-layer hit counters first |
| temporary-slot pool as extra resident space during generation | 108 MB idle = 1.6 resident slots | under 0.3 ms; conflicts with the snapshot area of 3.4; not proposed |

Plain-token total: about 1-1.5 ms on short (37.5-38 tok/s), about 2 ms on long (33). Nothing lossless is left in the
hyper-connection reads (5 ms) and the head (3.1 ms): both are bandwidth bound. A second card backend would not help
for the same reason.

### 8.2 WITH LOSS (owner decision; codebench A/B, task-level agreement)

| item | basis | estimate | risk |
|---|---|---|---|
| **Dense weights on the card at lower bits** (DeltaNet, attention, shared expert: Q8_0 -> 6-bit; FFN-side mixers BF16 -> Q8_0; head Q8_0 -> 6-bit as Qwen3.6 has). Derived pack built by `katana prepare`; the 6/5/4-bit one-token kernels exist (`mv_q6k`, `mv_q5k`, `mv_q4k`) | about 15 of the 23.9 ms of card time are bandwidth-bound reads of 2277 MB; 6-bit reads 23% less and frees about 520 MB + 175 MB (mixers) + 130 MB (head) = 12 more resident slots (8 -> 20), fewer colds | 27.8 -> 22-23.5 ms: **42.5-45 tok/s (+6.5 to +9)** on all text; wide passes gain more (colds are their floor) | quality unknown; if the K-quant kernels are compute bound on this card the gain shrinks (measure the kernels in `q4gpu` first) |
| the same at 4-bit class for the dense part | reads 47% less, about 1070 MB freed (+15 slots) | 19.5-21 ms: **48-51 tok/s (+12 to +15)** | high: the dense part touches every token; expect a visible codebench loss |
| approximate acceptance (accept a draft that is within a margin of the top logit) | raises p on near-ties | +10-20% acceptance on edits, about +1-3 tok/s there | changes the sampled distribution |
| skipping low-weight cold experts, lower K | removed on 2026-12-08 after measurement | little on plain tokens (card bound) | not proposed again |
| 3-bit expert copies for +30% slots | plan of 2026-12-11, left out | under 1 ms | not proposed |

The cold-expert deferral (already on by default) is itself in this class and is not counted again.

## 9. Steps for the implementer (in order; each ends with build + tests + handoff entry + commit)

**Step 0. Three measurements that decide the rest (small code, no design risk).**
1. `katana spectime` on the card path of Qwen4 and Qwen3.6 (it calls `forward` and `forward_seq`; check it reaches
   the card paths): cost of passes of 1, 2, 3, 5, 9 today. Expected about 0.65 B + 0.35; this is the baseline of the
   "do not use the batch path" claim.
2. Counters in plain generation: per layer, how many of the cold experts of token t were also cold picks of tokens
   t-1..t-7 (gives s for K = 2, 4, 8); per-layer hit rate. And a card-only probe in `katana q4gpu`: the dense chain of
   one token with each product dispatched for K = 2, 4, 8 inputs by a quick `xK` variant of `mv_q8` and `q4mv` only
   (gives card(K)). Cold kernel probe: GB/s of the cold kernel alone against a plain read of the same blocks.
3. Offline acceptance: save the token streams of the texts of 7.3 (plain runs) and replay the drafter of 4.1/4.2 over
   them in a small command (no model): acceptance per bucket and per K, share of tokens served, and the predicted
   speedup with the measured C(K). Same replay for the learned table of 4.4.
   **Gate:** go on only if the predicted speedup is at least 1.2x on texts 1-3 with the measured numbers. Report
   the numbers either way.

**Step 1. `xK` kernels and the K-wide dense chain** (`vk/shaders/q4mv.comp`, `mv_*.comp`, `mv_common.glsl`,
`src/engine/vk_qwen4exp.c`, `src/engine/vk_dense.c`): products, mixers, `dn_step` K times, attention K times,
n-grams K times; K = 1 SPIR-V unchanged. Test: per-position results byte-identical to K plain tokens (`q4g_test`,
tiny model), experts still one position at a time.

**Step 2. Experts for K positions with the deferral** (`src/engine/vk_moe.c` `vk_moe_ffn_x`, `q4fin`, CPU cold
grouping in `src/engine/qwen4exp.c` / shared `moe_cpu_multi`), and the K-row head. Test: frozen-slot identity of 7.1
on the tiny model and on Qwen4, both deferral modes.

**Step 3. Snapshot and rollback** (table of 3.4; split state buffer for K = 2; snapshot area in the temporary-slot
pool; `spec_finish`). Test: forced deviations, block-close and ring-wrap crossings, prefix save after a turn.

**Step 4. Driver and drafter** (new `src/engine/spec.c` included by `src/katana.c`: history, trigram index, cursor,
policy, report; the policy code of the removed `lookup.c` is in the history at `f2e7474^`), wired into `generate`
and `gen_console`. Test: 7.2; measure: 7.3. Then `server.c`, `openai.c`, `context.c`, `delegate.c`, `knowledge.c`.

**Step 5. Qwen3.6**: the same K-wide generalization of its one-token card path on the shared pieces; tests and
measurement as above.

**Step 6. Grammar-forced drafts (4.3)**, then the lossless items of 8.1 in the order of the table (the cold kernel
only if the probe of step 0 shows room), then 4.4 if the replay of step 0 supports it.

Lossy items of 8.2 are not in this sequence; they wait for the owner.

## 10. Risks and open points

- card(K) is derived from two measured end points (one token at bandwidth, 256 tokens at compute) and nothing in
  between. If the card is already near its compute limit at one token, K = 2 does not ride for free and the edit and
  prose rows fall to the pessimistic column.
- The share of cold experts between neighbouring positions (s) was never counted.
- Steps 1-2 rewrite the hottest path of the engine. The K = 1 pipelines must stay byte-for-byte the same and the
  short/long generation medians must not drop (alternated rounds against the previous binary at each step).
- The acceptance figures are from Qwen3.6 on three small tasks on a loaded machine in November; the agent's real
  output with Qwen4 was not sampled.
- The grammar query of 4.3 and the exact size of the Qwen4 DeltaNet state were not read in the code for this design.
- The pending mismatch of the tool-result turn format on Qwen4 is unrelated and untouched.

## 11. Step 0 results (measured 2026-12-13)

Machine: RTX 3050 4 GB, mains power, every timing started with load below 1 (`tools/heavy.sh`). Code added for the
probes: `KATANA_SPEC_PROBE=1` counters in `vk_moe_ffn_x` (one-token path, both models), `katana coldprobe <model>`
(`src/engine/spectime.c`), an `xK` section at the end of `katana q4gpu` (`mv_q8_x{2,4,8}`, `q4mv_x{2,4,8}`; the K = 1
SPIR-V of every `mv_*` and `q4mv` is byte-identical to before; the wide BF16 `mv_*` products have no `xK` variant and
are dispatched K times, so card(K) is slightly pessimistic), and the offline replay `tools/specreplay/replay.py`.
Texts: the 7 of 7.3 (1 copy of `src/agent/devtools.c` + one function, 2 Edit tool call over `src/agent/jobs.c`,
3 rewrite of three functions of `src/app/update.c`, 4 new code, 5 prose EN, 6 prose PT, 7 question over 3390 tokens of
`docs/knowledge.md` with quotes); plain runs, temperature 0, drafts off.

### 11.1 Batch path (`katana spectime`, item 1): much worse than the assumed 0.65 B + 0.35

| model | B=1 | B=2 | B=3 | B=5 | B=9 |
|---|---|---|---|---|---|
| Qwen4 (median of 9, two sessions) | 34.8-35.3 ms | 5.7-6.4x | 7.5-7.9x | 10.3-11.2x | 13.5-15.2x |
| Qwen3.6 (second session; the first was noisy, B=1 median 179 ms) | 43.5 ms | 3.60x | 4.45x | 5.65x | 7.72x |

A 2-position pass through `q4_forward`'s batch costs 6 plain tokens on Qwen4. Verifying through the batch path is
ruled out at any acceptance (replay: 1.00x on every text, the policy never drafts).

### 11.2 Card cost of K positions (`katana q4gpu`, `xK` probe, Qwen4)

Dense chain without attention, experts or CPU routing; products with weights read once for K inputs, per-position
parts (mixers, DeltaNet step, writes) dispatched K times; head separate.

| K | products | per-position parts | head | sum | ratio |
|---|---|---|---|---|---|
| 1 | 12.90 ms | 1.51 | 3.10 | 17.51 | 1.00 |
| 2 | 16.34 | 2.92 | 3.13 | 22.39 | 1.28 |
| 4 | 25.12 | 5.76 | 4.55 | 35.43 | 2.02 |
| 8 | 50.32 | 11.38 | 8.71 | 70.41 | 4.02 |

The products are not bandwidth-free from K = 2 on: +3.4 ms at K = 2 and almost linear from K = 4 (the Q8_0 kernels
become compute bound on this card much earlier than the 575 G/s estimate of 3.3). Adding attention per position
(3.3 ms) and hot experts ((K - 1) x 2.5 x (1 - s)): card(2) about 34 ms, card(4) about 58, card(8) about 111
(design estimate was 28-32 / 36-45 / 52-70).

### 11.3 Cold experts shared by neighbouring tokens (item 2)

s = share of cold picks that an aligned window of K tokens opens only once (1 - distinct / picks), all layers:

| text | Qwen4 s(2) / s(4) / s(8) | Qwen4 slot hit rate | Qwen3.6 s(2) / s(4) / s(8) | Qwen3.6 hit rate |
|---|---|---|---|---|
| 1 copy | 10.6 / 22.4 / 35.2% | 32.5% | 8.0 / 16.9 / 27.6% | 32.6% |
| 2 edit | 9.1 / 19.2 / 31.6% | 25.4% | 8.6 / 18.8 / 31.0% | 33.7% |
| 3 rewrite | 13.2 / 25.2 / 37.5% | 30.6% | 10.2 / 19.8 / 30.0% | 39.9% |
| 4 new code | 13.9 / 27.2 / 40.4% | 34.2% | 10.2 / 20.9 / 33.3% | 40.8% |
| 5 prose EN | 15.8 / 28.7 / 40.9% | 36.2% | 12.1 / 22.5 / 34.2% | 45.5% |
| 6 prose PT | 16.8 / 30.2 / 42.2% | 48.9% | 13.8 / 24.1 / 34.0% | 56.2% |
| 7 long context | 12.4 / 24.2 / 36.6% | 25.0% | 10.0 / 20.0 / 30.7% | 30.3% |

Per-layer hit rate on Qwen4 copy ranges from 23% to 51%. Inside the design range (10-25%) for K = 2-4.

### 11.4 CPU cold kernel (`katana coldprobe`)

Q4_K experts (Qwen3.6: Q5_K down), 8 threads of the pool, page-cache resident, alternating order:

| experts per call | Qwen4 kernel | plain read | kernel / read | Qwen3.6 kernel | plain read | kernel / read |
|---|---|---|---|---|---|---|
| 1 | 67.9 us, 26.1 GB/s | 38.4 GB/s | 1.48x | 74.5 us, 25.7 GB/s | 35.0 GB/s | 1.37x |
| 4 | 61.7 us, 28.7 GB/s | 35.5 GB/s | 1.24x | 86.3 us, 22.1 GB/s | 39.1 GB/s | 1.76x |
| 8 | 92.2 us, 19.2 GB/s | 33.9 GB/s | 1.77x | 72.3 us, 26.4 GB/s | 38.6 GB/s | 1.46x |
| 16 | 97.0 us, 18.2 GB/s | 34.6 GB/s | 1.89x | 82.6 us, 23.1 GB/s | 37.6 GB/s | 1.62x |

The kernel runs 25-90% slower than reading the same bytes, so the 8.1 item has room (the plain read is the floor,
about 50 us per expert). On Qwen4 the cost per expert grows with experts per call (62 -> 97 us from 4 to 16), which
hurts exactly the wide passes: a K-pass has about 5.4 x K x (1 - s) cold experts per layer.

### 11.5 Cost of a K-wide pass used for the gate

pass(K) = max(card(K), colds(K)) + 4 ms, colds(K) = 217 x K x (1 - s(K)) x cost per expert at that call size (copy
s, 11.4 kernel): colds 36 / 65 / 109 ms for K = 2 / 4 / 8. Both sides grow about the same, so
**C(2) = 1.38, C(3) = 1.94, C(4) = 2.21, C(6) = 3.3, C(8) = 4.15** (design central: 1.2 / - / 1.8 / - / 3.4; the
measured numbers are at or beyond the pessimistic column). Not measured: a real `xK` attention, hot experts and
routing for K positions; Qwen3.6 replay uses the same C(K) (its card part is smaller, its colds larger).

### 11.6 Offline acceptance (item 3, `tools/specreplay/replay.py`)

Acceptance of the first draft token (K = 2 fixed), by text, Qwen4: copy 98%, edit 98%, rewrite 43%, new code 53%,
prose EN 0/4 drafts, prose PT 0/1, long context 75%. On copy and edit almost every draft comes from the 16+ bucket at
99-100%; on rewrite the matches are short (buckets 3 and 4-7 at 40-45%) because the model renames and reorders.

Predicted speedup with the 4.2 policy and the measured C(K) (miss cost 0.1):

| text | Qwen4 | tokens served by drafts | Qwen3.6 | tokens served by drafts |
|---|---|---|---|---|
| 1 copy | **1.77x** | 80% | 1.78x | 80% |
| 2 edit | **1.76x** | 80% | 1.39x | 55% |
| 3 rewrite | **1.00x** | 2% | 1.01x | 4% |
| 4 new code | 1.01x | 5% | 1.03x | 7% |
| 5 / 6 prose | 1.00x / 1.00x | 0% | 1.00x / 1.00x | 0% |
| 7 long context | 1.17x | 31% | 1.37x | 51% |

With the design's central C(K) instead (1.2 / 1.5 / 1.8 / 2.6 / 3.4) Qwen4 would read 2.13 / 2.17 / 1.02x on texts 1-3;
the rewrite stays at 1.0x with any of the costs. Learned table of 4.4 (3-token context, leave-one-out over the other 6
texts): no change on any text (at most +2 drafted tokens); with this little data it says nothing either way.

### 11.7 Gate verdict: not passed as written

The gate asks for at least 1.2x on texts 1, 2 and 3. Measured prediction: **copy 1.77x and edit 1.76x pass with
margin, rewrite 1.00x fails** (short matches at about 43% acceptance do not pay a C(2) of 1.38; even K = 2 forced on
every match gives 1.00x). The batch-path route fails on all texts. Expected gain in tok/s for Qwen4 short (36.0):
copy and agent edit turns about 60-64 tok/s, rewrite, new code and prose unchanged, long-context quoting about +17%.
Whether to build step 1 for copy/edit only is the owner's call; the numbers say the K-wide pass is worth it only where
the output repeats the context verbatim, and that the cold kernel (11.4) and the `xK` products (11.2, compute bound)
are the two costs that decide C(K).

### 11.8 After the first implementation (2026-12-27)

The pass was built (handoff, 2026-12-13) and gave no gain: measured cost 1.4-1.5 plain tokens at K = 2 and 2.2-2.3 at
K = 4. First cost removed, not measured yet: the cold experts of the K positions now go in one grouped CPU call per
layer (each distinct cold expert read once, the share of 11.3), instead of one call per position. Remaining costs, in
the order of 11.2 and 3.4: compute-bound `xK` products, hot experts dispatched per position, the DeltaNet snapshot copy
on every pass. Off by default until a gain is measured.
