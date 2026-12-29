---
license: mit
base_model:
- microsoft/TRELLIS.2-4B
- microsoft/TRELLIS-image-large
pipeline_tag: image-to-3d
tags:
- gguf
- katana
- image-to-3d
---

# katana-trellis2

GGUF files of TRELLIS.2-4B for [katana](https://github.com/alesimoes/katana), an inference engine written from scratch in C: one photo in, a textured 3D object (GLB) out.

These are **format conversions only**. No retraining, no fine-tuning, no quantization below 16 bits: large tensors keep 16 bits (BF16 in the flow models, F16 in the decoders), small ones are stored in F32.

## Files

| File | What it is | Converted from |
|---|---|---|
| `ss_flow_img_dit_1_3B_64_bf16.gguf` | structure flow transformer | `microsoft/TRELLIS.2-4B` |
| `ss_dec_conv3d_16l8_fp16.gguf` | structure decoder | `microsoft/TRELLIS-image-large` |
| `slat_flow_img2shape_dit_1_3B_512_bf16.gguf` | shape flow transformer, 512 | `microsoft/TRELLIS.2-4B` |
| `shape_dec_next_dc_f16c32_fp16.gguf` | shape decoder | `microsoft/TRELLIS.2-4B` |
| `slat_flow_imgshape2tex_dit_1_3B_512_bf16.gguf` | material flow transformer, 512 | `microsoft/TRELLIS.2-4B` |
| `tex_dec_next_dc_f16c32_fp16.gguf` | material decoder | `microsoft/TRELLIS.2-4B` |

This is the set for the **512 mode**. The two flow models of the 1024 mode and the encoders of the original repository are not here.

The image encoder is a separate model with its own license: [katana-dinov3](https://huggingface.co/alesimoes/katana-dinov3).

## Upstream and license

- [microsoft/TRELLIS.2-4B](https://huggingface.co/microsoft/TRELLIS.2-4B), MIT. Paper: [Native and Compact Structured Latents for 3D Generation](https://arxiv.org/abs/2512.14692).
- [microsoft/TRELLIS-image-large](https://huggingface.co/microsoft/TRELLIS-image-large), MIT (only the structure decoder). Paper: [arXiv 2412.01506](https://arxiv.org/abs/2412.01506).

The converted files are distributed under the same license; the copyright notice and the full text are in [`LICENSE`](LICENSE). All credit for the models goes to their authors. This repository is not affiliated with or endorsed by Microsoft.

## Use with katana

```
katana pull trellis2
katana pull dinov3
katana trellis generate photo.png out/object --mode 512
```

katana checks the size and the sha256 of each file against its built-in catalog. The photo needs transparency or a plain background.

The files are plain GGUF, but tensor names and layouts follow katana, so do not expect them to load in other tools. The conversion was checked by generating objects and looking at them, not number by number against the original implementation.
