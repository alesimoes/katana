# katana asr: speech to text

`src/audio/` turns speech into text with time stamps, in C, on the CPU, with no external program or service. State on 2026-12-27: every stage is
checked against an independent float64 reference on tiny random models. **It has not been run with the real weights**: they are not on this machine,
because downloading them needs the owner's approval. So nothing is known yet about the quality of the text, and speed was not measured.

## Model

**Whisper large-v3-turbo** (32 encoder layers, 4 decoder layers, width 1280). Any multilingual Whisper checkpoint in the same format converts with the
same code, because all sizes and token numbers come from its files; `whisper-small` is the light option.

| Candidate | Licence | Portuguese | Weights | Why (not) |
|---|---|---|---|---|
| **Whisper large-v3-turbo** | MIT | yes | 1.62 GB | chosen: free licence, 100 languages, time stamps in the output itself, a plain transformer that reuses `src/vision/tensor.c`; only 4 decoder layers run per token |
| Whisper large-v3 | Apache-2.0 | yes | 3.09 GB | same code; 32 decoder layers per token |
| Whisper small | Apache-2.0 | yes | 0.97 GB | same code; the smaller encoder makes it the option for a weak machine |
| Parakeet TDT 0.6B v3 | CC-BY-4.0 | yes | 2.51 GB | a strong candidate for speed, 25 European languages; needs a Conformer encoder and a transducer decoder, neither of which katana has |
| Canary 1B v2 | CC-BY-4.0 | yes | 3.92 GB | Conformer too, larger |
| Qwen3-ASR 0.6B | Apache-2.0 | yes | 1.88 GB | time stamps need a second model |
| Cohere Transcribe 03-2026 | Apache-2.0 | yes | 4.13 GB | the download is gated behind an account |

Licences and sizes were read from the model pages on 2026-12-27. Published error rates were not compared for this table beyond one paper
([arXiv 2509.14128](https://arxiv.org/abs/2509.14128)), where on Portuguese FLEURS Whisper large-v3 (not turbo) has 3.72% and Parakeet v3 3.96%.

## Files to download

From `https://huggingface.co/openai/whisper-large-v3-turbo`, revision `41f01f3fe87f28c78e2fbf8b568835947dd65ed9`:

| File | Size (bytes) | sha256 |
|---|---|---|
| `model.safetensors` | 1,617,824,864 | `542566a422ae4f3fd23f1ba11add198fca01bbf82e66e6a2857b3f608b1eb9d1` |
| `config.json`, `generation_config.json`, `vocab.json` | about 1 MB together | small text files |

Light option, `openai/whisper-small`, revision `973afd24965f72e36ca33b3055d56a652f456b4d`: `model.safetensors`, 966,995,080 bytes, sha256
`1d7734884874f1a1513ed9aa760a4f8e97aaa02fd6d93a3a85d27b2ae9ca596b`, and the same three small files.

```
R=https://huggingface.co/openai/whisper-large-v3-turbo/resolve/41f01f3fe87f28c78e2fbf8b568835947dd65ed9
mkdir -p models/asr/turbo && cd models/asr/turbo
for f in config.json generation_config.json vocab.json model.safetensors; do curl -LO $R/$f; done
sha256sum model.safetensors          # compare with the table
cd - && ./katana asr convert models/asr/turbo models/asr/turbo.gguf
./katana asr run speech.wav --lang pt --format srt --out speech.srt
```

## Commands

- `katana asr run <audio.wav | -> [--lang pt] [--format text|times|srt|vtt|json] [--out file] [--model f.gguf] [--translate] [--context] [--no-fallback]`.
  Without `--lang` the language is detected in the first 30 s that have sound. `--context` feeds the previous text to each window (more coherent
  spelling, more prone to loops; off by default). The turbo model was not trained for `--translate`.
- `katana asr convert <checkpoint folder> [out.gguf]`: matrices in 16 bits, vectors and positions in 32; the written file is opened and checked.
- `katana asr selftest`: FFT, WAV formats, damaged WAV files, resampling. No model.
- `katana asr stages`: writes each stage for the oracle.

The model is `--model`, else `KATANA_ASR_MODEL`, else the first `.gguf` in `models/asr/`.

## How it works

1. `asr_wav.c`: WAV (PCM 8 to 32 bits, float, A-law, mu-law, any channel count) to mono, then a windowed-sinc resampler to 16 kHz.
2. `asr_mel.c`: 30 s window, 400-point FFT every 10 ms, 80 or 128 mel bands, log scale.
3. `asr_net.c`: two convolutions and the encoder give 1500 vectors per window; the decoder writes one token at a time with a cache.
4. `asr_text.c`: time tokens come in pairs and never go back. The next window starts at the last closed time, so a sentence cut at 30 s is heard again
   whole. A pass that loops or is improbable (mean log probability under -1) is repeated at temperatures 0.2 to 1.0; windows without speech are skipped.

## Interface for other modules (video)

The capability is the module `asr` (`src/modules/asr.c`, `docs/modules.md`): `katana module off asr` removes the tool and the command. Another
module that uses `src/audio/asr.h` declares `needs = "asr"`:

```c
char err[400]; Asr *a = asr_open(NULL, err, sizeof err);
AsrOpts o = { .lang = "pt", .t_off = clip_start, .on_seg = my_segment, .ud = me };
AsrResult r;
if (a && asr_run(a, pcm, n, 48000, &o, &r, err, sizeof err)) { /* r.seg[i].t0, .t1, .text */ asr_result_free(&r); }
asr_close(a);
```

Input is mono float PCM at any rate (`asr_mono` joins channels). `on_seg` receives each stretch as soon as it is ready and stops the run by
returning 0. One call at a time per `Asr`; `asr_run` uses the shared thread pool.

## Checks

`python3 tools/asrtest/oracle.py ./katana` builds tiny random models, converts them and compares samples, mel, encoder, decoder (with the cache and all
at once) and the final stretches, times and text with a numpy implementation written from the model's definition. `katana asr selftest` covers the rest.

## Limits

- Only WAV is read. MP3, AAC, Opus and the sound inside video files need a decoder; that belongs to the video module.
- CPU only and 16-bit weights only; no quantized speech model.
- Greedy decoding with retries: no beam search, no time per word, no speaker separation, no prompt with names to spell.
- The whole audio stays in memory: about 230 MB per hour at 16 kHz, plus the original samples while they are held by the caller.
- Whisper can invent text over music or noise. Digital silence is skipped before the model; there is no other voice detector.
- The agent tool `Transcribe` returns text only; subtitle files are written with `katana asr run --out`. The weights are not in the `katana pull` catalog.
