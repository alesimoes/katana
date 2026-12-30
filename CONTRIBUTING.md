# Contributing to katana

katana is an inference engine written from scratch in C, with an agent and a desktop app on top. This page is what you need to build it, find your way around and send a change. It is a personal project, so small, focused changes are easiest to review.

## Build and run

```
sh build.sh              # Linux x86_64, gcc; produces ./katana (about 85 s)
./katana setup           # downloads a model and the optional extras
./katana                 # agent console in the current folder
```

Heavy runs (anything that loads a real model: train, specialize, bench, curriculum, traintest parts) go through
`tools/heavy.sh <command> [args]`: one at a time on the machine (`flock /tmp/katana-gpu.lock`) and in their own cgroup
with a memory cap of total RAM minus 10 GB (`KATANA_HEAVY_RESERVE_MB`). A run that exceeds it is killed alone, not the
terminal that started it.

The desktop app (`desktop-qt/`) needs Qt 6.5+ and CMake 3.21+ (`sh desktop-qt/build.sh`). Windows (`build.bat`, needs the clang-cl component of the Visual Studio Build Tools) is not compiled or tested here.

## Where things are

`src/katana.c` is the only compilation unit; it includes the parts:

| Folder | What it holds |
|---|---|
| `src/engine/` | inference: GGUF, tokenizer, CPU kernels, Vulkan and CUDA graphs, sampler, expert cache |
| `src/agent/` | the layers above the model: tools, prompt, context, sessions, flows |
| `src/module/` | the module registry: on and off at run time (`docs/modules.md`) |
| `src/modules/` | one file per module: what it offers (tools, commands, routes, skills) and the code it includes; a new capability starts here |
| `src/auth/` | authentication and authorization: tokens, passkeys, OAuth, certificates, threshold keys, policy (`docs/auth.md`) |
| `src/compute/` | encodings and cryptography behind the `Crypto` tool (`docs/compute/crypto-classic.md`) |
| `src/studio/` | game studio: description to a playable, automatically tested game (`docs/studio/architecture.md`); page and rules in `data/studio/` |
| `src/defense/` | defensive security: malware defence behind the `MalwareDefense` tool (`module.c`, `docs/malware.md`) and module `net/`, the `NetDefense` tool (`docs/network-defense.md`) |
| `src/perf/` | module: performance analysis of native programs per processor (`Perf`, `docs/perf.md`) |
| `src/uioe/` | the layer before the model: interpret, classify, route, retrieve, build context |
| `src/body/` | bodies of people and animals, clothes, character check (`katana body`, `docs/body/`); one entry, `all.c` |
| `src/app/` | console, server, `main`, catalog and setup |
| `src/render/`, `src/vision/` | image generation and image input |
| `src/games/` | poker study behind the `Poker` tool (`docs/poker.md`, module `poker`) |

| `src/video/` | recorded video files behind the `Video` tool (`docs/video.md`, module `video`) |

| `src/advcrypto/` | module: advanced cryptography lab, study code (`katana advcrypto`, `docs/compute/crypto-advanced.md`) |
| `desktop-qt/` | the native desktop app |
| `tools/` | test and bench scripts, release helpers |
| `docs/` | documentation; start with `docs/handoff.md` (current state) and `docs/architecture.md` |

## Style

- Code comments are in Portuguese, without accents. Documentation (`README`, `docs/`) is in English.
- File, command and environment-variable names are in English. A new capability is a module (`docs/modules.md`), on by default; a part of one may have a `KATANA_X=0` switch. Anything that sends data off the machine is off by default.
- Do not name other inference engines or products in code or docs; call them "the reference engine" when a comparison is needed.
- No legacy: when a format changes, the old data is rebuilt or dropped. Do not add aliases for old names, migration code or switches that only restore old behavior.
- The engine runs without any external service. Only the agent's tools may reach out (web, MCP), and anything that sends data off the machine must be explicit.
- Edit `src/` with care for the single compilation unit: a new `.c` file is added with an `#include` in `src/katana.c`.

## Checks

Compiling must pass with no new errors. After changing the engine, run `./katana selftest <model.gguf>` (GPU and CPU products against exact float math). Smaller checks that need no model: `./katana samplertest`, `./katana advcrypto test`, `./katana toktest --spm-synth`, and the shell tests in `tools/tooltest/`. A test compares expected text with what came out (dry runs, headers, printed numbers, small ready files in `tools/tooltest/fixtures/`) and each script should finish in under a minute; what needs rendering, asset generation or a game engine runs only with `VISUAL=1`. Say in your change what you ran and what you did not; do not present an estimate as a measurement.

## What never goes into git

`models/` and `ref/`, model weights of any kind, third-party binaries, build outputs, keys and tokens, and personal or company e-mail addresses in commits (use your GitHub `noreply` address).

## License

By contributing you agree that your change is released under the Apache License 2.0 (`LICENSE`).
