# katana on Windows

State on 2026-12-28. The Windows build is made and tested by `.github/workflows/windows.yml` on a hosted `windows-latest`
runner; nobody has run it on a real desktop, with a language model, or on a GPU yet.

## Build

`build.bat` needs the Visual Studio 2022 (or later) Build Tools with "C++ Clang Compiler for Windows" and Git for Windows. It finds both, generates
the embedded files with `tools/genwin.sh` and produces `katana.exe`. Each run of the workflow keeps `katana.exe` as the
artifact `katana-windows`; it is not a release and it is not signed.

`tools/wincheck/check.sh` checks the same source on Linux against stub headers in seconds. It finds missing names, not link or run-time errors.

One flag matters: `-mllvm -max-devirt-iterations=0`. Without it the optimizer rescans the largest group of mutually recursive
functions of the single unit on every step; the build had not finished after 27 minutes. With it, the optimized build takes about 25 minutes on the runner;
`set KATANA_OPT=/Od` builds in about one minute, for checking only. The workflow uses `/O2` on `main` and `/Od` on other branches.

## Running commands

- `Bash` runs in the `bash` of Git for Windows (`src/tools/bash_win.c`), never the WSL one. Without Git the tool says what to install.
- A command and its children live in a job object: a timeout, `TaskStop` or the end of katana ends all of them.
- Input is a pipe, not a terminal. A command that waits for input is recognized when it reads the empty pipe (a pending read, or the polling
  that the programs of Git do); `SendInput` answers it. Programs that insist on a real console do not work.
- `PowerShell` runs `powershell.exe` directly, with the script passed encoded. There is no `sudo`.
- The tools accept the paths bash prints: `/c/folder` is `C:/folder`, `/tmp` is the user's temporary folder.
- File names are UTF-8 and paths may exceed 260 characters (`tools/katana.manifest`).

## Tests in the workflow

`tools/wintest/run.sh` (commands that need no model, then suites of `tools/tooltest`) and `tools/wintest/pull.sh` (a real 300 MB download from the
catalog into a folder with a space and an accent: hash, resume, refusal of a corrupted partial file).

Left out on Windows, because they do not apply there: file modes (0600, 750), `sudo`, the checks of missing programs (they use fake programs without
extension) and the multi-threaded prompt program (it uses epoll).

## Not available yet

Lines are the size of the Linux-only part today, not an estimate of the work.

| Part | Where | Lines |
|---|---|---|
| 3D studio (the whole module is off) | `src/studio/`, `src/modules/studio.c` | not measured |
| Expert arena in RAM fed by the SSD, for models larger than RAM (Windows uses the mapped file) | `src/engine/expert_tier.c` | 1560 |
| `katana codebench` | `src/app/codebench.c` | 1440 |
| Web page and agent API of `serve --agent` (the plain `/v1` server works in parallel) | `src/app/webui.c`, `src/app/agentapi.c` | 1780 |
| `katana game`, `katana forge`, `katana targets` | `src/app/game.c`, `src/app/forge.c`, `src/tools/targets.c` | 1750 |
| MCP server and channels, part of the MCP extras | `src/agent/mcp_serve.c`, `mcp_channel.c`, `mcp_extra.c` | 650 |
| Video decoding and questions | `src/video/` | 500 |
| Line editor and menus of the console | `src/app/launch.c` | 300 |
| `Auth` tools | `src/tools/auth.c` | 300 |
| Performance tool, `update`, parts of the defense module, poker table | several | 450 |
| Desktop app | `desktop-qt/` | not tried |

`katana pull` on Windows shows no progress while it downloads and does not send `HF_TOKEN`, so only public files can be downloaded.
