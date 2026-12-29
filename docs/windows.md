# katana on Windows

State on 2026-12-28. The Windows build is made and tested by `.github/workflows/windows.yml` on a hosted `windows-latest`
runner; nobody has run it on a real desktop, with a language model, or on a GPU yet.

## Build

`build.bat` needs the Visual Studio 2022 (or later) Build Tools with "C++ Clang Compiler for Windows" and Git for Windows. It finds both, generates
the embedded files with `tools/genwin.sh` and produces `katana.exe`. Each run of the workflow keeps `katana.exe` as the
artifact `katana-windows`; it is not a release and it is not signed.

`tools/wincheck/check.sh` checks the same source on Linux against stub headers in seconds. It finds missing names, not link or run-time errors.

One flag matters: `-mllvm -max-devirt-iterations=0`. Without it the optimizer rescans the largest group of mutually recursive
functions of the single unit on every step; the build had not finished after 27 minutes. With it, the optimized build takes about 30 minutes on the runner;
`set KATANA_OPT=/Od` builds in about one minute, for checking only. The workflow uses `/O2` on `main` and `/Od` on other branches. `gh workflow run windows.yml --ref <branch> -f otimizado=true` uses `/O2` there too.

## Running commands

- `Bash` runs in the `bash` of Git for Windows (`src/tools/bash_win.c`), never the WSL one. Without Git the tool says what to install.
- A command and its children live in a job object: a timeout, `TaskStop` or the end of katana ends all of them.
- Input is a pipe, not a terminal. A command that waits for input is recognized when it reads the empty pipe (a pending read, or the polling
  that the programs of Git do); `SendInput` answers it. Programs that insist on a real console do not work.
- `PowerShell` runs `powershell.exe` directly, with the script passed encoded. There is no `sudo`.
- The tools accept the paths bash prints: `/c/folder` is `C:/folder`, `/tmp` is the user's temporary folder.
- File names are UTF-8 and paths may exceed 260 characters (`tools/katana.manifest`).

## 3D studio and games

The whole studio is on: the same sources as on Linux, with the missing system calls answered by `src/engine/wincompat.h` and
`src/engine/winproc.c`. `src/engine/win/` holds empty headers with the names of the POSIX ones, so that the includes of the shared code resolve.

- Vulkan is opened at run time (`vulkan-1.dll`). Without a card the parts that need one say so; the runner has no card, so GPU rendering was never tried on Windows.
- `katana game check` finds Chrome, Chromium or Edge and talks to it through two inherited pipes (`src/app/game_win.c`). Playing a game to test it needs `node`.
- Commands of the studio run through the `sh` of Git for Windows.
- Real cities (`katana studio city`) download with the `curl.exe` that comes with Windows, without compression, because that build may not support it; the building outlines need `gzip`, which comes with Git.
- `studio`, `game`, `body` and `trellis` accept `C:\folder\x.glb` on the command line: the backslashes become `/` (arguments with `{` or quotes are left alone).
- Checked only by cross-compilation on 2026-12-29, not on Windows yet: the city download, `studio make-object` (its steps now run in the `sh` of Git), hard links and the colors of FiveM textures (they used shifts that overflow the 32-bit `long`).
- The Godot and Unreal plugins look for the Windows programs (`godot.exe`, `Engine/Binaries/Win64`, `Build.bat`); they were tested with stand-in engines, not with the real ones.
- Generating a mesh from a picture and the Blender plugin need their own programs and models; neither was tried on Windows.

## Tests in the workflow

`tools/wintest/run.sh` (commands that need no model, then suites of `tools/tooltest`) and `tools/wintest/pull.sh` (a real 300 MB download from the
catalog into a folder with a space and an accent: hash, resume, refusal of a corrupted partial file).

Left out on Windows, because they do not apply there: file modes (0600, 750), `sudo`, the checks of missing programs (they use fake programs without
extension) and the multi-threaded prompt program (it uses epoll).

The suites of the studio (`studio`, `studio_tools`, `studio_join`, `tools/studiotest/run.sh`), of `katana game` (with a real browser), of
`MalwareDefense` and of the poker tools run in full, except for the checks of process behavior; `NetDefense`, `AuthRef`, `Targets` and
`katana mcp serve` have one or a few direct checks each. `AuthCheck`, `Video` and the poker table page are on but have no test on Windows yet.

## Not available yet

Lines are the size of the Linux-only part today, not an estimate of the work.

| Part | Where | Lines |
|---|---|---|
| Expert arena in RAM fed by the SSD, for models larger than RAM (Windows uses the mapped file) | `src/engine/expert_tier.c` | 1560 |
| `katana codebench` | `src/app/codebench.c` | 1440 |
| Web page and agent API of `serve --agent` (the plain `/v1` server works in parallel) | `src/app/webui.c`, `src/app/agentapi.c` | 1780 |
| `katana forge` | `src/app/forge.c` | 600 |
| MCP channels, part of the MCP extras | `src/agent/mcp_channel.c`, `mcp_extra.c` | 500 |
| Line editor and menus of the console | `src/app/launch.c` | 300 |
| Performance tool, `update` | `src/tools/perf.c`, `src/app/update.c` | 300 |
| Live checks of the defense tools: process behavior and ransomware watch of `MalwareDefense`, `op=host` of `NetDefense` on the running system (an offline copy of a Linux system works), hardening settings | `src/defense/` | not measured |
| Desktop app | `desktop-qt/` | not tried |
