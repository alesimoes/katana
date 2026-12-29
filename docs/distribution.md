# Distribution

How the converted model files and the Linux binary are published. The GitHub repository and the two Hugging Face repos `alesimoes/katana-embeddinggemma` and `alesimoes/katana-flux2-klein` are public (checked on 2026-12-07: HTTP 200 without a token). There is no binary release yet. The scripts in `tools/release/` only act when the owner runs them. Nothing here was measured.

`katana pull`, `setup` and `update` are checked by `tools/tooltest/distrib.sh` with substitutes (a stand-in `curl`, `file://` sources, sparse files in place of the models, a stand-in source folder); with `KATANA_TEST_MODELS` it also does one complete, resumed and sha256-checked pull of the embedder from a local copy. No download from Hugging Face is part of it. `install` and `adopt` are in `tools/tooltest/launch.sh`.

## What is hosted where

| Artifact | Where | Source in this repo |
|---|---|---|
| FLUX.2 [klein] 4B in GGUF (3 files, about 9.2 GB) | Hugging Face model repo `<owner>/katana-flux2-klein` | `tools/release/cards/katana-flux2-klein.md` |
| EmbeddingGemma 2 Q8_0 (about 0.3 GB) | `<owner>/katana-embeddinggemma` | `tools/release/cards/katana-embeddinggemma.md` |
| TRELLIS.2 4B in GGUF, 512 mode (6 files, 9.8 GB) | `<owner>/katana-trellis2` (public, 2026-12-29) | `tools/release/cards/katana-trellis2.md`, `licenses/trellis2.txt` |
| DINOv3 ViT-L/16 F16 (0.6 GB), unmodified copy of a third-party conversion | `<owner>/katana-dinov3` (public, 2026-12-29) | `tools/release/cards/katana-dinov3.md`, `licenses/dinov3.txt` |
| Stable Diffusion 1.5 render files (3 files, about 5.3 GB) | `<owner>/katana-sd15`, **not publishable yet** (license BLOCKED) | none |
| Linux x86_64 binary, engine only | GitHub release asset `katana-linux-x86_64.tar.gz` | `tools/release/package-linux.sh` |
| Installers with the desktop app: Windows `.exe`, Linux `.tar.gz` and AppImage | artifacts of the workflow `pacotes`, to attach to a release | `desktop-qt/packaging/`, [setup.md](setup.md) |

The upload script creates repos private; `--public` is an explicit choice. The sha256 and size of every hosted file are in `tools/release/MANIFEST.txt` (regenerate with `tools/release/manifest.sh`).

The files are format conversions only (GGUF re-encoding and quantization), with no retraining. Cards say so.

## How `katana pull` and `katana setup` get them

The catalog is fixed in the engine (`src/app/catalog.c`): each item names a repo, an exact revision (commit sha) and the sha256 of the file. `katana pull <id>` downloads from `https://huggingface.co/<repo>/resolve/<rev>/<file>` with curl, resumes interrupted downloads and verifies the sha256. Pinning the revision means a later change to the repo cannot alter what katana downloads.

The catalog has the two chat models, the vision projector, the embedder, the FLUX.2 klein files and the 3D generator (`trellis2` and `dinov3`). A new hosted file needs an entry with: `repo` = `<owner>/katana-...`, `rev` = the commit sha printed by `hf-upload.sh`, `sha` and `bytes` = from `MANIFEST.txt`. A private repo needs a Hugging Face token at download time (`HF_TOKEN`), so an entry should only be added once its repo is public. `katana setup` uses the same catalog.

## Licence status per file

Details and quotes are in `tools/release/LICENSES.md`.

| Group | Upstream license as written locally | Status |
|---|---|---|
| FLUX.2 [klein] 4B (transformer, VAE, text encoder) | `license: apache-2.0` | can be published |
| EmbeddingGemma 2 | `license: apache-2.0`, but the header link points to a Gemma license page | can be published; owner should open that link first and confirm it is Apache 2.0 |
| TRELLIS.2 4B and the structure decoder of TRELLIS-image-large | MIT, Microsoft | published with the notice and the text |
| DINOv3 ViT-L/16 | DINOv3 License (Meta) | published: section 1.b allows redistribution under the same Agreement with a copy of it |
| SD 1.5 group (Realistic Vision, LCM-LoRA, ControlNet canny, VAE) | `creativeml-openrail-m`, `openrail++`, `openrail`, `mit` | BLOCKED: OpenRAIL redistribution needs the license text and use restrictions passed on; the local folders only carry the identifiers. No card, and `hf-upload.sh` skips the group |

## Cutting a release

1. Build and package: `sh tools/release/package-linux.sh`. It runs `sh build.sh`, prints `ldd`, and writes `dist/katana-linux-x86_64.tar.gz` (binary, README, `data/coder/kb`, LICENSE if present). Shaders, the web page and the CUDA kernels are embedded in the binary; Vulkan, CUDA and OpenCL libraries are loaded at run time with dlopen when present. The binary links only libm, libmvec and libc (glibc), so it needs a glibc at least as new as the build machine's. The desktop app is not included.
2. Regenerate the manifest if any model file changed: `sh tools/release/manifest.sh models > tools/release/MANIFEST.txt`.
3. Upload the models (below), then update the catalog and rebuild.
4. Tag the commit and attach the tarball to a GitHub release.

## Manual steps for the owner

1. `hf auth login` (the `hf` CLI comes from `pip install -U huggingface_hub`).
2. Dry run, which prints repos, files and sizes and sends nothing: `sh tools/release/hf-upload.sh <owner>`.
3. Upload for real, private first: `sh tools/release/hf-upload.sh <owner> --yes`. Check the repos on the site, then publish by rerunning with `--public` or by changing visibility in the repo settings. The script prints the commit sha of each upload.
4. Paste the revisions, sha256 and sizes into `src/app/catalog.c`, build, commit.
5. Open the DeepMind license link from the EmbeddingGemma card (see above) and confirm it is Apache 2.0. The repo is already public; this document does not record that the check was made.
6. Resolve the SD 1.5 license problem (add license texts and restrictions, write `cards/katana-sd15.md`) or leave that group unpublished.
7. The GitHub repository is public: attach the tarball to a release there.
