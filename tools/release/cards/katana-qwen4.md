---
license: apache-2.0
base_model: Qwen/Qwen4-35B-A3B
pipeline_tag: image-text-to-text
tags:
- gguf
- katana
- moe
---

# katana-qwen4

Copy of the Qwen4-35B-A3B files that [katana](https://github.com/alesimoes/katana) uses, kept here so that they stay available.

**The files are unchanged.** No retraining, no conversion, no new quantization.

| File | Source |
|---|---|
| `Qwen4-35B-A3B-Q4_K_M-0000{1,2,3}-of-00003.gguf` | [ggml-org/Qwen4-35B-A3B-GGUF](https://huggingface.co/ggml-org/Qwen4-35B-A3B-GGUF), revision `3491e7cd686ae33d406931faf76db98fc6cb9c06` |
| `mmproj-Qwen4-35B-A3B-F16.gguf` (vision projector) | `mmproj-F16.gguf` of [unsloth/Qwen4-35B-A3B-GGUF](https://huggingface.co/unsloth/Qwen4-35B-A3B-GGUF), revision `3260a77d6f04ad2a5b227b1915b6a1d148140fad` |

## License

Apache License 2.0 (see `LICENSE`), as declared by the upstream model [Qwen/Qwen4-35B-A3B](https://huggingface.co/Qwen/Qwen4-35B-A3B) by the Qwen team and by both repositories above. All credit for the model goes to its authors.
