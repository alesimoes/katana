# 3D objects from one photo (module `trellis`)

Goal (owner, 2026-12-28): katana generates a textured 3D object (GLB, ready for our games and for FiveM) from one photo,
inside the engine, in C, with no Python and no external program. The model is TRELLIS.2-4B (Microsoft, MIT), in
`models/trellis2`.

**State: objects come out in the 512 mode (a crown from a photo, a chair from a drawn picture) and in the 1024 cascade (a figure; a sword in 128 s on the card, with a clean edge where the 512 mode left teeth).** Every stage up to a heavy mesh with one color per vertex is written
(`katana trellis generate`), and each part matches an independent numpy reference on tiny random models. With the real weights,
what has run is the image input, the image encoder, the structure flow (on the card, 22 network calls in 264 s) and, with an
invented structure (a sphere shell), every stage after it down to the GLB (572 s in the 512 mode). With the structure decoder on the machine (authorized
2026-12-28), one real photo ran end to end in the 512 mode and the object that came out is the object of the photo, looked at in
our own viewer (see "What ran with the real weights").

**Compared with the official code, real weights (2027-01-01).** One picture, 512 mode; the official PyTorch modules on the CPU,
given the same inputs katana had: image crop identical; image encoder identical (cosine 1.000000 on all 1029 tokens); first call
of the structure, shape and material flow networks within 2e-5 (relative error); structure decoder the same 1357 voxels; shape
decoder, with the same children chosen, within 5.4e-4 (100 of 1.6 million children on the threshold choose otherwise); material
decoder within 9e-5. Not compared numerically: the 1024 flow networks and the mesh, the sampler and the mesh being checked by
reading the official code. Faults seen in figures (closed eyes, merged arrows) are therefore in what the model gives at this size,
not in these networks.
See "What is done", "What ran with the real weights" and "What is missing".

## The pipeline (read from `pipeline.json`, the configs, the tensor shapes in the local files and the public code)

```
photo -> [background removal] -> crop to the object, black background
      -> image encoder (DINOv3 ViT-L/16) at 512 and at 1024  -> 1029 and 4101 tokens of 1024
      -> structure flow (dense 16^3 x 8 latent, 12 steps)    -> structure decoder (conv3d) -> occupancy 64^3 -> pooled to 32^3
      -> shape flow 512 (sparse tokens at 32^3, 32 channels) -> shape decoder, upsample only -> finer occupancy
      -> shape flow 1024 (sparse tokens at 64^3, up to 49152 tokens)
      -> shape decoder (sparse conv, 4 x 2x upsamples)       -> per voxel: dual vertex, 3 edge flags, split weight -> mesh
      -> material flow 1024 (noise + shape latent as input)  -> material decoder -> per voxel: base color, metallic, roughness, alpha
      -> mesh cleanup, simplification, UV unwrap, texture baking from the voxels -> GLB
```

Default mode is `1024_cascade`. The other modes (`512`, `1024`, `1536_cascade`) use the same parts.

### Files in `models/trellis2` (complete, 16.2 GB)

| file (`ckpts/`) | what | parameters | type |
| --- | --- | --- | --- |
| `ss_flow_img_dit_1_3B_64_bf16` | structure flow, dense 16^3, 8 channels | 1.29 B | BF16 |
| `slat_flow_img2shape_dit_1_3B_512_bf16` / `_1024_` | shape flow, 32 channels | 1.29 B each | BF16 |
| `slat_flow_imgshape2tex_dit_1_3B_512_bf16` / `_1024_` | material flow, 64 in (32 noise + 32 shape), 32 out | 1.29 B each | BF16 |
| `shape_dec_next_dc_f16c32_fp16` | shape decoder, output 7 per voxel | 474 M | F16 |
| `tex_dec_next_dc_f16c32_fp16` | material decoder, output 6 per voxel | 474 M | F16 |
| `shape_enc_...`, `tex_enc_...` | encoders (mesh -> latent) | 354 M each | F16 |

The two encoders are not used to generate from a photo (only to texture an existing mesh or to train).

### Flow transformer (all five flow models; `src/trellis/tlflow.c`)

Width 1536, 12 heads of 128, 30 blocks, MLP 8192 (`int(1536 * 5.3334)`), condition width 1024. One block:

```
mods = blocks.b.modulation + mod(t)                     # 6 vectors of 1536; mod(t) is shared by all blocks
h += gate_a * to_out(attn(rms(q), rms(k), v))           # input LN(h) * (1 + scale_a) + shift_a; q, k rotated by 3D RoPE
h += to_out(cross_attn(rms(q), rms(k), v))              # input LN(h) with gain and bias (norm2); k, v from the image tokens
h += gate_m * mlp(LN(h) * (1 + scale_m) + shift_m)      # GELU (tanh form)
```

- `rms(x) = x / max(|x|, 1e-12) * gamma[head] * sqrt(128)`, gamma is `[12][128]`.
- RoPE: 21 frequencies per axis, `1 / 10000^(j/21)`, angle = integer coordinate * frequency, complex pairs `(2k, 2k+1)`;
  3 * 21 = 63 pairs, the last pair is not rotated. Dense token `i` of the 16^3 grid has coordinates `(i/256, i/16%16, i%16)`.
- `mod(t) = adaLN(silu(mlp(sinusoidal(t, 256))))`, `t` in [0, 1000], sinusoidal = `[cos, sin]`.
- Output: `out_layer(LN(h))` with eps 1e-5 and no gain; the norms inside the blocks use 1e-6.
- "Sparse" is, with batch 1, just a token list with coordinates: same code as the dense case.

### Sampler (`tl_sample` in `tlflow.c`)

Euler over the flow, `t` from 1 to 0 in 12 steps, warped by `t' = r t / (1 + (r - 1) t)`. Classifier-free guidance only when
`lo <= t <= hi` (the empty condition is all zeros); with `rescale > 0` the guided `x0` gets the standard deviation of the
conditional `x0`, blended. `x0 = (1 - smin) x - (smin + (1 - smin) t) v`, `smin = 1e-5`.

| stage | steps | guidance | rescale | interval | r |
| --- | --- | --- | --- | --- | --- |
| structure | 12 | 7.5 | 0.7 | [0.6, 1.0] | 5.0 |
| shape | 12 | 7.5 | 0.5 | [0.6, 1.0] | 3.0 |
| material | 12 | 1.0 (off) | 0.0 | [0.6, 0.9] | 3.0 |

The shape and material latents are normalized per channel (`mean`, `std` of 32 values each, in `pipeline.json`):
the flow works on `(z - mean) / std`, the decoders get `z`.

### Image encoder (`src/trellis/tldino.c`)

DINOv3 ViT-L/16: 24 layers, width 1024, 16 heads of 64, MLP 4096, 4 register tokens, patch 16. Tokens: class, registers,
patches row by row. Layer: `x += lambda1 * o_proj(attn(q, k, v))` on `LN(x)`; `x += lambda2 * down(gelu(up(LN(x))))`; `k_proj`
has no bias; exact GELU. 2D RoPE on the patch tokens only: patch center in [-1, 1], 16 frequencies `1 / 100^(4j/64)`, angle =
`2 pi * coordinate * frequency`, the 32 angles (row, then column) repeated on both halves, rotation pairs `i` with `i + 32`.
The pipeline does not use the trained final norm: it normalizes every token with no gain (eps 1e-5) and feeds all of them
(class and registers included) to the cross attention. Input: resize (Lanczos) to 512 or 1024, `/255`, ImageNet mean and deviation.

### Structure decoder (`src/trellis/tlvox.c`)

`ss_dec_conv3d_16l8_fp16` from TRELLIS-image-large: dense 3D convolutions, channels 512, 128, 32; 16^3 x 8 -> 64^3 logits.
Occupied = logit > 0; for the 512 stage the 64^3 grid is max-pooled 2x to 32^3. Resnet = channel layer norm, SiLU, conv, twice;
upsample = conv to 8x channels and 2x2x2 rearrangement.

### Shape and material decoders (`src/trellis/tlshape.c`)

Sparse U-Net decoder, channels 1024, 512, 256, 128, 64 with 4, 16, 8, 4, 0 ConvNeXt blocks and 4 upsample blocks:

- ConvNeXt block: `x + mlp(LN(conv3x3x3(x)))`, MLP 4x with SiLU.
- Upsample block (`SparseResBlockC2S3d`): `to_subdiv` (linear to 8 logits) says which of the 8 children of each voxel exist;
  `conv1` goes to 8x channels and the channels become the children. The order is NOT the one of the structure decoder: child `k`
  takes channels `k*C + c` (child first, `C` = channels after the split) and sits at `(2x + k%2, 2y + k/2%2, 2z + k/4)` (x is the
  fastest). The skip splits the input the same way and then repeats each channel (`repeat_interleave`). Order inside the block:
  `to_subdiv(x)`; norm1 (with gain and bias), SiLU, conv1, split; norm2 (no gain), SiLU, conv2; plus the skip. The material decoder does not predict children: it reuses the ones the shape decoder predicted.
- Norms inside the blocks use eps 1e-6 (`tlv_norm_silu` uses 1e-5, right only for the structure decoder); before `output_layer`
  there is a norm with no gain, eps 1e-5.
- Sparse convolution is "submanifold": output only on occupied voxels, missing neighbors count as zero. Weight
  `[out][3][3][3][in]`; neighbor `v = (a*3 + b)*3 + c` is the offset `(a-1, b-1, c-1)` on `(x, y, z)` (read in the public
  kernel). `tlv_conv` already takes a neighbor table, so the sparse case only needs the table (a hash of the coordinates).
- Shape output per voxel (7): dual vertex `2 * sigmoid(.) - 0.5` (`(1 + 2 margin) sigmoid - margin`, margin 0.5: the vertex may
  sit up to half a voxel outside its own voxel; an earlier version of this page had 1.5 and 0.25, which was wrong), 3 flags
  (logit > 0: the edge along x, y, z crosses the surface), split weight `softplus(.)`.
- Mesh: each flagged edge makes one quad from the 4 voxels around it (offsets in `flexible_dual_grid.py`); a quad is dropped
  if one of the 4 voxels is empty; the diagonal is the one with the larger product of split weights. Vertex =
  `(coordinate + dual vertex) / resolution - 0.5`.
- Material output per voxel (6): base color (3), metallic, roughness, alpha, as `value * 0.5 + 0.5`.

### GLB output

`generate` writes `<prefix>.glb`: the heavy mesh (hundreds of thousands of triangles, holes, no UV) with `COLOR_0` (base color and
alpha of the voxel of each vertex) and two custom attributes, `_METALLIC` and `_ROUGHNESS`. It is the input of the finishing step,
not a game asset. The finishing (cleanup, reduction, UV, baked textures, copies for distance, collision) is `katana studio finish`
(`docs/studio/finish.md`), which reads the three attributes and bakes them into the textures. `COLOR_0` has 16 bits, because linear
color in 8 bits shows bands in the dark. `katana studio make-object` runs the whole chain from a sentence or a photo
(`docs/studio/make-object.md`).

`generate --resume` keeps the structure, the shape latent and the material latent in `<prefix>.coords.bin`, `.shape.bin` and
`.material.bin`, and a second call uses what is there; the caller must delete them when the photo changes. `--no-obj` skips the OBJ.

`katana pull trellis2` and `katana pull dinov3` download the converted weights of the 512 mode and the image encoder (sha256 checked).
The default 1024 mode needs two more flow models, which are not in the catalog: use `--mode 512`.

## Dependencies outside `models/trellis2`

Decisions (owner, 2026-12-28): the image encoder was downloaded as a third-party GGUF conversion,
`models/dinov3/dino_f16.gguf` (607 MB, F16, made for another runtime; the DINOv3 license sits beside it, outside git;
its README says the source file is byte-identical to the official one). RMBG-2.0 will not be used: the input is a picture
with transparency or with a plain background. The structure decoder was authorized and downloaded on 2026-12-28.

| what | repository | license | accept needed | size | needed? |
| --- | --- | --- | --- | --- | --- |
| image encoder | `facebook/dinov3-vitl16-pretrain-lvd1689m` (`model.safetensors`, `config.json`) | DINOv3 License (Meta's own; commercial use allowed, with conditions) | yes: gated, manual approval of a form on the site | 1.21 GB | yes, no substitute: the flow models were trained on these tokens |
| structure decoder | `microsoft/TRELLIS-image-large` (`ckpts/ss_dec_conv3d_16l8_fp16.safetensors` and `.json`) | MIT | no | 148 MB | yes |
| background removal (what `pipeline.json` names) | `briaai/RMBG-2.0` | CC BY-NC 4.0 (non-commercial; commercial use needs a paid agreement) | yes: gated, automatic | 885 MB | no: only for photos without transparency |
| background removal (free alternative, same architecture family) | `ZhengPeng7/BiRefNet` | MIT | no | 444 MB | optional |

Notes:
- RMBG-2.0 is non-commercial, which does not fit a tool whose output goes into games we publish. The free BiRefNet is the
  candidate. Either one is a large separate model (Swin-L backbone plus a decoder) and a whole new architecture to write in C.
  The pipeline skips it when the picture already has transparency, so the first version can require a PNG with alpha.
- Code libraries used by the public pipeline and replaced by our own C (no download, no license issue since we write the
  code from the description): sparse convolution (FlexGEMM), mesh from voxels (o-voxel), mesh cleanup / simplification / UV
  (CuMesh), rasterization for baking (nvdiffrast), inpainting (OpenCV).

## What is done

`katana trellis convert <file.safetensors> <out.gguf>` (`src/trellis/tlconvert.c`): converts any checkpoint of the pipeline;
the type comes from the JSON beside it. 3D convolution weights become `[out][27][in]`; the image encoder patch weight
becomes `[dim][3*p*p]`. Tensors with 2+ dimensions and 65536+ values stay in 16 bits: BF16 as in the source for the flow models
(the products on the card read BF16; nothing is converted, so the question of values above 65504 does not arise there), F16 for
the others; the rest (and 3D convolutions that come in F32) in F32. `generate` and `structure` convert what they need on first
use into `models/trellis2/gguf/`.

| part | file | checked against numpy on a tiny random model |
| --- | --- | --- |
| image encoder | `tldino.c` | all tokens, 12x8 image, patch 4, 2 registers |
| flow transformer, dense | `tlflow.c` | step modulation, input embedding, after block 0, output |
| flow transformer, sparse, with glued input | `tlflow.c` | output |
| sampler (guidance interval + rescale) | `tlflow.c` | final sample after 12 steps (both branches taken) |
| structure decoder | `tlvox.c` | occupancy logits, 3^3 -> 6^3 |
| sparse decoder (shape) | `tlshape.c` | final coordinates and the 7 values, 23 voxels -> 219 through two upsamples; coordinates only after one upsample (the cascade call) |
| sparse decoder (material, children guided by the shape) | `tlshape.c` | the 6 values |
| mesh from the dual grid | `tlshape.c` | vertices and triangle indices |

Run: `tools/trellis/selftest.sh`. The reference (`tools/trellis/tiny_ref.py`) is written again in numpy from the architecture
description, in float64, and shares no code with katana; tolerance 2e-4 of the largest reference value.

Not covered by a reference: the image input (`tlimage.c`: alpha crop, plain background, Lanczos; written from the public code,
looked at by eye, not compared pixel by pixel with the reference resize), the stage glue (`tlgen.c`) and the card path
(compared with the CPU path, below).

Image input (`tlimage.c`): PNG, WebP or JPEG. With transparency, the public recipe (reduce to 1024, box of alpha > 0.8, square
crop, color times alpha, Lanczos to 512 / 1024). Without transparency only a plain background works: its color is the median of
the border, the background is what is reached from the border through similar pixels, and a picture whose border is not one
color is refused with a message.

On the card (`tlflow_cu.c`, CUDA): the image encoder and the flow transformer run there whole. The residual stream is created on the
card and stays there; per network call only the input, the step vectors and the output travel (and the weights that do not fit in
VRAM, layer by layer). Products: `gemm_bf16` for the flow, `gemm_f16` (new, same emitter) for the encoder, whose file is F16. The rest
of the block is in `tools/cuda/tlkern.cu`: layer norm, bias, rms and RoPE per head (both pairings), GELU (both forms), a narrow F32
product for the ends of the network, and an attention kernel of N queries against M keys with heads of 64 or 128 that writes over its
own queries. Those kernels are compiled to PTX by clang (`tools/cuda/gen.sh tlkern`, any LLVM with the nvptx64 target; no SDK, no
NVRTC); the PTX is in the repository, so building katana needs neither. Activations: 28 KB per token in VRAM for the 1536-wide flow
(residual F32, Q K V in two F16 halves). The CPU is the fallback: no NVIDIA card, `KATANA_TRELLIS_GPU=0`, or a failed call.
`KATANA_CUDA_PREC=fast` uses plain F16 products: about twice as fast, but
the flow then differs from the CPU by 1e-2, so it is not the default. `katana trellis gpucheck` compares card and CPU: `gpucheck <tokens> <condition tokens>`
for the flow, `gpucheck image <photo> [512|1024]` for the encoder.
On cards without CUDA (`tlflow_vk.c`, Vulkan, 2026-12-30): the same two networks whole on the card over the `kvk` layer, with the same
design: the residual stream is created on the card and only the input, the step vectors and the output travel. CUDA is still tried
first; this path enters when there is no CUDA (or with `KATANA_BACKEND=vulkan`, which turns CUDA off), and the CPU is the reserve of
both. Products: the cooperative-matrix kernel of the engine (`vk/shaders/mm.comp`) in variants of its own (`tlfv_mm*`): F32 activation
in two fp16 halves, the 16-bit weight exact in one, BF16 (`WT=6`, flow) and a new raw F16 type (`WT=7`, encoder); on a card without
cooperative matrices the blocked-register variants of the same kernel are used (`KATANA_VK_FORCE_TILED=1` forces them). Weights go up
as they are in the GGUF, only interleaved by 32 rows, and stay resident while they fit in 92% of the VRAM budget the driver reports
(`KATANA_TRELLIS_VRAM_MB` caps it); the rest is sent at each use into two streaming slots. The rest of the block is in
`vk/shaders/tlfv_*.comp`: layer norm written already transposed for the product, bias + rms + RoPE per head in both pairings, bias +
GELU in both forms (erf by Abramowitz-Stegun 7.1.26), the gated sum into the residual, the narrow F32 product of the two ends and an
attention of N queries against M keys for heads of 64 or 128 that writes over its own queries (online softmax, 24.8 KB of shared
memory, so it fits the 32 KB minimum of the specification). All activations are F32: 24.6 KB per token for the 1536-wide flow. A
BF16 weight of 65536 or more does not fit the fp16 tile and sends the call to the CPU (none in these files). What is not done: the
attention is a plain F32 tile kernel (0.9 TFLOP/s against 3.2 of the products on the RTX 3050), so it is what makes this path 1.3 to
3.3 times slower than CUDA; and the path was only run on this NVIDIA card, never on a card of another maker.
On the card (`tlflow_cu.c`, CUDA only): the weight products and the attention of the flow transformer go through the kernels FLUX
already has (`gemm_bf16`, `attn`/`attnx` of `render/fxdit_cu.c`), with no new kernel: there is no CUDA compiler on this machine,
so a new kernel could not be built. The attention kernel was written for heads of 128 in rows of 3072; the flow also has heads of
128, so its 12 heads are laid in the first 1536 columns. The kernel only knows n queries against n keys, so the cross attention
runs in groups of m queries against the m image tokens. Norms, rms, RoPE, GELU and sums stay on the CPU, and the activations go
to the card and back at each product (95 of the 165 s spent on the card in the structure stage were this transfer).

Decoders on the card (`tlshape_cu.c`, CUDA; the Vulkan path is below; 2026-12-30): the 3x3x3 convolutions of the three decoders (structure, shape,
material) and the MLP of the ConvNeXt blocks. One new kernel, `tl_gather`, written by hand in PTX (30 lines, no tensor cores):
it copies the 27 neighbors of each voxel from the activations into a row of `27 * channels` values, zero where the neighbor does
not exist. The product of those rows with the weight is the `sconv` kernel Stable Diffusion already has, called with a 1x1
kernel (then it is a plain matrix product with an F16 weight `[out][K]`, which is how the GGUF stores it, a bias and an optional
SiLU on the input). For a ConvNeXt block the same rows go on, without leaving the card, through `lnorm`, `mlp.0` and SiLU +
`mlp.2` (`sconv` again). The activations and the neighbor table stay whole in the VRAM during one convolution and the gathered
rows are made in blocks (up to 768 MB); when the activations do not fit, the neighbors are gathered on the CPU and the rows are
uploaded block by block (the product stays on the card); only when not even 128 rows fit does the call give up and Vulkan, or
else the CPU, does that convolution. Input and output of each call live on the host. Still on the CPU: the loose norms, the neighbor table (hash),
the split into children, the small products (`from_latent`, `to_subdiv`, `output_layer`) and the mesh. `sconv` turns the input
into F16 when it loads a tile, so an input above 60000 leaves CUDA (Vulkan has an F32 product for it). `KATANA_TRELLIS_GPU=0` turns it off,
`KATANA_TRELLIS_VRAM_MB` caps the VRAM it plans with (to test the blocks). `katana trellis deccheck <prefix>` runs the decoders
on the card and on the CPU with the latents `generate --resume` keeps and prints times and the largest difference.

Decoders on the card without CUDA (`tlshape_vk.c`, Vulkan; 2026-12-30): the same work, for AMD, Intel and NVIDIA cards. The order is
CUDA, then Vulkan (also for a convolution CUDA had no memory for), then the CPU; `KATANA_BACKEND=vulkan` skips CUDA. The product
(`vk/shaders/tlsv_mm.comp`) reads the 27 neighbors straight from the activations while it fills its tile, so the gathered rows never
exist in memory. It has two forms: 16x16x16 cooperative matrix (input rounded to F16, sum in F32) when the card has it, and plain F32
with no extension, for any other card, for inputs above 60000 and for outputs that are not a multiple of 64
(`KATANA_VK_FORCE_TILED=1` forces it). `tlsv_ln.comp` is the norm of the block. When the activations do not fit, each block of rows takes only
the voxels its rows name, with the neighbor table renumbered; when the weight of a loose convolution does not fit, it is cut into
ranges of output channels. Each submission carries at most 4e10 operations, so a slow card does not hit the system's time limit. A
Vulkan driver that runs on the CPU (llvmpipe) is refused. Headers: `sh vk/shaders/tlsv_gen.sh`. What stays on the CPU is the same as with CUDA.

## What ran with the real weights (2026-12-28, RTX 3050 4 GB, 4 threads; not a benchmark)

| what | result |
| --- | --- |
| `katana trellis check dino models/dinov3/dino_f16.gguf` | header fits: 1024, 16 heads of 64, 24 layers, MLP 4096, 4 registers, patch 16 |
| image input, two public example pictures (WebP with alpha) | crops of 704 and 536, look right |
| image encoder at 512 | 1029 tokens in 7.7 s on the CPU; finite, each token normalized; min -29, max 25 after the final norm, not explained and not compared with anything |
| `katana trellis gpucheck 512 320` (structure flow, random input, card against CPU) | largest difference / largest value 9.9e-5 |
| structure stage, 12 steps | 22 network calls of 4096 tokens, 11 to 12 s each, 264 s; weights resident on the card (2.4 GB); latent finite, deviation 0.56 |

| `katana trellis generate <photo> <prefix> --mode 512 --structure sphere` (invented structure: a sphere shell of 2728 voxels) | all stages after the structure ran: shape flow 21 calls in 234 s, shape decoder 75 s (CPU), 1.29 M voxels at 512, mesh of 1.29 M vertices and 2.84 M triangles, material flow 12 calls in 146 s, material decoder 84 s (CPU), GLB of 65 MB; 572 s in all |

**Whole networks on the card (2026-12-30, same machine, other jobs running at the same time, so the CPU times are high):**

| what | before | now | largest difference card / CPU, over the largest value |
| --- | --- | --- | --- |
| image encoder at 512 (1029 tokens) | 12.9 s (CPU; 7.7 s on a quiet machine) | 0.26 s, 0.6 s with the upload of the weights | 1.9e-6 |
| image encoder at 1024 (4101 tokens) | 378 s (CPU) | 1.34 s | 1.7e-5 |
| flow, 512 tokens, 320 of condition | 12.4 s (CPU) | 0.38 s | 9.3e-5 |
| flow, 4096 tokens, 1029 of condition | 14 to 28 s (products on the card, the rest on the CPU; 11 to 12 s on a quiet machine) | 3.1 to 4.5 s | not run on the CPU at this size |
| `structure`, 3 steps (6 network calls), photo to occupancy | 162 s | 32 s | against the previous version: same occupied voxels |
| `generate --mode 512 --structure sphere`, 12 steps | 572 s (shape flow 234 s, material flow 146 s) | 296 s (57 s and 29 s; 208 s are the two sparse decoders, on the CPU) | mesh with the same size as before (1.29 M vertices, 2.84 M triangles) |
| flow at the limit of the 1024 mode, 49152 tokens, 4101 of condition, random input | not run | 189 s per call, it fits in 4 GB | not compared |

**The same networks through Vulkan with CUDA turned off (`KATANA_BACKEND=vulkan`, 2026-12-30, same machine and card, CPU at 88 to 95 C with other jobs running; one run each):**

| what | Vulkan | CUDA, same session | CPU, same session | largest difference Vulkan / CPU over the largest value (CUDA / CPU) |
| --- | --- | --- | --- | --- |
| image encoder at 512 (1029 tokens), `gpucheck image` | 0.32 s (0.66 s with the upload of the weights) | 0.18 s | 4.9 to 5.2 s | 1.9e-5 (2.4e-6) |
| image encoder at 1024 (4101 tokens) | 3.0 s | 0.94 s | 139 to 142 s | 1.9e-5 (2.8e-5) |
| flow, 512 tokens, 320 of condition, `gpucheck 512 320` | 0.36 to 0.38 s (1.2 to 3.0 s the first call, with the weights) | 0.27 s | 5.0 s | 3.2e-4, norm 1.1e-4 (9.3e-5, norm 3.0e-5) |
| flow, 4096 tokens, 1029 of condition, card only | 6.4 s | 2.8 s | not run | same mean, deviation, min and max of the output to 4 digits |
| the same with `KATANA_TRELLIS_VRAM_MB=1500`, 512 tokens | 0.60 s, 1.2 GB of weights resident and 1.2 GB streamed per call | - | - | same output statistics |
| the same without cooperative matrices (`KATANA_VK_FORCE_TILED=1`), 512 tokens | 1.35 s | - | - | same output statistics |
| `structure`, 3 steps (6 network calls of 4096 tokens), photo of a chair to occupancy | 42 s (6.4 s per call; the decoder on the CPU, 2.4 s) | 19 s (2.9 s per call) | not run | 2721 occupied voxels at 64^3 against 2722 with CUDA (814 / 815 at 32^3) |

Of the 6.4 s of a 4096-token call, 63% is the attention (profile with `KATANA_TRELLIS_PROF=1`: products of q k v 0.5 s, self attention
3.4 s, output and cross products 0.6 s, cross attention 0.9 s, MLP 1.4 s per call). The flow differs from the CPU three times more
than the CUDA path does; which part does it was not found (the tolerance of `gpucheck` is 2e-3). The 1024 encoder and the forced
variants ran before the weight half of the product was dropped, which made the 512-token flow go from 0.49 to 0.36 s. Not run: the
shape and material stages, `generate` whole, the 49152-token limit and any card that is not this one.

About the run of 2026-12-28 with the sphere: it is a smoke test, not an object. The mesh is a shell around the invented sphere (radius 0.31 to 0.35), edges
| `katana trellis deccheck <prefix>` (2026-12-30; the three decoders with the kept latents of a chair, 1568 voxels at 32^3 -> 628 thousand at 512, card against CPU in the same process, three runs; the CPU was at 93 to 96 C and other jobs were compiling, so the CPU times are not clean) | shape decoder 3.0 s on the card (4.0 and 4.4 s in the runs with the VRAM capped), 15.8 to 34.5 s on the CPU; material decoder 2.9 s, against 15.9 to 33.2 s; structure decoder 2.2 to 3.1 s (with the one-time kernel compile), against 2.3 to 6.0 s. Of the 3.0 s, 2.2 s are the 40 convolutions on the card (0.6 s of it moving activations, 2.8 TFLOP/s), the rest is the CPU part. Shape, same children: largest difference 0.082 of a largest value of 104 (7.9e-4), rms error 3.0e-4 of the rms value. Material, same children: largest difference 1.0e-3 of 1.0, rms 7.4e-5. Structure logits: 0.096 of 202 (4.8e-4); 1 of 6953 occupied voxels changes side. Left alone, the card gave 628180 fine voxels and the CPU 628206: a child logit near zero changes sign in 26 of 628 thousand. With `KATANA_TRELLIS_VRAM_MB=700` everything ran in smaller blocks with the same numbers; with 300, one convolution did not fit and went to the CPU, one had its neighbors gathered on the CPU, and the differences stayed the same size |
| the same `deccheck` through Vulkan (2026-12-30, one run each unless noted, other jobs on the machine, CPU hot; CPU 15.3 to 18.0 s for each of the two sparse decoders) | RTX 3050, cooperative matrix: shape 2.8 s, material 2.8 s (CUDA in the same session: 3.1 and 3.0 s); same children: shape 5.3e-4 of the largest value (rms 3.0e-4), material 8.9e-4 (rms 7.4e-5); left alone 628198 voxels against 628206. RTX 3050, F32 form (two runs): 4.2 to 4.8 s each, shape 3.2e-6 (rms 1.6e-6), material 5.9e-6. Structure: 0.7 to 0.9 s (2.4 s in the first run) against 2.4 to 2.7 s, no occupied voxel changes side. `KATANA_TRELLIS_VRAM_MB=300`: 3.1 and 3.0 s, 78 blocks for 40 convolutions, all on the card, same numbers. Intel UHD (integrated, no cooperative matrix, F32 form): same 628206 voxels as the CPU, shape 3.3e-6, material 6.2e-6, but it is slower than this CPU: structure 4.2 s against 2.7 s, shape 28.2 against 16.5 s, material 27.0 against 16.6 s. No AMD card was tested |

About the sphere run: it is a smoke test, not an object. The mesh is a shell around the invented sphere (radius 0.31 to 0.35), edges
about one voxel long, 86% of the edges with exactly two faces (5% open, 9% with more than two); the material is inside [0, 1.06] and
its mean color is a bronze close to the object of the photo. That says the stages connect and give finite, plausible numbers; it
does not say they are right. Nobody looked at a rendering of it.

First real object (2026-12-28): `katana trellis generate <photo> <prefix> --mode 512 --seed 42` on a public example picture (a
crown with purple stones, WebP with transparency). Structure: 12020 occupied voxels of 64^3, 2586 at 32^3, drawn as projections:
a ring with the points of the crown. Mesh: 1.23 M vertices, 2.69 M triangles, 1.00 x 0.63 x 1.00 m; the six views drawn by the
studio viewer (`katana studio part sheet`) show the crown of the photo, filigree open, stones purple, metal gold. The run took
1058 s the first time (structure 505 s, shape flow 237 s, shape decoder 74 s, material flow 129 s, material decoder 92 s) and
1606 s the second, with the machine shared with other jobs; neither is a measurement. Two faults were found by looking and fixed
in the GLB writer: the object came out lying down (the model is z up, glTF is y up) and too pale (the color is sRGB and COLOR_0
is linear). One object, one seed, judged by eye: it says the chain is not grossly wrong, not that every number is right.
`generate` computes the image tokens twice (once inside the structure stage), about 15 s wasted.

## What is missing (in order)

1. More objects in the 1024 cascade (the default mode): two have run.
2. A reference tensor of the real model (one run of the public pipeline anywhere), to compare stage by stage.
3. Speed: at the 49152-token limit the attention, which grows with the square of the tokens, is nearly all of the 189 s per call. The
   sparse decoders are separate work.
4. Cards without CUDA (Vulkan): the image encoder and the flow run on them (`tlflow_vk.c`, above). Missing there: an attention
   kernel on the cooperative matrices (the plain one is 63% of a 4096-token call and nearly all of a 49152-token one), a run on an AMD
   card, and the whole `generate` through Vulkan. The decoders also run on Vulkan (`tlshape_vk.c`).
3. Speed and memory of the sparse stages. Attention grows with the square of the tokens: the 1024 stage allows up to 49152 and
   its activations for the attention kernel alone take about 2.7 GB in the current layout. The residual stream should stay on
   the card (as in FLUX) instead of travelling at each product, the cross attention keys and values can be computed once per
   stage. In the sparse decoders the activations still go to the card and back at each convolution.
4. The image encoder at 1024 on the CPU uses the simple attention (heads of 64 do not fit the card kernel).
5. Thin open objects (filigree) lose their shape in the finish.
7. Background removal for photos without transparency and without a plain background, if the owner wants it.

## Review (2026-12-28)

Every point below was read again in the public code (TRELLIS.2, its sparse convolution library, the DINOv3 model code) and against
the tensor shapes of the flow checkpoints in `models/trellis2` and of the published structure decoder, by someone who did not write
the C. No real weight was run.

Not checked: the header of `models/dinov3/dino_f16.gguf` (shapes and `trellis2.dino.*` keys), and the values of the BF16 weights. BF16 to
F16 is exact between 2^-17 and 65504; smaller values lose at most 2^-25, larger ones would become infinite.

Confirmed: modulation order, q/k/v and k/v order, `[cos, sin]` and `t * 1000`, RoPE frequencies and unrotated remainder, `rms`,
the norm epsilons, GELU forms, noise before the shape latent in the glued input; the image encoder's coordinates, frequencies, rotation
pairs, unrotated prefix and final norm; the structure decoder's layer order and 2x2x2 rearrangement; neighbor order
`k = (a*3 + b)*3 + c` in both weight layouts (the sparse kernel walks x, y, z with z fastest).

Fixed:

- Sampler: the guidance limits were compared in float32. With 12 steps and `r = 3` (shape and material) `t` is exactly 0.6 at step 9,
  and 0.6 in float32 is above 0.6, so that step ran without guidance. The limits now have a 1e-6 margin, and the test uses the
  pipeline's 12 steps so that `t` falls on both limits.
- Converter: `input_layer` of the structure decoder is F32 in the source and was being reduced to F16; F32 convolutions stay F32.
- Selftest: a NaN could pass (the build uses `-ffast-math`); now it is tested by its bits. The tiny models were so small that every
  weight stayed F32 and every source was F16; they now go through F16 weights and BF16 sources, as the real files do.

Notes:

- The standard deviation of the guided `x0` divides by `n` in the public sparse code and by `n - 1` in the dense one; only the ratio
  is used, so both give the same result.
- Image input: before the crop the public code reduces the picture to at most 1024 on the long side (Lanczos); the crop is
  `center -/+ size/2` with `size = max(x1 - x0, y1 - y0)` and may leave the picture (filled with zeros); the product by alpha is
  truncated to 8 bits before the resize to 512 or 1024. An RGBA picture with alpha 255 everywhere counts as having no transparency.
- `tools/trellis/tiny_ref.py` is independent as code (no katana call, no shared loop, other formulations of convolution, patches and
  rearrangement) but not as a reading: the same author read the public code for both. This review covers that gap by reading, not
  by running the public code. A reference tensor of the real model is still missing.
