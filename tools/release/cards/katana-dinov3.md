---
license: other
license_name: dinov3-license
license_link: LICENSE
base_model: facebook/dinov3-vitl16-pretrain-lvd1689m
pipeline_tag: image-feature-extraction
tags:
- gguf
- katana
- dinov3
- vision-encoder
---

# katana-dinov3

**Built with DINOv3.**

The DINOv3 ViT-L/16 (`lvd1689m`) image encoder in GGUF, 16 bits, as used by [katana](https://github.com/alesimoes/katana), an inference engine written from scratch in C, to read the photo in its image-to-3D pipeline ([katana-trellis2](https://huggingface.co/alesimoes/katana-trellis2)).

## Files

| File | What it is |
|---|---|
| `dino_f16.gguf` | the image encoder, F16 |
| `LICENSE` | the DINOv3 License, full text |

`dino_f16.gguf` is an **unmodified copy** of the file published in [LocalAI-io/dinov3-vitl16-pretrain-lvd1689m-GGUF](https://huggingface.co/LocalAI-io/dinov3-vitl16-pretrain-lvd1689m-GGUF), who made the conversion from Meta's [facebook/dinov3-vitl16-pretrain-lvd1689m](https://huggingface.co/facebook/dinov3-vitl16-pretrain-lvd1689m). According to them it is a format conversion only, without retraining. It is hosted here so that katana downloads a fixed revision.

## License

DINOv3 is made by Meta and distributed under the **DINOv3 License**; the full Agreement is in [`LICENSE`](LICENSE). By using or distributing these files you agree to it. Among other terms, anyone who passes the files or derivatives on must do so under the same Agreement and include a copy of it, publications must acknowledge the use of DINO Materials, and the use must respect trade controls and excludes military, weapons, nuclear and espionage purposes. Read the full text; this summary does not replace it.

This repository is not affiliated with or endorsed by Meta.

## Use with katana

```
katana pull dinov3
```

katana checks the size and the sha256 of the file against its built-in catalog.
