# Qwen4 generation: hot experts submitted before the routing result

Branch `speed/presubmit-hot`, on top of `12a5ede`. Status (2026-12-20): **implemented and compiled, nothing run, nothing
measured, off by default** (`KATANA_PREHOT=1` or `2` turns it on, see section 2). The owner asked for no model runs for now; section 6 is the measurement plan. Every number below that is
not marked "measured" is an estimate.

## 1. The idle time this goes after

Measured earlier (`KATANA_Q4_PROF=3`, short prompt, handoff entry of 2026-12-13): of 27.8 ms per generated token the
card is idle 2.8 ms; 0.8 ms of that is before the hot experts, about 20 us per layer (per-layer figures here are the
per-token ones divided by the 40 layers). Per layer, today:

```
buffer A (submitted before the read):  write iA + read F, router, copy to CPU, SetEvent, shared expert
CPU:  sees the event -> [attention keys] -> route -> record buffer B -> vkQueueSubmit
buffer B:                              zero(y), slot table upload, hot gate/up, hot down, hot sum
held buffer (same submit as B):        write iF, read A, mixer of layer l+1
```

The shared expert takes about 32 us of card time after the event (1.3 ms per token). The card then waits until buffer B arrives, and B can
only be recorded after the CPU has the router logits.

## 2. Design

The two hot dispatches move to the end of buffer A, behind a **gate** the host opens:

```
buffer A:  ..., copy to CPU, SetEvent, shared expert, [loader uploads], GATE, table copy, hot gate/up*, hot down*
CPU:  sees the event -> [attention keys] -> route -> table + counts into host memory -> open the gate
buffer B': zero(y), hot sum        held buffer: as before
```

- `*` indirect dispatch (`vkCmdDispatchIndirect`): the number of hot experts is not known when A is recorded, so the
  group count (`band * nh, 1, 1`) is read on the card at execution time. `nh = 0` runs nothing.
- The slot table (`vkm.meta`, the same words as before) is copied on the card from a fixed host-visible buffer
  (`vk_pre.h`) after the gate, instead of through the upload area in buffer B.
- The sum stays in the buffer recorded after routing: its table offset and count are push constants. The card has the
  whole duration of the hot experts (about 62 us per layer, 2.5 ms per token) to receive it, so it should not go idle there.
- Loader installs (`loader_install`) move from the start of `vk_moe_ffn_x` to `vk_moe_pre` (before the gate): a slot
  must be written before the hot dispatch that reads it. See 4.3.
- Only with the loader thread. Without it the routing loads slots synchronously (`expert_load`), which would have to
  be queued before dispatches that are already submitted; in that case nothing is armed and the path is today's.

Code: `vk/kvk.h` (`kvk_gate_rec/args/open/passed/limit`, `kvk_dispatch_ind`, `KVK_USAGE_IND`),
`vk/shaders/gate_spin.comp`, `src/engine/shards.c` (`vk_gmv_multi_ind`, `vk_gmv_band`), `src/engine/vk_moe.c`
(`vk_moe_pre`, the `pre` branch of `vk_moe_ffn_x`), `src/engine/vk_qwen4exp.c` (the call in `q4g_token`, counters,
card mark `QG_GATE`), option bit `QO_PREHOT = 8192` (lets `q4bench` alternate it in one process),
probe `tools/vkgate/gate.c`, tiny-model case in `tools/tinymodel/qwen4exp_test.sh`.

### The gate: two candidates, to be chosen by measurement

Both are implemented behind the same API. The feature is **off unless `KATANA_PREHOT` is 1 or 2** (the gate kind) and
bit `QO_PREHOT` is set (it is, in the default mask): nothing was measured, so it does not run by default. The variable
exists only until the gates are measured; then the loser and the variable are removed and the winner, if it gains and
keeps the output, becomes the default (project rule: no switches back to old behaviour).

1. **Vulkan event** (default for now): `vkCmdWaitEvents(srcStage = HOST)` in the buffer, `vkSetEvent` from the host,
   `vkCmdResetEvent` right after the wait. One event is enough: the host only opens the next gate after it has seen the
   read event of the buffer that holds it, which is queued after the previous wait and reset. Then a host-write
   barrier and a copy of the 6 count words into the indirect buffer.
   Unknown on the NVIDIA driver, none of it measured: whether the wait really blocks (some drivers treat
   `vkCmdWaitEvents` as a no-op because GPU-set events are always satisfied by queue order; with a host-set event that
   would silently break the order), how long the card takes to resume after `vkSetEvent` (if the channel is
   descheduled it could be a scheduler timeslice, far worse than today's 20 us), and what happens when the host holds
   the gate for seconds (stopped process).
2. **Shader spin on host memory**: a one-thread compute dispatch reads a word of a host-visible buffer in a loop until
   it equals the gate sequence number, up to a limit of iterations. If it sees the number it copies the 6 count words
   from host memory to the indirect buffer; if it gives up it writes zeros (the two hot dispatches then run nothing)
   and in both cases it stores `2*seq + seen` for the host. The host, after opening, waits for that word; when the
   shader gave up, `vk_moe_ffn_x` records the slot table and the hot dispatches the way it always did
   (`vk_pre.redo`), so a late host costs time and never correctness.
   **Cost of that wait:** `kvk_gate_passed` spins the generation thread until the card reaches the gate shader, that
   is, until the shared expert (about 32 us after the read event) is done. The routing takes less than that, so in
   every layer the CPU stands still for the difference before it can record the sum and start the cold experts. Today
   the CPU spends about that long recording and submitting buffer B, so the overlap with the cold experts is not
   expected to shrink much, but it can: if the card is late for any reason (busy with the previous layer, another
   program on the card), the cold experts start late by the same amount, while the event gate never waits. This is a
   criterion in the choice between the gates, measured in step 6 (`cold experts`, `route`, `hot+shared record` phases
   and the idle before the cold upload).
   Unknown, not measured: whether the driver keeps the load inside the loop (the block is `volatile`), whether the card
   sees a host write while the shader runs, cost per iteration (sets the limit; default `1 << 24`), and the effect on
   the desktop of a card spinning for the whole limit.

A third option, splitting the submit with a timeline semaphore signalled by the host, was not implemented: the driver
holds such a submission on its own thread, so the wake-up is a thread hand-off plus the real submit, with no reason to
beat the `vkQueueSubmit` the engine does today.

## 3. Expected gain, and where it cannot come from

- Upper bound 0.8 ms/token on the short prompt (the measured idle), reached only in layers where the card is the
  critical path. Where the CPU cold experts are the critical path (1.9 ms/token of idle before the cold upload on the
  short prompt), starting the hot experts earlier only moves idle time from before the hot experts to before the cold
  upload. So the realistic range is below the 0.5-0.8 ms of the plan; the share of card-bound layers on S is printed by
  `q4bench` ("layer read: card busy at end of colds") and was not recorded in the handoff.
- With the spin gate the host waits for the card to pass the gate before it submits buffer B' (it needs the verdict
  before the sum). In a CPU-bound layer that is roughly what recording and submitting B costs today: no gain there, by
  design. The event gate has no such wait.
- On attention layers the CPU computes the index keys (`q4_att_keys`) between the read and the routing; the card waits
  at the gate for that as it waits for buffer B today. Routing before the keys would remove it; not done here.
- If the gate latency (candidate 1) or the verdict round trip (candidate 2) is above about 20 us, there is no gain and
  the change should be dropped. The probe answers this in a minute, before any model run.

## 4. Why the output is the same

### 4.1 Same float operations, same order
- The hot dispatches use the same pipelines, bindings and push constants as `vk_gmv_multi` (`mtp` = band, table at
  word 0 of `vkm.meta`); only the group count comes from a buffer. The slot table words are the same; the copy brings
  the whole table area and the words past the table are not read.
- Queue order of everything that reads or writes floats: table, hot gate/up, hot down, hot sum, held mixer, cold
  upload, `q4fin`: unchanged. `q4fin` of the same buffer A reads the previous layer's deferred table from `vkm.meta`
  before the gate and the copy, as it did before buffer B's upload.
- One command changes place: `zero(y)` (the write of zeros into the sum output) was the first command of buffer B and
  is now recorded after the hot dispatches, still before the sum. The hot dispatches read `q4g.xn` and the slots and
  write `vkm.hb` and `vkm.bt`; none touches `y`.
- The gate shader does integer loads and stores only.

### 4.2 When the gate is not used
Without the loader thread, with `QO_PREHOT` off, on the K-position pass (`vk_q4spec.c`) and on Qwen3.6
(`vk_forward_moe`), `vk_pre.armed` is 0 and `vk_moe_ffn_x` runs the old lines unchanged.

### 4.3 The one behaviour that moves: loader installs
`loader_install` now runs when buffer A is recorded (before the layer read wait) instead of right after the read. A
load that finishes during that wait (some hundreds of microseconds) is installed one `vk_moe_ffn_x` call later. The
loader thread is asynchronous already, so this is the same kind of timing variation that exists between two runs of
the same binary; but if an install lands on a different token, a hot expert becomes cold (or the reverse) for that
token and the low bits of the output change. The identity checks of section 6 see this if it happens within the
measured tokens; it is not a float-order change of this work.

### 4.4 Deadlock rule
Nothing queued behind a closed gate finishes. Between the submit of buffer A and the opening, the code must not wait
for the queue: no `kvk_wait`, no blocking read, no upload that could find the upload area full (which waits). Checked
by reading: the held mixer buffer has no uploads (`kvk_hold` refuses them), `q4_att_keys` and the routing are CPU
only, the ring has 8 command buffers and at most 2 are opened in that window, and `zero(y)` (an upload) is recorded
only after the gate is open. Not checked by running.

## 5. Risks

1. Driver semantics of both gates (section 2): unknown until the probe runs.
2. A process stopped (SIGSTOP, debugger, long page-in) with a gate closed. Spin gate: the shader gives up after the
   limit and the layer is redone the old way. Event gate: implementation-defined; the probe holds the gate 0.2, 1 and
   3 s to see. During that time the card is held by this process.
3. Process killed with a gate closed: the driver has to tear the queue down with a waiting buffer. Not tested.
4. `kvk_gate_passed` (spin gate) checks the fences of the buffers in flight every 4096 polls and gives up with an
   error after 60 s (`die` in `vk_moe_ffn_x`). An error between arming and opening (`q4g_token`) opens the gate with
   zero counts (`vk_moe_pre_abort`) so the queue can drain before the error is reported.
5. The tiny-model cases added to `qwen4exp_test.sh` (one per gate) were written without running them. They check that
   the gate path runs to the end with finite numbers and skip, with the reason, when the engine reports the feature
   off (no loader thread). They do not judge logits: between two passes of one process the expert heat changes, which
   already changes the low bits.

## 6. Measurement plan (waiting for the owner's release)

Scratch in `/mnt/dados/work-katana/presubmit/` (new binary `katana.new`, probe `vkgate`); base binary from a clean
checkout of `12a5ede`. Real-model runs only through `tools/heavy.sh`, private `HOME`, private copies of the model links
and heat, heat restored before every run, `nvidia-smi` memory.used < 300 MiB before each run.

| step | what | machine time |
|---|---|---|
| - | all model steps below with `KATANA_PREHOT=<gate>` on the new binary; the base binary ignores it | - |
| 0 | `vkgate`: both gates. Blocks? latency open -> work done against record + submit; hold 0.2/1/3 s; spin cost per iteration. Holds the card up to ~10 s in total; the screen may stutter | 1 min |
| 1 | pick the gate (or stop here with the numbers if neither is under ~20 us); set the spin limit | - |
| 2 | `tools/tinymodel/qwen4exp_test.sh` (also a run with the variable unset: the default path must be the base one) | 5-10 min |
| 3 | identity against the base binary: `rawlogits 1024` (checksum, top-8), `katana run` 64 greedy tokens on S, S with `KATANA_MOE_DEFER=0`, L (3330 tokens); `q4bdiff` exact 512 | 25-30 min |
| 4 | speed in one process: `q4bench` S 100 tokens, masks `8191` against `16383`, 5 pairs; L, 3 pairs. Same process, alternated passes: the form least sensitive to the machine noise | 25 min |
| 5 | speed against the base binary: S 5 alternated rounds, L 3; medians and ranges | 45 min |
| 6 | one `KATANA_Q4_PROF=3` run of each binary (and of each gate still in the race) on S: idle before the hot experts, time at the gate (`gate (card waits for the CPU)`), share of card-bound layers, CPU phases around the gate (spin gate: the wait for the card) | 10-15 min |

About 2 h of machine time plus the waits `heavy.sh` imposes (desktop closed, CPU temperature). Decision rule: keep the
change only if step 4 and step 5 agree on a gain above the spread of the rounds; otherwise report the numbers and
leave the branch unmerged. If both gates work, steps 4 and 6 are run for both (about 30 min more) and the choice weighs
the gain, the CPU wait of the spin gate and what the probe showed for a gate held for seconds.
