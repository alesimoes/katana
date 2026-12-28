# 3D objects from one photo (module `trellis`)

Goal (owner, 2026-12-28): katana generates a textured 3D object (GLB, ready for our games and for FiveM) from one photo,
inside the engine, in C, with no Python and no external program. The model is TRELLIS.2-4B (Microsoft, MIT), in
`models/trellis2`.

**State: under construction. Nothing generates yet.** What exists is the weight converter and four parts of the pipeline
(image encoder, flow transformer dense and sparse, sampler, structure decoder), each one checked against an independent
numpy reference on tiny random models. No real weight has been run. See "What is done" and "What is missing".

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

### Shape and material decoders (not implemented)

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
- Shape output per voxel (7): dual vertex `1.5 * sigmoid(.) - 0.25` (position inside the voxel, margin 0.5), 3 flags
  (logit > 0: the edge along x, y, z crosses the surface), split weight `softplus(.)`.
- Mesh: each flagged edge makes one quad from the 4 voxels around it (offsets in `flexible_dual_grid.py`); a quad is dropped
  if one of the 4 voxels is empty; the diagonal is the one with the larger product of split weights. Vertex =
  `(coordinate + dual vertex) / resolution - 0.5`.
- Material output per voxel (6): base color (3), metallic, roughness, alpha, as `value * 0.5 + 0.5`.

### GLB output (not implemented)

The public code does this with three GPU libraries that we will not use; each step has to be written in C:
hole filling and cleanup, simplification to a triangle budget (quadric error), UV unwrap into an atlas, rasterizing the atlas
to find the 3D point of each texel, trilinear sampling of the material voxels at that point, inpainting of empty texels,
and writing the GLB (`src/studio/glb.c` already writes GLB).

## Dependencies outside `models/trellis2`

Decisions (owner, 2026-12-28): the image encoder was downloaded as a third-party GGUF conversion,
`models/dinov3/dino_f16.gguf` (607 MB, F16, made for another runtime; the DINOv3 license sits beside it, outside git;
its README says the source file is byte-identical to the official one). RMBG-2.0 will not be used: the input is a picture
with transparency or with a plain background. The structure decoder has not been authorized nor downloaded yet.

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
becomes `[dim][3*p*p]`. Tensors with 2+ dimensions and 65536+ values go to F16, the rest (and 3D convolutions that come in F32) to F32. Reuses the safetensors
reader (`app/convert.c`) and the GGUF writer (`app/ggufset.c`).

Parts, all on the CPU, reusing the GGUF reader (`render/sdgguf.c`), the weight products of FLUX (`fxd_lin`, with its
panel cache) and the packed product of `vision/tensor.c`:

| part | file | checked against numpy on a tiny random model |
| --- | --- | --- |
| image encoder | `tldino.c` | all tokens, 12x8 image, patch 4, 2 registers |
| flow transformer, dense | `tlflow.c` | step modulation, input embedding, after block 0, output |
| flow transformer, sparse, with glued input | `tlflow.c` | output |
| sampler (guidance interval + rescale) | `tlflow.c` | final sample after 4 steps (both branches taken) |
| structure decoder | `tlvox.c` | occupancy logits, 3^3 -> 6^3 |

Run: `tools/trellis/selftest.sh` (writes the tiny checkpoints with `tools/trellis/tiny_ref.py`, converts them with the real
converter, runs `katana trellis selftest`). The reference is written again in numpy from the architecture description,
in float64, and shares no code with katana. Result on 2026-12-28: see the commit message; tolerance 2e-4 of the largest
reference value.

## What is missing (in order)

1. Run the real weights. Needs the two downloads above. First check of each converted file: shapes (`tlf_open`,
   `tld_open` already refuse what does not fit), then one forward against a reference tensor of the real model. We have no
   such tensor: the tiny tests prove the C matches our reading of the architecture, not that the reading is right.
   The reading was reviewed against the public code (see "Review").
2. Image input: load the picture, alpha crop (bounding box of alpha > 0.8, square, multiply color by alpha), Lanczos resize.
3. Stage glue for the structure: noise -> `tl_sample` -> `tlv_ssdec` -> occupancy -> coordinates.
4. Attention on the card. `tl_attention` is the simple CPU version (one task per head and query). It is a reference, not a
   way to run 4096 tokens x 30 blocks x 12 steps x 2 (guidance), let alone the sparse stages with tens of thousands of tokens.
   The FLUX path already has blocked attention and linear products on Vulkan and CUDA (`fxvk.c`, `fxdit_cu.c`); the flow
   blocks here have the same shape of work (qkv product, rms, RoPE, attention, MLP) and should go through the same kernels.
   Also: the key/value products of the cross attention depend only on the image and can be computed once per stage.
5. Shape decoder: coordinate hash and neighbor table, ConvNeXt block, upsample block with predicted children, the
   `upsample` call used by the cascade, output heads, mesh extraction.
6. Material flow glue and material decoder (same blocks, children guided by the shape decoder).
7. GLB: cleanup, simplification, UV atlas, baking, inpainting, write.
8. Agent tool and module prompt, once it generates.
9. Background removal, if the owner wants photos without transparency.

Honest size of what is left: items 4, 5 and 7 are each bigger than everything done so far.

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
