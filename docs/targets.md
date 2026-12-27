# Building C and Rust programs for other systems (`katana targets`)

What the agent uses to write a C or Rust program and compile it for Linux, Windows, macOS, Android and iOS. Nothing here
installs or downloads anything: what is missing is named, with the command that installs it.

This is about the programs katana writes. Building katana itself is in `CONTRIBUTING.md`.

## The pieces

| Piece | Where |
|---|---|
| `Targets` tool and `katana targets` command: detect, write a project, compile, inspect | `src/tools/targets.c` |
| Project templates, embedded in the binary | `data/targets/`, `tools/targets/embed.py`, `src/tools/targets_tpl.inc` |
| Skills `build-linux`, `build-windows`, `build-macos`, `build-android`, `build-ios` | `src/tools/skillpack.c` |
| Hints for compile and link errors, added to the result of `Bash` | `src/agent/diagcc.c` |
| Tests, without a model | `tools/tooltest/targets.sh` |

```
katana targets [status [TARGET]]          what this machine can compile, by target
katana targets show TARGET                compiler, commands and what is missing
katana targets new c|rust FOLDER [NAME]   a minimal project that builds for every target
katana targets try [TARGET] [c|rust]      compile it for real, in a temporary folder
katana targets ci [FOLDER]                workflow that builds everything on hosted machines
katana targets inspect FILE               which system and processor a binary is for
```

"ready" in `status` means that the tools were found, nothing more. `try` compiles the template and, where this machine can,
runs the result. In katana for Windows the command and the tool only answer that they are not available yet.

## What each target needs

| Target | C | Rust, besides `rustup target add TRIPLE` |
|---|---|---|
| `linux-x86_64`, `linux-arm64` | gcc or clang; for the other processor, `gcc-aarch64-linux-gnu` or `gcc-x86-64-linux-gnu`, or zig | the same C compiler as linker |
| `windows-x86_64` | `gcc-mingw-w64-x86-64`, or zig | mingw-w64 as linker |
| `windows-arm64` | llvm-mingw in PATH, or zig | llvm-mingw as linker |
| `android-arm64`, `-armv7`, `-x86_64` | Android NDK | the NDK's clang as linker |
| `android-apk` | NDK, SDK build-tools, one SDK platform, a JDK | the same |
| `macos-arm64`, `macos-x86_64` | a Mac with the Xcode command line tools | the same |
| `ios-arm64`, `ios-sim-arm64` | a Mac with the full Xcode | the same |

## macOS and iOS need a Mac

Apple's SDKs are licensed to run only on Apple hardware, so katana does not try to go around it. From another system
there are two ways, both in the generated project:

- **A Mac you reach by ssh**: `MAC_HOST=user@mac sh build.sh macos-arm64`. The script copies the project to
  `~/katana-build/NAME` on that Mac, builds there and brings `dist/TARGET` back.
- **Hosted machines**: `katana targets ci` writes `.github/workflows/build.yml`, with a macOS job. Nothing runs until
  the user pushes it.

An app for a real iPhone must also be signed with an Apple developer account. The script builds it and says it is NOT signed;
the simulator build does not need an account.

## The project

`build.sh TARGET [run]` is the only entry point and writes to `dist/TARGET/`. `run` uses qemu-user, wine or adb when they are
there. The Android package is built with the SDK's own programs (no Gradle) and signed with a debug key: it installs for
testing, a store needs your own key. The C project has a `Makefile` with `make test`; the Rust one uses `cargo test`.

The templates are real files in `data/targets/`. After changing one, run `python3 tools/targets/embed.py`; the generated
`.inc` is committed so that the build does not need Python, and `embed.py --check` says if it is out of date.

## Error hints

When a command fails, `cc_hint` reads the compiler's or linker's message and adds one line with the next step: the package of a
missing header, the `-l` of a missing symbol, an object of another processor, a missing Rust target or linker, common Rust error codes,
a POSIX header in a Windows build, a program that belongs to another system. One hint, about the first error.

## Rust in the code index

`Symbols` and `Edit` by symbol already read Rust. What changed with this work:

- a use of a project macro (`twice!(x)`) is now a reference to `twice`; standard library macros stay external (`println!`);
- a type brought by `use` counts as used where it appears in the file (`Circle::new`, `c: &Circle`); standard library types do not;
- `Edit` with `symbol: "Circle"` means the struct, enum or trait; an `impl` block is named as `Circle:LINE`;
- deleting an enum variant or a struct field takes its comma along (enum constants in C too);
- after `Write` or `Edit`, a `.rs` file is checked with `rustfmt` when installed, and otherwise only for unbalanced brackets.

An index built before this change keeps the old references for files that did not change since.

## What was run and what was not (2026-12-27, Linux x86_64)

| | State |
|---|---|
| C: `linux-x86_64` | compiled and run |
| C: `linux-arm64` | compiled, run under qemu |
| C: `android-arm64`, `-armv7`, `-x86_64`, `android-apk` | compiled; APK signed and verified; **not run on a device** |
| C: Windows | **never compiled for Windows** (no mingw-w64 or zig here) |
| C: macOS, iOS | **never compiled**: only the script's path was run, with fake `ssh`, `xcrun` and `codesign`; `app.m` passed a syntax check against hand-written stub headers |
| Rust, every target | **never compiled** (no Rust here): the script's path was run with a fake `cargo` |
| CI workflow | valid YAML, **never run** |
| Hints for Rust, Apple, mingw and lld | matched against messages written by hand, not produced by those tools |

The first thing to do on a machine with Rust, mingw-w64 or a Mac is `katana targets try`.
