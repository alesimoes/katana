# Installers and `katana setup`

The installers only copy files. Everything else is one command of the engine, `katana setup`, so it can be repeated by hand at any time.

## Packages

Built by `.github/workflows/pacotes.yml` (manual: `gh workflow run pacotes.yml`), which also installs and checks each one on its runner.

| Package | For | Install | Remove |
|---|---|---|---|
| `katana-studio-setup-x64.exe` | Windows 10 (1809) or newer, x64 with AVX2 | run it; per user, no administrator. Not signed: SmartScreen shows a warning | Settings, Apps |
| `katana-studio-linux-x86_64.tar.gz` | Linux x86_64 with AVX2, glibc 2.35 or newer | `sh install.sh` | `sh ~/.local/share/katana-app/uninstall.sh` |
| `katana-x86_64.AppImage` | the same Linux | nothing to install: it opens the desktop app; `katana-x86_64.AppImage cli ...` is the `katana` command | delete the file (first `cli setup --remove-mcp`) |

Each carries the engine, the desktop app, Qt, the data folders the engine reads (`data/coder`, `data/defense/net`), the bridges to game engines (`plugins/`) and the licenses. Models are never inside. Removing keeps the models, the conversations (`~/.katana`) and the studio folder.

- Windows wizard: folder of the program, folder of the models, and boxes for the MCP registration, the `katana` command in the PATH and the desktop icon. On the last page, "Download the models now" opens a console that shows the total and the free space and asks. Silent: `/VERYSILENT /SUPPRESSMSGBOXES`, with `/DIR=` and `/TASKS="mcp,path"`; it downloads no model.
- Linux `install.sh`: `--yes`, `--no-models`, `--no-mcp`, `--no-setup`, `--models DIR`, `--work DIR`, `--force`. A `katana` command or menu entry that belongs to something else is left alone unless `--force`.

## `katana setup`

```
katana setup [models folder] [--yes] [--all] [--with LIST] [--only LIST] [--no-models]
             [--studio] [--work FOLDER] [--mcp]
katana setup --remove-mcp
katana setup --check
```

| Option | What it does |
|---|---|
| (none) | shows the machine and the catalog, asks item by item and downloads the language model that fits, its vision projector and the embedder |
| `--studio` | also the picture model (`flux2-klein`) and the photo to 3D models (`trellis2`, `dinov3`); the studio folder with the guide in `AGENTS.md`; the programs it needs; the diagnosis at the end. One question for the total, with "choose one by one" and "skip" |
| `--mcp` | registers `katana mcp serve --studio --cwd <studio folder>` in the assistants found. Alone, it does only this |
| `--no-models`, `--only LIST` | no download, or only these items or kinds |
| `--work FOLDER` | the studio folder (default `~/katana-studio`; remembered as `studio=` in `~/.katana/katana.cfg`). The home folder and `/` are refused |
| `--yes` | no questions. Without a terminal and without `--yes` no model is downloaded, only the plan is printed |
| `--check` | only the diagnosis: what is ready, what is missing and the command for it |

Downloads resume from where they stopped, are checked against the sha256 of the catalog, and do not start when the disk has no room for the total.

What it repairs: a missing curl on Linux (offers the command of the system's package manager, which asks for the administrator password) and a missing Git for Windows (winget, per user; with `--yes` without asking). A missing Godot or graphics driver is only reported.

### The MCP registration

| Assistant | File | Found when |
|---|---|---|
| Claude Code | `~/.claude.json` (or in `CLAUDE_CONFIG_DIR`) | the file or `~/.claude` exists |
| Claude Desktop | `claude_desktop_config.json` in `~/.config/Claude`, `%APPDATA%\Claude`, or the folder of the Windows Store package | the folder exists |
| Codex, ChatGPT desktop | `~/.codex/config.toml` (or `CODEX_HOME`) | the folder exists |
| Grok Build | `~/.grok/config.toml` | the folder exists |
| Gemini CLI | `~/.gemini/settings.json` | the folder exists |

Only the entry `katana-studio` is added or replaced; every other byte of the file stays. The old file is kept beside it as `<file>.katana-<date>.bak`, with the same permissions. A file that is not plain JSON (comments) or that declares servers in an unusual TOML form is not touched: the command prints the entry to add by hand. `--remove-mcp` takes out only an entry that points to this same program. It is stdio: the assistant starts the server, and no port is opened.

Code: `src/app/setup.c`, `src/app/catalog.c`; packages in `desktop-qt/packaging/`. Checks: `katana setup-selftest` (the edits, without files) and `tools/packtest/check.py` (an installed program, with a false home folder; it starts the server from each entry written). The assistants themselves were not run.
