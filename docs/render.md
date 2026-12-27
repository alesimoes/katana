# katana render (planned): a fast preview of an architectural scene

Status (2026-11-24): **stages 1 to 7 are written and checked against the float32 reference; stages 8 to 10 are open.** Everything runs on the
CPU in float32 (`katana render generate`, `katana render convert`, `katana render selftest`); the FLUX.2 klein path also has a CUDA backend (see "CUDA path" at the end); Stable Diffusion 1.5 (UNet, ControlNet, VAE) runs on CUDA or Vulkan too (see "Stable Diffusion on the GPU" at the end). Decision of the
owner: put an image-generation pipeline inside katana.

| Stage | What | Check against the reference (max error / max value) |
|---|---|---|
| 1 | weights downloaded, reference tensors from diffusers (`/mnt/dados/render-ref/`, outside the repository) | 28 tensors, no NaN |
| 2 | `katana render convert`: UNet, CLIP, VAE, tokenizer to `sd15-realistic-vision.gguf`; ControlNet to `sd15-controlnet-canny.gguf` | 1470 tensors identical value by value; 686 UNet names and shapes identical to diffusers; 48894 merges and 49408 tokens identical |
| 3 | convolution (im2col in blocks), GroupNorm, SiLU, nearest upsampling (`sdops.c`) | 7e-7 or better in five layer tests |
| 4 | CLIP tokenizer and text encoder (`sdclip.c`) | 13 of 13 prompts identical to CLIPTokenizer; encoder 2e-7 |
| 5 | UNet and ControlNet (`sdunet.c`) | 12 residuals + mid, UNet step, UNet with residuals: 4.3e-6 or better |
| 6 | VAE decoder and encoder (`sdvae.c`) | 1.4e-6 and 5.4e-6 |
| 7 | Euler sampler, PNG writer, Canny, `generate` (`sdgen.c`) | sampler 7e-7 against EulerDiscreteScheduler; text to image works end to end (a 512x512 living room, 354 s) |
| 8 | preview from a SketchUp PNG with the Canny ControlNet (`--control`, `--init`) | works: a SketchUp reception render became a photographic preview in 317 s (576x320). Geometry kept (arch, desk, console, armchair, ceiling light); colours and materials drift (a burgundy wall came out slate blue at strength 0.75) and text on walls is garbled, which Stable Diffusion 1.5 cannot write. Judged by eye on one scene; whether the preview predicts the outside service is still unknown |
| 9 | Vulkan kernels (FLUX.2 klein path, `src/render/fxvk.c`, `fxvaegpu.c`, `vk/shaders/fx_*.comp`) | done for FLUX.2 klein, on by default when a Vulkan GPU with fp16 cooperative matrices exists; `KATANA_CPU=1` (or `KATANA_FLUX_GPU=0`) forces the CPU path. Measured on the RTX 3050 Laptop (4 GB): one transformer step (720 image + 512 text tokens) 14.4 s CPU -> 2.65 s GPU; (720 + 77) 8.3 s -> 1.8 s; VAE decode 576x320 about 10 s CPU -> 1.6 s GPU; 2-step 576x320 image 18 s end to end (text encoder still CPU). All of `flux-dit selftest`, `flux-vae selftest`, `flux-gen selftest` pass on the GPU (see "Vulkan path" below). Stable Diffusion 1.5 is on the GPU too (CUDA and Vulkan, see the last section) |
| 10 | agent tool and the package for the outside service | not started |

Speed (one measurement, with the training job running on the same machine): one UNet step about 9 s, one ControlNet step about 4 s, VAE
decode 512x512 about 12 s; a 512x512 image in 20 steps with guidance takes about 6 minutes on the CPU.

## Goal

The owner models a project in SketchUp and wants a quick, private, local **preview** of the realistic image. The final client image comes
from an outside service (Nano Banana); katana is the simulation. So the preview must keep the geometry of the model and give a fair idea
of composition, light and materials. It does not have to match the final image. Whether the preview predicts the final image is **not
known**: it is the first thing to check with real scenes (five scenes, preview against the service's result).

## Chosen pipeline (Stable Diffusion 1.5 family)

- Checkpoint: Realistic Vision V6.0 B1 (a Stable Diffusion 1.5 fine-tune; licence on its official page: creativeml-openrail-m; read the full
  text before client use).
- Other checkpoints of the same family can be offered next to it (`--sd-model`, see "Stable checkpoints" below); Realistic Vision stays the default
  until the owner decides.
- Control: ControlNet v1.1 for SD 1.5. First `canny` (the edge filter is classical code, no extra model); `depth` and `mlsd` need a
  preprocessing model or a depth pass exported from SketchUp, so they come later.
- Why this one: it is the only candidate that can run on the development laptop (RTX 3050 4 GB, 64 GB RAM). Larger and newer
  models (FLUX.2 klein 4B, Qwen-Image-Edit 20B) stay as a later quality step.

## What katana already has

`src/vision/`: PNG, JPEG and BMP decoders (`png.c`, `jpeg.c`), resize (`resize.c`), CPU transformer pieces (`tensor.c`: packed matrix
product, layer norm, softmax, GELU, attention). GGUF reading, tokenizers (BPE), `katana convert` (safetensors to GGUF), the Vulkan layer.

## What is missing

2D convolution, group normalisation, SiLU, nearest-neighbour upsampling, a CLIP tokenizer variant (lower-case, end-of-word marker), the
UNet, the VAE (encoder and decoder), the ControlNet branch, the sampler, a PNG encoder, the Canny edge filter, a converter for the SD 1.5
checkpoint layout, and later Vulkan kernels for convolution and attention.

## Stages (each one is checked against a float32 reference before the next)

1. Weights and reference: download the checkpoint and the ControlNet; build a numeric reference outside the repository (as was done for
   `katana embed`), saving intermediate tensors.
2. `katana convert` for the SD 1.5 layout: UNet, VAE and CLIP in one GGUF, ControlNet in another. Keep fp16 for convolution weights.
3. CPU ops: conv2d (im2col plus the existing packed product), group norm, SiLU, upsample. Each compared with the reference.
4. CLIP text encoder (12 layers, 77 tokens): embeddings against the reference.
5. UNet forward, one step: output against the reference.
6. VAE decoder (then encoder, for image-to-image): image against the reference.
7. Sampler (Euler or DDIM) with classifier-free guidance, PNG encoder: first text-to-image picture.
8. ControlNet branch and Canny: preview from a SketchUp PNG.
9. Vulkan kernels for convolution and attention, so one image fits the laptop GPU in a reasonable time (done for FLUX.2 klein, see "Vulkan path").
10. Integration: `katana render` command and an agent tool; the agent writes the prompt from the scene's materials and lighting and also
    writes a package (clay image, edges, prompt) for the outside service.

## Rules and limits

- The engine is C, and everything it uses is C. Python is used only for the reference outside the repository.
- Correctness is checked against the reference (cosine or maximum error per tensor), not by looking at pictures alone.
- The development GPU is shared with the training job; stages 1 to 8 run on the CPU, so they do not disturb it.
- Open questions: speed on the laptop GPU (not measured), quality against the final service (not measured), licence reading for client
  work, and what SketchUp can export (clay view, edges, a depth pass) to feed the control image.

## Engines FLUX and Krea in C (planned 2026-11-24)

The desktop has three engine selectors (stable, flux, krea); exit code 3 means "not available here" (for krea: the converted files are missing, or an option it does not have yet) and the desktop shows it as a notice. Same discipline as Stable: every stage is compared with float32 reference tensors from the diffusers pipeline (`/mnt/dados/render-ref/`) before the next one starts.

FLUX.2 klein 4B (distilled, 4 steps, guidance 1.0, Apache-2.0):

| Stage | What | Status |
|---|---|---|
| F1 | GGUF reader for the Q4_K_M transformer, tensor names, converter for the VAE and the rest | done 2026-11-24 (`flux-convert-text`, `flux-vae convert`; the transformer GGUF is read as is) |
| F2 | text: Qwen3-4B hidden states of layers 9/18/27 concatenated (7680) | done, verified against float32 (`flux-text --selftest`, error 4e-7 to 8e-6) |
| F3 | transformer: 5 double + 20 single blocks, RoPE on 4 axes | done, verified (`flux-dit selftest`, final error 1.8e-5); weights cached as F32 panels (~15 GB per process), blocked attention (`KATANA_FLUX_WEIGHTS=none` / `KATANA_FLUX_ATT=simple` go back to the plain path) |
| F4 | VAE (32 latent channels, 2x2 patchify, batch-norm statistics) | done, verified (`flux-vae selftest`, 8e-7 to 2.5e-6) |
| F5 | flow-match Euler sampler, reference images as extra tokens, `--engine flux` | done, verified end to end against the pipeline (`flux-gen selftest`: 1.8e-4 on the final image, 0 of 255 mean pixel difference); `--init` and `--init2` are the references, the request goes in as prose (`sds_nl_prose`, no negative prompt: the model is distilled); two references written, not yet exercised |

Krea 2 Turbo (12.8B DiT, Qwen3-VL text encoder, Q4_K_S 6.84 GB, community licence): text to image is written end to end for the CPU and every stage is checked on tiny random models only; no picture was generated with the real weights. See "Krea 2 Turbo" below.

## LoRA training of the FLUX.2 klein DiT, in C on the CPU (2026-11-24, branch feat-lora)

Owner decision: training happens inside katana. The quantized base (Q4_K/Q5_K/BF16 GGUF) stays frozen; only low-rank adapters train, in float32, with the same conventions as the `.kspec` adapters of `docs/specialization.md` (A random in +-1/sqrt(in), B zero so a new adapter equals the base, scale s = alpha/rank, AdamW with bias correction and global-norm clipping, optimizer state in a `.kopt` next to the file). Code: `src/render/fxlora.c` (modules, `.fxlora`), `fxback.c` (gradients of each piece), `fxblocks.c` (stored forward and backward of each block, the whole training step), `fxgrad.c` (gradient tests), `fxtrain.c` (the `katana flux-train` command).

**What is trained.** Rank-r adapters (default 16, alpha 16) on 80 matrices: in each of the 5 double blocks `{img,txt}_attn.qkv`, `{img,txt}_attn.proj`, `{img,txt}_mlp.0`, `{img,txt}_mlp.2` (8 each), in each of the 20 single blocks `linear1` and `linear2`. 23.1 M trainable weights at rank 16 (88 MB `.fxlora`). Modulation, time embedding, input/output projections and norms are frozen (the modulation vectors depend only on the timestep, a constant, so no gradient flows to them; the adaLN backward still computes d/shift and d/scale and is tested).

**Backward pass.** Per block, in float32: modulated LayerNorm, per-head RMSNorm (QK-norm), RoPE on 4 axes (inverse rotation), SwiGLU, gated residuals, and non-causal attention without ever storing the n x n matrix: the backward recomputes the scores in blocks of 48 queries/keys in two parallel passes (queries give dQ, keys give dK and dV, sharing the row log-sum-exp), so memory is linear in the token count. A frozen quantized linear returns only dX = dY W (the weight is dequantized row by row straight into transposed panels for each call, no second cached copy); a linear with an adapter also returns gA and gB. Gradient checkpointing per block: the forward keeps only the input of each of the 25 blocks, the backward redoes each block's forward with its intermediates, runs its backward and frees them.

**Dataset and loop.** `katana flux-train --pairs <dir> --out file.fxlora [--rank 16] [--alpha 16] [--steps 100] [--lr 1e-4] [--accum 1] [--size WxH | --long 512] [--txt-len 512] [--t-mode shifted|steps] [--wd 0] [--clip 1] [--warmup 0] [--save-every 20] [--eval-every 0] [--seed 1] [--resume] [--rebuild-cache]`. A pair is `<name>_cond.png` (the SketchUp view), `<name>_target.png` (the approved render), `<name>.txt` (caption) and optionally `<name>_lines.png` (line drawing, a second reference). The caption goes through `fxt_embed` and the images through `fxv_encode` once; the result is cached in `<out>.cache/` (invalidated by size, text length, reference count and caption hash; `--rebuild-cache` forces it). Loss: flow matching, x_t = (1-s) x0 + s e, target v = e - x0 (the same convention as the sampler of `fxgen.c`), mean squared error on the target tokens only; the condition image enters as reference tokens with time ids 10 and 20 exactly as at inference. s is `shifted` (default: u uniform in (0,1), s = e^mu / (e^mu + 1/u - 1) with the dynamic `fxg_mu` of the 4-step schedule) or `steps` (one of the 4 inference sigmas at random, which matches the distilled model's actual operating points; which of the two trains better is not measured). `--accum N` averages N samples per optimizer step. Checkpoints (`.fxlora` + `.kopt`, written atomically) every `--save-every` steps and at the end; `--resume` continues from them. A loss CSV is written next to the output. Text length defaults to 512 as at inference; a shorter `--txt-len` is only for tests.

**Using it.** `katana render generate --engine flux ... --lora file.fxlora [--lora-scale 1.0]`. The adapter is a separate low-rank path added to the output of each covered linear, Y += scale * s * (X A^T) B^T; the quantized weights are never touched or requantized, and without `--lora` the cost is one integer test per linear. The file carries the size and an FNV hash of the whole base GGUF and is refused for another base.

**What was checked (all on this machine, CPU, nothing on client images):**

| Check | Result |
|---|---|
| Finite differences (central, direction random, `katana render flux-train selftest-grad`), real Q4_K/Q5_K/BF16 weights, 6 image + 5 text tokens | attention dQ/dK/dV 2e-5 / 9e-6 / 1e-4; RMSNorm 7e-5; RoPE 4e-8; adaLN d/X, d/shift, d/scale 4e-5 / 2e-6 / 2e-6; SwiGLU 3e-4; double block (inputs and all 8 adapters, A and B) 1e-4 to 2.6e-3; single block 1e-4 to 2e-4; the whole 25-block model with checkpointing 4e-4 to 7.5e-3 (relative error of the directional derivative; the floor is float32 round-off in the finite difference, not the analytic gradient) |
| Gradients against PyTorch autograd in float32 (`tools/ref_lora_grad.py`: the same GGUF dequantized, diffusers `Flux2Transformer2DModel`, adapters hooked on the linears) | loss 1.59846532 (C) vs 1.59846568 (torch), 2e-7; prediction 1.4e-5 absolute; all 160 adapter tensors (A and B of 80 matrices) worst 4.3e-5, median 1.6e-5 of the largest gradient value; global norm ratio 1.000004 |
| Stored forward equals `fxd_double`, `fxd_single`, `fxd_forward` (with the adapter) | max difference 0 |
| Adapter path equals an explicit merged weight W + s B A (`double_blocks.0.img_attn.qkv`, 7 rows, W dequantized) | max error 5.8e-6 on outputs up to 8.5 (the adapter changed outputs by 0.64) |
| `.fxlora` save and load | identical, base hash checked, scale applied at load |
| Overfit on one synthetic pair (`katana render flux-train selftest-overfit 40`: 128x128, caption of 26 tokens, lr 1e-3, 3 warmup steps) | evaluation loss (fixed noise, sigmas 0.55 and 0.85) 0.2238 at step 0, 0.1523 (5), 0.1076 (10), 0.0676 (15), 0.0545 (20), 0.0389 (25), 0.0344 (30), 0.0252 (35), 0.0220 (40); the training loss is noisy because the sigma changes every step |
| That adapter in `render generate --engine flux --init cond.png --size 128x128 --steps 4 --seed 3` | mean absolute pixel difference to the training target 55.0/255 without the adapter, 8.3/255 with it (text length 512 at inference against 32 in training) |

**Cost, measured.** One optimizer step at 512x512 with one reference and a 512-position caption (1024 target + 1024 reference + 512 text = 2560 tokens, rank 16, micro-batch 1, 16 cores shared with other jobs): 140 s and 131 s (2 steps), peak RSS 24.4 GB (about 15 GB of that is the float32 weight panels; checkpoints, block intermediates and the activations of one block make up the rest). One step at 128x128 with a 32-position caption (160 tokens): about 10 to 12 s, dominated by dequantizing and repacking the weights for the backward, not by arithmetic (the 40-step overfit run took 477 s including 8 evaluations). A 100-step run at 512x512 is therefore about 3.8 hours; with a second reference (line drawing) add about 40% tokens. Measured with other agents compiling on the same machine, so treat as an upper bound.

**Limits, stated plainly.**
- Only one real-size configuration was timed and no real dataset was trained: whether a LoRA trained on SketchUp/render pairs improves renders of unseen scenes is not known. The overfit test shows the machinery learns and that the learned adapter changes inference in the right direction; it says nothing about generalization.
- The modulation, gate vectors, time embedding and the input/output projections have no adapters and receive no gradient (design decision, not a limitation of the backward: the adaLN and gate gradients are implemented only where the tests use them).
- Float32 finite differences have a floor near 1e-3 relative; the stronger evidence is the PyTorch comparison, which was run on 6 + 5 tokens, one timestep and one random adapter, not on a trained one.
- The weights are cached as float32 panels for the forward (about 15 GB, as in inference); the backward dequantizes each matrix again per call. Peak RSS is in the cost line above. The two parts of the pair of text lengths (training vs inference) should match for best results; the default is 512 for both.
- CPU only; no GPU code was touched. A step at 512x512 takes minutes, so a serious run is a night job (`--save-every`, `--resume`).

## Prompt engine (UIIE): request -> image spec -> engine prompt (src/render/sdspec.c)

`katana render spec "<request>" [--ref preview.png] [--lcm] [--final [--final-engine flux|krea]] [--json] [--no-rag]` shows the canonical image spec and what each engine receives; `katana render generate --nl "<request>"` generates from it (`--prompt` stays the raw path; weights `(term:1.3)` work in both).

Layers, each replaceable on its own:
1. **Router + scene compiler** (code, no model call besides the embedding): classifies the domain (architecture exterior/interior, product, person, landscape, general) and fills only the visual gaps the request left (framing, lighting, camera, negatives, aspect) from a preset table. Concept words (style, light, composition, camera, aspect, purpose) are matched in PT and EN; the rest is content, translated by a small PT->EN lexicon. A clause no word recognises goes to the embedding model (`es_rank`) against the concept descriptions (threshold `KATANA_SPEC_RAG`, default 0.82, gap `KATANA_SPEC_GAP` 0.05); `--no-rag` skips it. Words without a translation are reported: CLIP only reads English.
2. **Priority** (embedding, only when the prompt exceeds the 75-token CLIP budget): items are ranked by similarity to the request; subject and style are always kept, the rest is cut by rank.
3. **Configuration engine** (code): aspect -> width x height (multiples of 64), steps, guidance, strength; the user never asks for "30 steps".
4. **Engine adapters**: Stable gets weighted CLIP chunks (subject `(x:1.2)`, no automatic "8k" keywords); the final engine gets prose, and the approved preview as reference (`--ref`, strength 0.40) so the architecture does not change between preview and final.

Two modes with the same spec: **preview** (Stable + LCM, composition first) and **final**. The final engine is FLUX klein or Krea 2 Turbo, still to be tested against each other (both WIP, see above); `--final-engine` picks one. Inpaint/outpaint requests ("remove", "change the background") are recognised and reported; with `--mask`, `--mask-box` or `--outpaint` only the marked region is redrawn (see "Masks" below), without one they run as image-to-image. Geometry control stays with the existing ControlNet canny / line drawing and image-to-image; when dimensional fidelity matters the geometry source is the 3D model.

FLUX.2 klein GGUF (`flux-2-klein-4b-Q4_K_M.gguf`, architecture `flux`, 149 tensors): only the transformer is in it, in the BFL native names, not the diffusers ones: `double_blocks.N.{img,txt}_attn.{qkv,proj}.weight`, `{img,txt}_attn.norm.{query,key}_norm.scale`, `{img,txt}_mlp.{0,2}.weight` (5 blocks); `single_blocks.N.{linear1,linear2}.weight` + `norm.{query,key}_norm.scale` (20 blocks); `double_stream_modulation_{img,txt}.lin`, `single_stream_modulation.lin`, `time_in.{in,out}_layer`, `img_in`, `txt_in`, `final_layer.{adaLN_modulation.1,linear}`. Types: F32 (60: the norm scales), Q4_K (50), Q5_K (30), BF16 (9). The engine already has Q4_K/Q5_K dot kernels (`engine/cpu_kernels.c`); BF16 and the 3072-wide shapes need the image path. The text encoder (Qwen3-4B) and the VAE are not in the GGUF: they come from the safetensors in `models/flux2klein/FLUX.2-klein-4B/` (text_encoder bf16, vae) through a converter like `render convert`.

## Agent integration and training (decision 2026-11-24)

- **Update 2026-11-24 (branch feat-brief): the `Render` tool exists.** It is in the tool table (`src/tools/render.c`), found by `ToolSearch select:Render`, not in the short prompt declarations and not in any training data, so `katana.no_tool_decl` models are unaffected (a model never trained on it will only use it if told). It runs `katana render generate` with `image`, `request`, `engine` (`stable` default, or `flux`), `out` (default: next to the image, `-render-<engine>.png`) and `brief`, and returns the path written. It blocks for the minutes the render takes. `tools/tooltest/render.sh` (21 checks, fake engine through `KATANA_RENDER_BIN`) covers it; no real render was run. The final curriculum must include Render conversations (`docs/curriculum.md`). The paragraph below is the earlier plan.
- **Update 2026-11-24 (branch feat-agent-render): the model is told, and writes the brief.** (1) The agent system prompt gets a capability note (about 135 tokens, `src/agent/prompt.c`) only when the render models exist under the models folder (`render/sd15-realistic-vision.gguf` for stable, `flux2klein/gguf/flux-2-klein-4b-Q4_K_M.gguf` for flux); it is outside the `katana.no_tool_decl` / `KATANA_TOOL_DECL=0` switch, so specialised models see it too. It says: load Render with `ToolSearch select:Render`, stable = fast preview, flux = final, write the brief yourself, pass the user's image, tell the user the output path. (2) `brief` is now the briefing TEXT written by the model (several lines, the format `sdbrief.c` parses; the tool description carries an example); a short single-line value is still taken as the path of a briefing file. The text goes to a temporary file that is deleted afterwards. New optional `size` (WxH, multiples of 64) and `steps`. Stable runs with `--lcm` when `sd15-realistic-vision-lcm.gguf` exists. (3) The result is `rendered with <engine>: <path> (<n> bytes)` plus the backend line (`[flux] usado: dit=... vae=...`, or `[stable] usado: unet=<cpu|cuda|vulkan> vae=<...>`, printed by the engine itself); errors start with `error:` and say what to fix. (4) The desktop turns that result into the normal image card under the tool action.
- **GPU conflict (solved by suspend/resume, branch feat-flux-vram, 2026-11-24).** The agent process holds about 3.5 GB of the 4 GB card, so the image child used to find no free memory and fall to the CPU. Now the Render tool frees the card around the child (`render_gpu_release` / `render_gpu_restore` in `src/tools/render.c`, engine side in `src/engine/gpu_suspend.c`): (1) `pfx_save` writes the conversation context (KV cache and DeltaNet state, the same call the delegate tool uses) to the prefix cache folder; (2) `gpu_suspend` stops the expert loader thread, keeps the expert heat in RAM, runs `kvk_shutdown` (device and instance destroyed, so every buffer and the driver context leave the VRAM), restores every GPU static to its pre-load snapshot (`gpu_pristine_save`, taken right before `gpu_setup`) and clears `Mat.gbuf`; the weights stay in the mmap of the GGUF; (3) the child runs with the whole card; (4) `gpu_resume` runs the same `gpu_setup` as the load and `heat_apply` repopulates the expert slots; `pfx_load` brings the context back (if it cannot, `g_ctx_lost` makes the loop recompute the conversation from the history, as after a delegate). Same process, same conversation. Scope: qwen35moe in the full Vulkan graph (the working model) on Linux; any other mode, no GPU, a failed save or `KATANA_GPU_SUSPEND=0` / `KATANA_RENDER_KEEP_GPU=1` leave everything as before (the child falls to the CPU, with a warning on stderr). The agent runs the tool on its own thread and nothing else touches the card meanwhile. Limits: expert slot contents are rebuilt from the heat (hot experts run on the GPU with slightly different rounding than the CPU, so the very first tokens after a resume can differ in the last bits from before); if the card has no room at resume (another program took it), the engine comes back in hybrid/CPU mode and recomputes the context.
- **Qwen4 (qwen4exp) is covered by the same suspend/resume (2026-12-27, compiled, not yet run with the real model).** Same `gpu_suspend` / `gpu_resume` code, with three differences. (1) Nothing goes to disk: in this architecture the whole context has a home in RAM (CPU KV cache, DeltaNet state in `m->ssm`, n-gram convolution window, open sums and block keys of the sparse-attention index) and the card only holds copies, so `gpu_ctx_in_ram` tells `render.c` to skip `pfx_save` / `pfx_load` and the snapshot hold; `gpu_suspend` calls `q4_state_home` (closes a pending speculative pass, reads the DeltaNet state and the n-gram ring back). (2) The KV mirror on the card is read into RAM byte for byte before the device is destroyed and written back after `gpu_setup` when the card returns with the same mirror format and enough positions; the rows the card wrote can differ in the last bit from the ones the CPU cache kept, so without this copy the next tokens would not be the same as without the interruption. If the copy would take more than a quarter of the free RAM it is skipped (message on stderr) and the mirror is refilled from the CPU cache, as after a resumed session. The DeltaNet state, the n-gram ring and the index keys go up again by themselves on the first token (`q4g.loc`, `q4g.ploc`, `q4g.ikup` start at zero), the path a batch already uses. (3) `q4g_setup` budgets the card again from what is free at that moment, so if the image child or another program left less memory the layout can change (fewer expert slots, shorter mirror, head on the CPU); if the mandatory part does not fit, generation continues on the CPU with the context intact and the existing regrow probe reloads the agent when the card frees up. With speculative generation on (`KATANA_DRAFT=1`), the pending pass is closed first and `q4s_gpu_forget` (`vk_q4spec.c`) drops the per-position aliases, the own snapshot buffer and the cached xK pipelines, which would otherwise point at the destroyed device; the next pass builds them again.
- **(earlier plan) Render is not a tool of the lean list yet.** The desktop calls `katana render generate` directly from its image mode (attach an image, pick Stable/FLUX/Krea); the agent (Qwen) is not in that path and does not rewrite the prompt. The engine itself treats the request: lexical analysis, embedding for what the words do not recognise and for priority (`sdspec.c`), then the engine adapter.
- **A `Render` tool for the agent comes after FLUX is ready.** The specialized agent leaves the tools section out of its prompt because it knows the 12 tools from training (`docs/specialization.md`, "Tools known by training"); a tool created later is unknown to it. Order: (1) now: no tool, desktop direct; (2) when FLUX is stable: a one-line declaration of Render only, found through ToolSearch so the base prompt does not change; (3) at the final curriculum: Render conversations in the training data, then the declaration is dropped like the others.
- **Update 2026-11-24 (branch feat-brief-verbatim): flow and limits.** The `Render` description and the capability note now say: `brief` is the final prompt in the engine's style and limit (stable: English tags, about 200 words; flux: English prose, about 350 words), any kind of image, `image` optional, over-limit text is REFUSED with `error: the brief has N tokens, the limit for <engine> is L ...` (never cut) and the result reports `brief: N/limit tokens`. Flow: preview with stable, show it, ASK the user if it is approved, call flux (high definition) only after approval; never chain stable and flux in one answer; a direct request for the final or high definition goes straight to flux. The capability note grew from about 135 to about 175 tokens.
- **Update 2026-11-24 (branch feat-brief-limit-only): over the limit is refused, not cut.** The relevance selector was removed (`src/render/sdsel.c` deleted, 287 lines, with the `--explain-brief` option and the cut report). The engine counts tokens (FLUX: real tokenizer, 504; Stable: CLIP, `chunks*75-4`) and refuses a longer brief with an actionable error. The tool description and the capability note say the limit and that going over is refused, not cut.
- **The curriculum is not touched by this work.** It is still being built and tested; the final version is generated from zero at the END of the UIOE construction (`docs/plan.md` T5; `tools/curriculum/generate.sh`, trained once, at night). Version names stopped at v7 (2026-11-23); v6 and v7 data were deleted, and the curriculum is now updated in place with no version name. Nothing of render or embedding is in any training data yet.

## Masks: inpaint and outpaint (2026-12-27)

Before, a request to change one part of a picture ran as image to image and changed the whole picture. Now the region is a real mask, in Stable
Diffusion 1.5 and in FLUX.2 klein, with the ordinary weights (no inpainting checkpoint). Code: `src/render/sdmask.c`, used by `sdgen.c` and `fxgen.c`.

| Option of `katana render generate` (needs `--init`) | `Render` parameter | Meaning |
|---|---|---|
| `--mask file` | `mask` | mask image of any size: light is redrawn, dark is kept (a transparent area counts as light) |
| `--mask-box x,y,w,h` | `region` | rectangle to redraw, in percent of the picture |
| `--outpaint l,t,r,b` | `expand` | widen the canvas by these percentages of the picture side (0 to 200); the new area is the mask |

How it works, the same in both engines:

1. The pixel mask becomes a mask per latent cell (8x8 pixels in Stable, 16x16 in FLUX): a cell is redrawn if any of its pixels is marked.
2. After every sampler step the kept cells are set back to the latent of the start image with the noise of that step's level (`sdm_pin`), so the
   model always sees the true surroundings and only invents inside the mask. Stable Euler: `orig + sigma * noise`; LCM:
   `sqrt(a) orig + sqrt(1 - a) noise`; FLUX: `(1 - sigma) orig + sigma noise`, where `orig` is the first reference's tokens. The noise is the
   one drawn for the start latent.
3. At the end the pixels outside the mask are the pixels of the start image, bit for bit; a soft band (1/64 of the short side, 4 to 24 pixels)
   outside the mask hides the seam.

Details: inside the mask the default `--strength` of Stable is 1 (redraw from noise); a lower value keeps part of what was there. In FLUX the start
image is also the reference, as in any `--init` run. For outpaint the start image is placed on a larger canvas whose new area is filled with the
blurred edge colours (only so the reference has plausible colours nearby), and the mask also covers a band of 1/32 of the short side inside the
original so the seam is redrawn. The original picture is resampled to the engine size like any start image, so "bit for bit" is against the resized
start image. `--control` cannot be combined with a mask. `Render` with `region`, `mask` or `expand` always uses the pixels of the picture (`from` or
`image`) and does not apply the 0.6 default strength.

Checked without any model: `katana render mask selftest` (cells, soft edge, composite, pinning with a fake sampler, outpaint canvas and mask,
refused formats) and `tools/tooltest/render.sh` (the three parameters reach the engine; errors). **Not run: a real picture.** How well the two
engines fill a region with the ordinary weights (the distilled 4-step FLUX in particular), and how the outpaint fill behaves as a FLUX reference,
were not looked at. There is no segmentation: the region comes from the user or the model as a rectangle or a mask file, not from "the sofa".

## Krea 2 Turbo (2026-12-27)

What is on disk (`models/krea2`): the transformer as GGUF Q4_K_S (6.4 GB), the Qwen3-VL text encoder as bf16 safetensors (8.9 GB, vision tower
included), the VAE (`AutoencoderKLQwenImage`, 508 MB safetensors), the tokenizer and the scheduler config. No float weights of the transformer.

**Transformer (stage K1).** `src/render/krdit.c`, the forward pass of the transformer on the CPU, reusing the FLUX weight products (`fxd_lin`, `fxd_mv`: any weight
type of the engine on the CPU; Vulkan only for Q4_K and Q5_K). Single stream (text tokens first, then image tokens), 28 blocks; attention with fewer key/value heads than query
heads (48 and 12) and a sigmoid gate on its output; RMS norms with gain `1 + scale`; SwiGLU; timestep modulation shared by all blocks plus a
per-block offset; the text arrives as 12 encoder layers per token and is fused first (2 blocks over the layers of each token, a weighted sum of the
layers, 2 blocks over the tokens); RoPE on 3 axes (32 + 48 + 48, theta 1000). Sizes are read from the weight shapes.

- `katana render krea-dit selftest <dir>`: runs a tiny random-weight model and compares 8 states (timestep embedding, modulations, fused text,
  both input projections, after the first and the last block, output) with a float32 reference written independently in numpy
  (`tools/krea/tiny_ref.py`); `tools/tooltest/krea.sh` runs both.
- `katana render krea-dit check <gguf>`: reads only the header and reports whether every tensor the forward pass uses is there with the expected
  shape and a supported type.

The file named Q4_K_S is a mix: the 28 blocks are Q2_K, Q3_K and IQ4_XS (one tensor is Q5_K), the text fusion is BF16, the rest F32. Before this date
the forward pass read only Q4_K and Q5_K and would have replaced the others by zeros; now any type the engine decodes is accepted.

**Text encoder.** `katana render krea-convert-text <Krea-2-Turbo dir> <out.gguf>` (`fxconvert_text.c`) keeps the embedding and layers 0 to 34 of
`language_model.*` as F16 (about 7.8 GB) and drops the vision tower; the output layers come from `text_encoder_select_layers` in `model_index.json`.
With `-` as output it only checks names and shapes in the header. `fxtext.c` runs it with the same code as the FLUX encoder: same network, other RoPE
theta (5,000,000) and 12 output layers instead of 3 (index `i` = state after `i` layers, 0 being the embedding). With text only, the three RoPE axes of
Qwen3-VL have equal positions and reduce to the ordinary RoPE; the numpy reference computes the three-axis form.

**VAE.** `katana render krea-vae convert <vae dir> <out.gguf>` and `src/render/krvae.c`: decoder only. The 3D convolutions are causal with zero padding in
time, so for one frame only the last time slice of each kernel meets data: the converter stores that slice and the decoder is 2D. The `time_conv`
layers act from the second frame on and are left out.

**Sampler and command.** `src/render/krgen.c`: flow-matching Euler, 8 steps by default, no guidance and no negative prompt, shift `mu` fixed at 1.15 at every
size (the model card runs Turbo with `--steps 8 --cfg 0.0 --mu 1.15`; the 0.5 to 1.15 range in the scheduler config is the resolution-dependent form, not
used here). `katana render generate --engine krea (--prompt | --brief | --nl) --out x.png [--size WxH] [--steps 8] [--seed 0]`: sides multiple of 16, default
512x512, at most 512 prompt tokens. The three files are read from `models/krea2/gguf/`: `krea2-text.gguf`, `krea2-vae.gguf` and the transformer. Weights are
decoded at each product instead of cached (`KATANA_FLUX_WEIGHTS=f16` caches about 25 GB, `f32` about 51 GB).

**Checks.** `sh tools/tooltest/krea.sh ./katana`, no real weight: `tools/krea/tiny_pipe_ref.py` writes a tiny model in the real directory layout and the
expected results of an independent numpy implementation (with real causal 3D convolutions). Largest error relative to the largest reference value:

| Stage | Error |
|---|---|
| Transformer, 8 states | 2.8e-6 |
| Token ids of the chat template | identical |
| Text states (3 output layers) | 7.8e-7 |
| VAE decoder, 4x6 latent | 2.0e-6 |
| Latent after each of 3 steps | 9.0e-7 |
| Final image through both converters | 3.3e-6 |

Real files: only the headers were read. The 386 text tensors the converter needs and the 412 block tensors of the transformer are there with the expected
names and shapes. The converters, the encoder and the decoder were not run on the real weights.

**What this does not prove.** The references and the C code come from the same reading of the architecture: they catch coding errors, not a wrong
reading. Nothing in the model folder confirms these points, which need the original pipeline or its float32 tensors:

- the system instruction of the chat template and dropping its 34 tokens (taken from the Qwen-Image family, which shares the VAE);
- the 5 closing tokens of the template: here they follow the prompt directly; if the original pads the prompt first, their positions differ;
- the output-layer index (state after `i` layers assumed, not `i + 1`);
- the order of the 64 values of an image token (channel, row, column assumed, as in FLUX);
- the GELU form (tanh approximation) and the mapping of grouped heads (query head `h` uses key/value head `h / 4`).

Still missing:

1. Converting the real text encoder and generating a first picture; time and memory were not measured.
2. The GPU path: the Vulkan and CUDA kernels of FLUX take Q4_K and Q5_K, and this file is Q2_K, Q3_K and IQ4_XS. The attention in `krdit.c` is
   also the plain version, not the blocked one.
3. Image to image, references and masks: they need the VAE encoder. `--init`, `--control`, `--lora` exit with code 3. The desktop image mode always sends a
   picture (`--init`), so there krea still shows the "not available" notice. The `Render` tool of the agent offers only stable and flux.

## The next picture starts from the last one (2026-12-27)

Before, a follow-up ("darker", "the same character from the side") had nothing to start from: the result of `Render` gave only the path, the seed
was always 0 and not reported, there was no way to name an earlier picture, every picture without `out` was written over the previous
`render-stable.png`, compaction and a cold session resume dropped the result, and a picture made in the desktop's image mode never reached the agent.

- **List of the conversation** (`src/agent/images.c`): the 12 newest pictures, each with number, file, prompt, seed, size, steps, strength, engine, the
  picture it came from and the reference image. It is part of the durable work state (`I` events in the `.kstate`, `docs/flow-resume.md`), so it
  survives the release of the GPU, the reload of the agent, compaction and a reopened session. A session with no file keeps it in memory.
- **`from`** (`"last"`, a number, or the path of an image file): engine, size and, when `brief` is missing, the prompt carry over. FLUX gets the
  picture as its reference; stable runs image to image with `strength` 0.6 and 8 LCM steps (only `strength` of the steps run). `strength` 1 on stable
  uses the prompt and seed but not the pixels, for another pose. A deleted file is drawn again from its prompt and seed. A `brief` that only states the
  change (shorter than the previous prompt and with under a third of its words) is put in front of the previous prompt.
- **Without `from`**: a `brief` that shares at least half of its words with the last picture's prompt, both ways, keeps its seed and size (and, going
  from stable to flux, uses it as the reference). The result says so.
- **Seed**: a parameter; otherwise new for each picture, so the same call twice gives two pictures.
- **Files**: default names are numbered (`render-stable-2.png`), and an `out` that is already a picture of the conversation is numbered too.
- **What the model sees**: the result carries number, size, seed, steps and prompt; `Render` results are not removed by compaction; the capsule of a
  summary and of a cold resume lists the pictures; a picture made outside the agent appears once in the context block of the next request.
- **Recipe in the PNG**: `katana render generate` writes engine, seed, steps, strength and prompt in an `iTXt` chunk (`katana`), with no file paths.
  Anyone who receives the file can read the prompt; `KATANA_RENDER_META=0` leaves it out. `/image <file>` adds a file to the list; the desktop sends it
  (`/image -q`) for each picture of the conversation before the next message.

Limits: identity of a character is only as good as the engine (FLUX follows its reference; Stable has no identity control). The strength, the step
count and the word thresholds were chosen by reasoning, not measured. The release of the card still covers only the Vulkan graph of qwen35moe: with
Qwen4 the agent keeps the card (`gpu_suspendable`) and the picture may fall to the CPU; the context is untouched in that case.
Tests with no model: `tools/tooltest/render.sh`, `tools/tooltest/imageflow.sh` (whole agent loop, compaction, cold resume).

## The brief is the prompt, and the logo (2026-11-24, branch feat-brief-verbatim)

**The engine does not write the brief.** Whoever sends it writes the final prompt: the chat model through the `Render` tool (`brief`), or the user in the
desktop box or in a file (`--brief`). The text goes to the image engine with the author's own words: no prefix, no fixed template, no translation, nothing
added, whatever the subject (illustration, character, architecture). The old rewrite (an architecture photograph template, per-material sentences, lighting
and style dictionaries, "16:9, no borders", a fixed Stable negative with plants and furniture) was removed: it replaced the subject of the request (a pixel-art
sorceress came out as a pink photoreal room). The `--nl` path (`sdspec.c`: lexical, then embedding, then adapter) is a different thing and is unchanged.

`katana render generate --engine flux|stable --brief prompt.txt [--nl "extra"] [--negative "..."] ...`; `katana render spec --brief prompt.txt --engine flux|stable [--chunks N]`
prints what would be sent and generates nothing. `--nl` with `--brief` is appended as the last line, as written. The Stable negative is what the caller passes
(`--negative`), else the short generic `blurry, low quality, deformed`.

**Limits (what the writer must respect).** FLUX: 504 positions of text (512 minus a margin), counted with the real tokenizer of `qwen3-4b-text.gguf` with the chat
template (`fxt_count`; about 350 words of English prose; without that file it estimates 0.30 token per character and says so). Stable: `--chunks` x 75 - 4 CLIP
tokens (default 4, about 290 tokens, 200 words), counted by `sdc_ids_w`; write English tags or short phrases, subject and style first. The Render tool
description and the agent's capability note tell the model this.

**Over the limit: refused, never cut (owner decision 2026-11-24, branch feat-brief-limit-only).** The relevance selector (`sdsel.c`: hand-made weights and a
generic BM25) was removed; it had no basis. The engine only counts. If the text fits, it goes whole and byte-identical (with `--nl`, the extra text is the last
line, as written). If not, nothing is cut: the command exits 1 before loading any model or generating, and prints one clear line, for example
`error: the brief has 812 tokens, the limit for flux is 504 (about 350 words): shorten it and send it again`. For Stable the line gives the `--chunks` limit and
says it can be raised up to 16 (`... is 296 with --chunks 4 (about 200 words): shorten it, or raise --chunks (up to 16) and send it again`). There is no automatic
cut option and no selection report. On success the engine prints `[brief] <engine> tokens N/limit`.

**Telling the author.** The `Render` tool returns the refusal line as the whole result (`error: the brief has ...`), so the chat model rewrites the brief shorter
and calls again; a successful result carries `brief: N/limit tokens`. In the desktop the same line shows in the red error card and nothing is generated (the text
in the box is literal). To only count: `katana render spec --brief prompt.txt --engine flux|stable [--chunks N]` prints the prompt and `tokens N/limit`, or the
refusal, and generates nothing.

Not tested: nothing was generated with this change (only text and token counts); how well FLUX or Stable respond to a Portuguese prompt is unknown. Material
samples (`--image3` of `render brief`) are still not used. `katana render brief selftest` (no engine, estimate counter, plus the real FLUX counter if the tokenizer
file is present) checks: the count (empty text is 0, more words more tokens); a short text passes byte-identical and, with the extra request, is exactly
text + newline + request (no word added); a text at the limit passes and one token above is refused (nothing returned); the FLUX message is exactly the line above, the
Stable message has the `--chunks` limit and the "raise --chunks (up to 16)" hint, and with `--chunks 16` only "shorten"; with the real tokenizer the short brief
passes intact and a long one is refused.

**Logo compositing (`src/render/sdlogo.c`).** No image model writes a brand; the real logo goes in afterwards, on the CPU.
`katana render logo --image render.png --logo logo.png --box x,y,w,h [--perspective x1,y1,x2,y2,x3,y3,x4,y4] [--blend] [--out out.png]`.
The logo is a PNG with alpha (the PNG decoder returns the alpha channel on request now). `--box` fits the logo inside the box without distortion, centred;
four numbers between 0 and 1 with a decimal point are fractions of the image. `--perspective` gives the four destination corners (top-left, top-right,
bottom-right, bottom-left): a homography solved by Gauss elimination, 2x2 bilinear samples per pixel on premultiplied alpha, a logo much larger than its target is
halved first. `--blend` is not Poisson blending: the logo luminance is pulled toward the mean luminance of a ring around the box (exponent 0.35, clamped to 0.55..1.5),
tinted 35% toward the ring colour, and modulated by the low-frequency luminance of the render under the box (blurred window of a quarter of the box, 60%, clamped).
Without `--blend` it is plain alpha. `render generate` takes `--logo`, `--logo-box`, `--logo-perspective`, `--logo-blend` and keeps the render without the logo as
`<out>-nologo.png`; the options are checked before generating. `katana render logo selftest` (20 checks on synthetic images, nothing from a client): PNG alpha round
trip, box placement, nothing outside the box changes, transparent areas leave the wall, the four corners of a perspective quad land on the right colours, blend
darkens a white logo on a dark wall without a colour cast, fractions, degenerate quads. Limits: the logo is flat (no relief, no reflection, no wall texture or
noise over it), the box or corners are given by the user (nothing detects the wall plane), and it was not tried on a real render.

**Desktop.** The text in the box goes as the literal prompt (`--brief`, temporary file); see `desktop-qt/README.md`.

## Vulkan path (FLUX.2 klein, stage 9)

Single GPU backend: the engine's own `kvk` layer (`vk/kvk.h`), no CUDA. Default policy: use the GPU when `kvk_init` succeeds and the device has fp16
16x16x16 cooperative matrices and at least 36 KB of shared memory; otherwise, or with `KATANA_CPU=1` / `KATANA_FLUX_GPU=0`, everything runs on the CPU as before.

What runs on the GPU (all verified against the CPU/reference results, see below):

- Transformer (`fxvk.c`, driven by `fxd_gpu_blocks` in `fxdit.c`): the 5 double and 20 single blocks, entirely resident in VRAM. Q4_K and Q5_K weights are uploaded once, still
  quantized (2112 MB for the whole transformer), in the engine's 32-row interleaved layout, and decoded inside the cooperative-matrix GEMM (`mm.comp`, the existing prompt-batch kernel,
  "precise" variant: weights and activations each split in two fp16 parts, so about 22 bits; the plain fp16 variant was measured and fails the 1e-3 tolerance at the last block).
  New kernels: tiled transpose (fp32 to fp16/fp32), LayerNorm + modulation, RMSNorm per head + RoPE, non-causal attention (24 heads x 128, online softmax, 64x64 tiles, fp32),
  SwiGLU, gated residual.
- VAE decoder and encoder (`fxvaegpu.c`): convolution as im2col in blocks + the same precise GEMM (F32 weights), GroupNorm + SiLU (three-pass kernel), nearest upsampling fused into the im2col,
  bias and resnet residual fused into the output transpose.
- Still on the CPU: the text encoder (Qwen3-4B, `fxtext.c`), the BF16 tensors (input projections, time embedding, modulation vectors: single-vector products or tiny GEMMs), the final layer, the
  scheduler, the single-head attention of the VAE middle block (once per image, 72x40 tokens x 512; one round trip), and PNG writing.
- Fallback inside the GPU path: if a transformer weight does not fit the VRAM budget (92% of what the driver reports, minus an activation reserve) the block-resident path is skipped and each GEMM that fits
  runs on the GPU with a host round trip, the rest on the CPU. If the VAE buffers do not fit (they are about 190 MB per 1/64 of a megapixel of latent x 4 buffers, i.e. roughly 750 MB at 576x320 and
  scale linearly with the pixel count), the VAE runs on the CPU. The transformer weights are released before the VAE runs and uploaded again on the next forward.

Measured (RTX 3050 Laptop GPU 4 GB, 8-thread CPU host, 2026-11-24, `bench` and `gemm-test` commands of `flux-dit`):

| item | CPU | GPU |
|---|---|---|
| transformer step, 720 image + 77 text tokens | 8.3 s | 1.8 s |
| transformer step, 720 image + 512 text tokens (576x320 as `generate` does it) | 14.4 s | 2.65 s |
| one GEMM 27648x3072, 800 tokens | 216 ms | 34-52 ms (fp16 variant 34, precise variant 52; about 2.5 TFLOP/s effective in the precise one) |
| attention, 797 tokens, 24 heads | 38 ms | 5.5 ms |
| VAE decode 576x320 | about 10 s (estimated from 3.5 s at 320x192) | 1.6 s |
| 2-step 576x320 image, end to end | not run | 18.3 s (text encoder 4-5 s on the CPU) |
| VRAM | | 2112 MB transformer weights + about 300-450 MB activations; peak sampled with nvidia-smi 2562 MiB |

Verification against the CPU and the float32 references (all pass on the GPU): `flux-dit selftest` (fluxB) worst block ratio 5.5e-5, final output 7.4e-5 (CPU: 6e-6; tolerance 1e-3);
`flux-vae selftest` encoder 1.9e-5, decoder 2.7e-5 (tolerance 1e-3); `flux-gen selftest` (fluxD, 320x192, 2 steps, reference image): latents 6e-6 and 1.8e-4, final image 6e-4 of full scale (mean pixel
difference 0.002 of 255); per-kernel tests: `flux-dit gemm-test`, `flux-dit attn-test` (GPU attention 7e-6), `flux-vae gpu-test` (convolutions, resnets, GroupNorm).
Limits: the GPU results differ from the CPU ones at the 1e-5 to 1e-4 level (fp16 cooperative matrices with split parts), so images are not bit-identical; a model with more than about 3.2 GB of weights
would need layer streaming, which is not implemented; sizes above roughly 1 megapixel fall back to the CPU VAE.

## CUDA path (FLUX.2 klein, 2026-11-24)

Owner decision (2026-11-24): the engine gets a CUDA backend for the speed on NVIDIA GPUs, although the project avoids third-party software. This overrides the "nothing proprietary" rule **for the GPU layer only** (also recorded in `CLAUDE.md`). What is and is not used:

- **No SDK, no library.** `src/engine/cu_rt.c` loads the driver with `dlopen("libcuda.so.1")` (Windows: `nvcuda.dll` through `LoadLibrary`; the Windows branch is written but **untested**) and uses the driver API only (context, stream, events, `cuMemAlloc`, `cuLaunchKernel`, `cuModuleLoadDataEx`). Nothing is linked: without the driver, without a device or with compute capability below 7.5 `cu_init()` returns 0 and the CPU path runs as before. No cuBLAS, no cuDNN, no nvcc at build time.
- **Kernels are PTX text** (PTX 7.0, target `sm_80`, JIT-compiled by the driver for the actual card; the driver's message is printed if it rejects the module). The matrix products (`src/engine/cu_ptx.c`) are emitted by C code: `mma.sync.m16n8k16` (f16 in, f32 accumulate), `ldmatrix`, 3-stage `cp.async` pipeline, XOR-swizzled shared memory, Q4_K / Q5_K / BF16 weights decoded in registers right before the mma (the weights stay quantized in VRAM, as in the GGUF: 2.26 GB for the transformer). The other kernels (LayerNorm + modulation, RMSNorm + RoPE + q/k/v split, SwiGLU, fused flash-style attention with online softmax, GroupNorm coefficients, convolution as implicit GEMM with the nearest-neighbour upsample and GroupNorm + SiLU fused into the tile load) are written in CUDA C in `tools/cuda/kern.cu` and compiled to PTX **at development time** with NVRTC (`tools/cuda/gen.sh`, needs the NVRTC library from a pip/CUDA install, used only by whoever edits the kernels); the generated PTX is committed as `src/engine/cu_kern.inc`. The katana binary needs none of it.
- **Precision modes.** `KATANA_CUDA_PREC=exact` (default) keeps every activation and weight as two f16 halves (high part + residual) and the product sums three terms (hi*hi + lo*hi + hi*lo, about 22 bits), with a fresh f32 accumulator per 32-wide k tile added in f32 (the tensor core accumulator is not IEEE-exact; this alone cut the product error 32x for 4% of the time). `KATANA_CUDA_PREC=fast` is plain f16 operands (one term): about 2.4x faster, but it **fails the 1e-3 tolerance** (transformer output 2.6e-3, VAE 1.2e-3), so it is a flag, not the default.
- **Backend selection.** `KATANA_BACKEND=cuda|vulkan|cpu`; `KATANA_CPU=1` forces the CPU; `KATANA_FLUX_CUDA=0` turns this path off. Default for FLUX.2 klein on a machine with an NVIDIA driver: CUDA (exact), because it is the fastest verified backend measured here (table below); if the card is missing, the VRAM is not enough (weights plus an activation reserve are checked against `cuMemGetInfo`, never a fixed 4 GB) or any launch fails, the call returns 0 and the CPU path computes the same step (a message is printed, and the CUDA path stays off for the rest of the process). Vulkan stays the backend on non-NVIDIA GPUs (branch `feat-vulkan`; the merge has to make its `fxd_gpu_blocks` hook honour `KATANA_BACKEND`).
- Each kernel launch is short (largest: one 800 x 27648 x 3072 product, about 40 ms; attention about 2 ms per block; the largest VAE convolution about 100 ms) so a Windows display driver watchdog (TDR) should not trigger; not verified on Windows.

What runs on the GPU: the whole transformer (5 double + 20 single blocks, residual stream f32, one upload of image, text, modulations and RoPE tables per step and one download of the velocity), and the VAE decoder (convolutions, resnets, middle attention, upsampling). Still on the CPU: the text encoder (Qwen3-4B, about 5 s per prompt), the time embedding and modulation vectors (single-vector products, a few hundred ms), the VAE encoder (reference images), the sampler, PNG writing. Stable Diffusion 1.5 has its own CUDA/Vulkan path (last section). The dense LLM path (decode and prefill of the working model) has **not** been moved to CUDA yet.

Verification against the float32 references (`/mnt/dados/render-ref`), default `exact` mode, RTX 3050 Laptop: `flux-dit selftest` (fluxB) worst block 1.1e-5, final output 5.5e-5 (CPU path 1.8e-5, tolerance 1e-3); `flux-vae selftest` (fluxC) decoder 3.4e-5 to 5.2e-5 max, 1.7e-5 to 2.8e-5 mean (tolerance 1e-3 / 1e-4); `flux-gen selftest` (fluxD, 320x192, 2 steps, reference image): latents 8.7e-6 and 4.9e-5, final image 5.2e-4, mean pixel difference 0.002 of 255 (all pass; with the single-f16 `fast` mode the transformer and the VAE fail). Per-kernel (random data, double-precision CPU reference): product exact 1.9e-5 without and 5.8e-7 with the per-tile accumulator (n = 768, 9216 x 3072, Q4_K), plain f16 product 2.9e-4, attention 3.6e-4 (f16, N = 300..2800).

Measured speed (same session, `flux-dit bench`, `flux-vae bench`, shared GPU serialised with a lock):

| item | CPU (8 threads) | Vulkan (`feat-vulkan`) | CUDA exact | CUDA fast (fails tolerance) |
|---|---|---|---|---|
| transformer step, 720 image + 64 text tokens | 9.9 s | 1.62 s | 1.42 s | 0.58 s |
| transformer step, 720 image + 512 text tokens | | 2.62 s | 2.07 s | |
| VAE decode 576x320 | 4.8 s | 1.6 s (their number, not re-measured) | 0.68 s | 0.30 s |
| 2-step 576x320 image, `render generate --engine flux` | | 18.3 s (their number) | 13.9 s (text encoder on the CPU about 5 s) | |
| VRAM | | 2.1 GB weights | 2.26 GB weights (+ about 0.5 GB activations in the step, 0.6 GB in the VAE) | same |

Roofline (card limits from `cuDeviceGetAttribute`: 16 SMs, 1500 MHz, so 12.3 TFLOPS f16/f32-accumulate peak at 256 FMA/clock/SM; 192 GB/s): the plain f16 product reaches 10.4 TFLOPS (85% of that peak) on a 768 x 9216 x 3072 Q4_K product and the fused attention 9.9 TFLOPS (80%) at 2800 tokens, 8.1 TFLOPS (66%) at 784; the exact product does three mma per element, so it reaches 3.9 TFLOPS counted as useful work (32% of peak, 96% of the peak for the mma it actually issues): at this precision the products are at the hardware limit of this card, the remaining time is in the product (1.32 of 1.42 s). Laptop clocks under load may be lower than the 1500 MHz reported, so the percentages are against the nominal peak.

Not done, and why: CUDA graphs (the step has about 700 launches, measured launch overhead is small next to 1.4 s of products; would matter for the fast mode); split-K / stream-K (all shapes here have enough tiles: 720+ tokens x 3072+ rows gives at least 42 blocks on 16 SMs; thin shapes are the single-vector modulation products, left on the CPU); autotuning of tile sizes (one 128x128 tile with 8 warps was used; no second variant measured); the "scale after mma" exact variant (2 mma terms instead of 3, at most about 1.2x because of the extra ALU work) ; GPU modulation/time-embedding products; VAE encoder and text encoder on the GPU; Windows testing; the dense LLM decode/prefill path.


### FLUX on the 4 GB card with reference images (2026-11-24, branch feat-flux-fit)

Problem: with a reference view the transformer sees text 512 + target + reference tokens (1024x576 = 512 + 2304 + 2304 = 5120). The old path kept every activation as one `[N][...]` buffer (the single-block `dh` alone was N x 27648 x 4 bytes = 566 MB at 5120 tokens, about 1.55 GB of activations in all) plus all 2.26 GB of weights, and fell back to the CPU when they did not fit. What changed (`src/render/fxdit_cu.c`, `fxvae_cu.c`, no kernel was edited):

- **Row blocks.** LayerNorm, the qkv / mlp0 / linear1 products, RoPE/RMSNorm and SwiGLU run on blocks of `CH` rows (1024, `KATANA_CUDA_CHUNK`; halved automatically when the card is short), so `dqkv`, `dh`, `dhs`, `dxn` have `CH` rows. What stays `[N][..]`: the residual stream `dz` (F32), Q K V (+ low halves in `exact` mode) and `dcat`, which is also the output of the double blocks' attention (the old `dA` buffer was aliased onto it). Attention was already flash style (online softmax, no N x N matrix). The product kernels re-read the quantized weights once per block (47 MB for linear1, negligible against the compute). Results are bit-identical to the unblocked version (same `flux-dit bench` checksum with `CH` 256, 1024 and with streaming).
- **Weights: resident up to a budget, the rest streamed.** Each step first allocates the activations, then gives the weights what is left (`free - activations - 96 MB - 2 x 64 MB`). Tensors that fit stay resident (kept between steps); the others are uploaded just before use into one of two pass-through buffers (a block uses at most two weights at once) and the upload is synchronous. `KATANA_CUDA_WBUDGET_MB=n` caps the budget (test). If even the activations do not fit with `CH` = 128 the CPU runs the step as before.
- **VAE.** The transformer weights are released before the decoder if the decoder needs the room (they come back in 0.4 s at the next step); the decoder uses 4 buffers instead of 6; the middle attention is computed in blocks of rows (S is at most 256 MB instead of n x n floats, which at 1920x1080 would be 4 GB) and the VAE weight copies are dropped when the next transformer step starts. When the whole image does not fit (`fxcv_need`: 4 F32 buffers of the largest level, 2.4 GB at 1024x576, 3.0 GB with the rest) it decodes in overlapping tiles of latent tokens (6 tokens = 96 px overlap, linear blend) like the diffusers tiled VAE; each tile has its own GroupNorm statistics and its own middle attention, so the image is not identical to the whole decode. `KATANA_CUDA_VAE_TILE=n` forces tiles of n tokens.
- `KATANA_CUDA_DEBUG=1` prints per step: activations, row block, weight budget, free VRAM, step time, bytes streamed and time spent in the copies; and the VAE plan.
- **Partial start from the reference (cheap SDEdit).** `KATANA_FLUX_STRENGTH=f` (0..1, only with `--init`): x = (1 - s) ref_latent + s noise at the first sigma <= f and the earlier steps are skipped. With the 4-step schedule f=0.8 runs only step 4 (sigma 0.71) and the result stays very close to the reference (mean pixel distance to the reference 4.7/255 against 72/255 from pure noise at 512x288); values between 0.9 and 0.95 run 2 to 3 steps. It is the lever to invent fewer objects (and it is faster); how much freedom the model still has at each value was not evaluated visually.

Activation memory (`exact` mode, F32 residual, `CH` = 1024) and what the card does, measured on the RTX 3050 Laptop 4 GB (3.7 GB free, with the display idle; the second column of times is with 2.45 GB free because the desktop's `katana agent` held 1.2 GB during the tests):

| image (+ 1 reference) | N tokens | activations | weights resident | 1 step, exact |
|---|---|---|---|---|
| 512x288 | 1664 | 366 MB | 1.85 GB (313 MB streamed) | 3.7 s (2.45 GB free) |
| 720 img + 512 txt (bench) | 1232 | 327 MB | all 2.16 GB | 2.05 s |
| 1024x576 | 5120 | 697 MB | all 2.16 GB (3.7 GB free) / 1.52 GB (2.45 GB free) | 9.6 s / 13 s |
| 1280x720 | 7712 | 949 MB | all 2.16 GB | 16.4 s |
| 1920x1088 | 16832 | 1821 MB | 0.4 GB (1.76 GB streamed) | 58 to 64 s |

Streaming is cheap: with the budget at 0 (all 2.16 GB uploaded every step) the 5120-token step takes 10.0 s against 9.6 s resident (the copy runs at about 6 GB/s from the page cache; the first read of the GGUF from disk is slower). The bottleneck is the compute itself: at 5120 tokens the products take 7.6 s and the attention 1.85 s of the 9.6 s (about 4 TFLOPS counted as useful work: the `exact` mode issues three mma per product), and at 16832 tokens attention grows to 23 s of 52 s. The step time varies by 30% with GPU temperature (87 C, software thermal slowdown observed).

End to end `katana render generate --engine flux --init view.png --size 1024x576 --steps 4` (text encoder and the reference VAE encoder still on the CPU, about 25 s together at this size; both grow with the image: 54 s at 1920x1088):

| run | total | transformer 4 steps | VAE decode |
|---|---|---|---|
| CPU only, 512x288 + reference | 120 s | | |
| CUDA exact, 512x288 + reference | 47.6 s | 15 s | whole, 1 s |
| CUDA exact, 1024x576 + reference (2.45 GB free) | 86 s | 53 s | 2 tiles, 5 s |
| CUDA fast (`KATANA_CUDA_PREC=fast`), 1024x576 + reference | 52 s | 21 s | 2 tiles, 2 s |
| CUDA exact, 1920x1088 + reference | 331 s | 247 s | 8 tiles, 15 s |

The 1024x576 case on the CPU was not timed to the end (the first 47 s only reach the start of the first step; the first step alone takes minutes at 5120 tokens). The owner's goal for FLUX as the last pass of the cascade is 1 to 2 minutes at 1024x576 with a reference: reached, 86 s in `exact` and 52 s in `fast` (and 14 to 25 s of that is the CPU side: model load, Qwen3 text, VAE encoder of the reference). What is missing for "seconds": the products (`fast` is 2.4x on them but fails the 1e-3 tolerance of the selftests), the text encoder and reference encoder on the GPU, and fewer steps (`KATANA_FLUX_STRENGTH`).

Quality against the CPU image (512x288 + reference, seed 3, 4 steps, same noise): CUDA exact whole-VAE 72.6 dB PSNR (max difference 1/255); CUDA exact with forced VAE tiles (2 tiles of 20 tokens, a deliberately bad case) 43.7 dB (mean 1.2/255, max 33); CUDA `fast` 54.1 dB. 1024x576: `fast` against `exact` 53.8 dB. Tolerance adopted: PSNR above 60 dB for the whole-VAE exact path, above 40 dB when the VAE is tiled. `flux-dit selftest`, `flux-gen selftest` (320x192, 2 steps, passes, final image 5.2e-4) and `flux-vae selftest` pass on the GPU with the new code; `tools/tooltest/render.sh` 41 checks, 0 failed. (`katana render selftest <ref> <models/render>`, the Stable CPU test, needs `unet_*.bin` files that are not in `/mnt/dados/render-ref` and was not run.) The Vulkan path was not changed.

Limits: the VAE encoder (reference) and the Qwen3 text encoder run on the CPU; above about 1024x576 with less than 3.0 GB free the VAE decodes in tiles (slightly different image); 1920x1088 works but takes 5.5 minutes; the weights upload is synchronous (no copy/compute overlap, not needed at 0.4 s per step); another process holding VRAM only reduces the resident weights, never makes the step fall to the CPU unless the activations alone do not fit.

## Stable Diffusion on the GPU (2026-11-24, branch feat-stable-gpu)

`katana render generate --engine stable` (Euler with guidance = 2 model passes per step, each one a ControlNet pass plus a UNet pass; or `--lcm`) runs UNet, ControlNet, the control-image embedding, the VAE decoder and the VAE encoder (`--init`) on the GPU. Still on the CPU: CLIP, Canny, the sampler arithmetic, PNG writing. The engine prints `[stable] usado: unet=<cpu|cuda|vulkan> vae=<...>` just before `[render] pronto`; the `Render` tool and the desktop read that line (card "Stable - CUDA"). Backend: `KATANA_BACKEND=cuda|vulkan|cpu`, default CUDA, then Vulkan, then CPU (`KATANA_STABLE_CUDA=0` / `KATANA_STABLE_VULKAN=0` switch one layer off for Stable only).

**Layout.** Weights F16 (the GGUF already has F16 weights; the VAE has F32, converted on upload), activations F32 NHWC, everything resident in VRAM; one forward pass is one stream of about 1500 launches and a single download of the 4-channel noise estimate. The ControlNet residuals stay on the card and are added where the UNet concatenates its skip connections.
- `tools/cuda/sdkern.cu` (CUDA C, compiled at development time with NVRTC by `tools/cuda/gen.sh sdkern`, PTX committed as `src/engine/cu_sdkern.inc`; the host code is `src/render/sdcu.c`): convolution as implicit GEMM (`mma.sync` f16, f32 accumulate; 3x3, 1x1, stride 2, nearest 2x upsample and GroupNorm + SiLU fused into the tile load, bias, scale and residual in the epilogue), flash attention for the UNet (8 heads of 40, 80 and 160, 64 queries per block, no n x n matrix; at 1024x576 the first level has 9216 tokens), LayerNorm, GEGLU, concatenation with the ControlNet residual, a mat-vector kernel for the time embedding and the per-resnet projection. The VAE attention (one head of 512 over every pixel) computes S = Q K^T in blocks of rows (at most 64 MB), softmax, then S V with the same conv kernel.
- `vk/shaders/sd_*.comp` + `src/render/sdvk.c` (Vulkan, any GPU with Vulkan 1.2 and subgroups of at least 32, no cooperative matrix needed): the same operations in GLSL, F32 math with F16 weights. All memory is one big buffer ("arena", one allocation up to `maxStorageBufferRange`) seen as 32-bit words, with a small first-fit allocator; `sdcu.c` is shared and only the memory/launch wrappers differ. Rebuild the headers with `vk/shaders/sd_gen.sh`.
- Memory plan (`scu_plan`): UNet 1.64 GB + ControlNet 0.69 GB + activations 0.48 GB (1024x576) = 2.8 GB must fit the free VRAM; if not but the larger of UNet/ControlNet fits, the weights go into "streaming" mode (the reordered F16 copy stays in RAM and each pass uploads and frees: UNet and ControlNet are never resident together; costs about 0.9 s per step on CUDA), otherwise the CPU runs everything. A failure in the middle (allocation, launch) switches that call and the rest of the run to the CPU with the same math and a message; the VAE decoder frees the UNet first (it needs about 1.8 GB of buffers at 1024x576). `KATANA_STABLE_VRAM_MB=<n>` pretends only n MB are free (used to test streaming and the fallback).

**Equality with the CPU.** The GPU does F16 products (CUDA: also F16 activations at the matrix inputs, F32 accumulate; Vulkan: F32 activations) against the F32 CPU path, so results are close, not bit-identical. Measured at 1024x576, `--control` + `--init` (the same image, 576x320 upscaled), seed 3, 20 steps (`--strength 1.0`, so all 20 run), Euler with guidance 7.5, same noise generator, CPU = `KATANA_BACKEND=cpu`:

| output vs the CPU image | PSNR | max pixel diff (of 255) | mean diff |
|---|---|---|---|
| CUDA, 20 steps | 52.0 dB | 35 | 0.26 |
| Vulkan, 20 steps | 55.0 dB | 29 | 0.15 |
| CUDA, `--lcm` (4 steps) | 63.6 dB | 2 | 0.03 |
| Vulkan, `--lcm` (4 steps) | 67.5 dB | 1 | 0.01 |

Tolerance adopted: PSNR above 45 dB against the CPU image for 20 steps (the few pixels with a large difference are single-pixel flips of edges, the error does not accumulate visibly). Per component (`katana render stable-gpu-test <models/render>`, 256x192, one pass, random latent and context; fails above 1e-2 of the largest |value| or 3e-3 relative RMS): CUDA eps 6.4e-4 / 5.2e-4 (ControlNet + UNet), VAE decoder 4.5e-3 / 9e-4, encoder 2.1e-3 / 1.7e-3; Vulkan eps 2.3e-4 / 1.6e-4, decoder 2.4e-3 / 4.5e-4, encoder 1.4e-3 / 9e-4. The test skips (exit 0) without a GPU. `katana render selftest` and `tools/tooltest/render.sh` are unchanged in meaning and pass.

**Times** (RTX 3050 Laptop 4 GB, 8 CPU threads in use, 1024x576, ControlNet + init, whole command, models already in the page cache):

| | CPU | CUDA | Vulkan |
|---|---|---|---|
| one Euler step (2 x ControlNet + UNet) | 20 s | 1.1 s | 5.7 s |
| 20 steps, whole command | 718 s | 25 s | 118 s |
| `--lcm` (4 steps), whole command | 64 s (10 s per step) | 6 s (0.5 s per step) | 15 s (2.8 s per step) |
| `--lcm` first step includes the weight upload | | + 2 to 3 s the first time | |

On the CPU about 320 s of the 718 s are the control embedding and the VAE encoder (both now on the GPU: 2 s). CUDA with streaming (`KATANA_STABLE_VRAM_MB=2400`): 2.0 s per step. Not optimised yet: the CUDA conv kernel is one 128x128x32 tile with a single stage (no `cp.async` pipeline), the Vulkan kernels use no cooperative matrices (a coopmat conv/attention would close part of the 5x gap), GroupNorm statistics use only 32 blocks, CLIP is on the CPU. Limits: needs sides that are multiples of 64 (already required); a 4 GB card needs the agent/desktop (about 3.5 GB) closed for the GPU path, otherwise the engine says why and runs on the CPU; Windows is not tested (as with the FLUX CUDA path).

## Stable checkpoints (2026-11-24, branch feat-stable-interior)

Realistic Vision is a general photo model (mostly people). To try a checkpoint aimed at interiors, `katana render convert` now reads a Stable Diffusion 1.5 model in the diffusers layout and `katana render generate` can pick the checkpoint.

**Selection.** `--sd-model <name>` (or `KATANA_SD_MODEL=<name>`; the flag wins) loads `models/render/sd15-<name>.gguf`, or `sd15-<name>-lcm.gguf` with `--lcm`. Default: `realistic-vision`. The name is a file name (letters, digits, `-`, `_`), never a path; an unknown name lists the checkpoints that exist. ControlNet, canny, samplers and the GPU paths are the same for every checkpoint (same tensor names, shapes and types). The engine writes no domain text into the prompt, so a checkpoint is judged only by what the prompt and the view give it. Not changed: `sdbrief.c`, `sdspec.c`, the `Render` tool (they still look for the Realistic Vision file to decide whether Stable exists).

**Converting a diffusers checkpoint.**

```
katana render convert models/render models/render/sd15-interior.gguf - \
    --diffusers <folder with unet/ text_encoder/ vae/ tokenizer/ scheduler/> --name "<general.name>"
katana render convert models/render models/render/sd15-interior-lcm.gguf - --diffusers <folder> --name "..." \
    --lora models/render/lcm-lora-sdv1-5/pytorch_lora_weights.safetensors
```

`-` skips the ControlNet file (it is shared). The UNet, CLIP and VAE already have diffusers names, so nothing is renamed (CLIP loses the `text_model.` prefix, as in the original layout); the checkpoint's own VAE is used (the original layout uses `sd-vae-ft-mse`). Weights with 2+ dimensions go to F16 (VAE: F32), vectors to F32: the same scheme as `sd15-realistic-vision.gguf`. The LCM variant is made by the same route as `sd15-realistic-vision-lcm.gguf`: the LCM-LoRA is merged into the UNet weights while converting (278 layers). Checked: the interior GGUFs have the same 1130 tensor names, shapes and types and the same metadata keys as the Realistic Vision one, the tokenizer is identical, and converting Realistic Vision again by the old path still gives a byte-identical file (`cmp`); `katana render selftest` passes. About 4 s (plain) and 12 s (with the LCM-LoRA) on this machine.

**Candidate tested: `imagepipeline/InteriorDesign-Checkpoint`** (Hugging Face, fp32 diffusers, Dec 2023, "for modern house interiors"). Files downloaded to `/mnt/dados/render-ref/models-src/interiordesign/` (outside the repo), sha256 equal to the Hub's: unet 1,719,125,304 bytes `5e6aedda...`, text_encoder 246,144,152 `822b8a1b...`, vae 167,335,342 `a6dd4d90...`. Licence: `creativeml-openrail-m` in the model card (OpenRAIL-M: commercial use of the outputs allowed, use restrictions apply, the licence text must travel with redistributed weights). Limits of that statement: the card is a generic marketplace template (the example prompt is a cyberpunk portrait; no trigger words, no recommended negative, no training data, no author credit, "if you are the original author ... add credits"), so the origin is a re-upload of unknown lineage, probably a merge of SD 1.5 derivatives, and the licence tag is the uploader's own claim. It had 4 downloads when checked. Treat it as usable for a preview, and re-check the licence before depending on it for client work.
