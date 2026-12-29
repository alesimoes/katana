# katana: making games

**State on 2026-12-27.** G1 to G4 and G7 are built, plus optional plugins for Godot and Unreal: section 8 says how to use them and what was checked. G5 (eight `game-*` codebench tasks) and G6 (curriculum family `x-game`) were added the same day, with no model run on the tasks and no training. No language model has made a game with any of this yet. A whole game from one description, with levels, 3D parts and an automatic player, is the studio: `docs/studio/architecture.md`. Section 9 is a finished game, poker against bots (module `pokertable`). Sections 1 to 7 are the survey of 2026-11-26 that led to this work.

# Survey (2026-11-26)

Written from reading the code and the docs. Nothing here was run with a model and nothing was measured. "Exists" means the code is in the repository; it does not mean it was tried on games.

## 1. What katana already gives a game project

| Need | What exists | Where |
|---|---|---|
| Write and edit many files, run commands, read errors | the agent's tools (`Write`, `Edit`, `Bash`, `Find`, `Symbols`, `Grep`), no confirmation prompts | `docs/tools.md` |
| A plan for a multi-file job | `TodoWrite`, flow `plan`, flow `code` (read, edit, verify, repair, report) | `docs/flows.md` |
| Project conventions the model must follow | `KATANA.md` "brief" (`test:`, `done:`, `never:` rules), skills, MCP cards | `docs/extending.md` |
| Finding code in a growing project | code index (`Find`, `Symbols`) | `docs/coder.md` |
| Images (sprites, backgrounds, concept art) | FLUX.2 klein, Stable Diffusion, ControlNet; `Render` tool; flow `image` (brief, show, deliver, wait, final) | `docs/architecture.md` L7, `src/render/` |
| 3D models (GLB) | optional plugins: Blender without a window (`run`, `convert`, `info`, and `photo`, which a model with vision sees) and the paid Tripo service, each with a skill | `plugins/blender/README.md`, `plugins/tripo/README.md` |
| Show a file to the owner | `SendUserFile`, desktop file card | `docs/tools.md` |
| Long jobs | background tasks, `jobs.c`, durable work state (`.kstate`) so a restart resumes the job | `docs/flow-resume.md` |
| Judging whether the agent solved a coding task | `katana codebench` (hidden tests per task) | `docs/handoff.md` section 0t |

Tools on this machine (checked): `python3` (with PIL), `node`, `gcc`, `google-chrome`, `firefox`, `ffmpeg`, `xvfb-run`. Not installed: pygame, a game engine, ImageMagick.

## 2. Hardware limits that shape the choice

- Notebook: i7-11800H (8 cores), RTX 3050 with 4 GB, 61 GB RAM.
- The language model uses the GPU (Vulkan graph, expert slots). FLUX also wants the GPU; sharing 4 GB between the two is an open problem (`architecture.md`). Practical rule: generate art in a separate step while the model is idle, or run FLUX on the CPU.
- Old figures (not re-measured): Qwen3.6 generates about 25 tokens/s and reads a prompt at about 70 to 85 tokens/s. A game of 1,000 lines is roughly 12,000 tokens, so about 8 minutes of pure generation. Games must be built in small files, not one big file.

## 3. Which kind of game fits

Ranked by how well the agent can verify its own work without a person looking at the screen:

1. **Browser games in plain JavaScript on a canvas, no dependencies.** One folder, no build step, runs anywhere, the owner opens `index.html`. The agent can test logic with `node` and take a screenshot with headless Chrome (`google-chrome --headless --screenshot`). Best fit.
2. **Terminal games in Python or C** (roguelike, snake, text adventure). Fully testable with scripted input through the existing `Bash`/`SendInput` tools. Very cheap, but narrow audience.
3. **Python with pygame / C with SDL2.** Needs a package install and a window; testable only with a virtual display (`xvfb-run`). Possible, more steps.
4. **Godot, Unity, Unreal.** The model has to write engine-specific formats and the editor is a person's tool. Not recommended before the first three work. (The owner asked for Godot and Unreal on 2026-12-27: section 8. Unity is not covered.)

## 4. What is missing (gaps, in order of value)

1. **A verification loop for games.** The `code` flow knows "verify" only through a build file or `test:` in `KATANA.md`. A game needs three checks the engine does not know about: (a) the logic runs headless (`node tests.js`), (b) the page loads with no console error, (c) a screenshot is taken and looked at. Build as a skill (`game-check`) plus a small helper command in C: `katana game check <folder>` that starts headless Chrome on `index.html`, collects console errors, saves `shot.png`, and prints one result line. The model does not see images today (vision exists only as a test command), so the result must be text: errors, canvas size, count of non-background pixels, and a frame counter that advances.
2. **A game-shaped project template and rules.** A `KATANA.md` for games: logic in pure functions separate from drawing, a fixed-step loop, a seeded random generator, input mapped through one table, no external assets needed to start (shapes first, art later). This keeps files small and testable, which is what a 35B model with a short context does well.
3. **A `game` flow.** States: design (one paragraph and a list of mechanics), skeleton, mechanic by mechanic (write, check, fix), art, polish, deliver. The existing flow table in `src/agent/flow.c` takes a playbook as a row, so this is a table entry plus its contract, not new machinery.
4. **Art pipeline for the image engine.** Sprites need a transparent background, a fixed size and a consistent style. FLUX gives none of that by default. Needed: a post step in C or Python (PIL exists) that crops, resizes to the grid, removes the background colour and packs a sprite sheet; a fixed style prefix in the prompt; a seed kept per character so the model can ask for variants. Open question: quality of FLUX klein at 32 to 64 pixel sprites is unknown and should be judged by the owner on three samples before building more.
5. **Sound and music.** Nothing local exists. Options that need no model: a small synth written in JavaScript (Web Audio) or a tone generator in C, with the agent writing the note tables. A music model is out of scope for this machine.
6. **Codebench tasks for games.** Add 6 to 8 tasks with hidden tests: pure-logic games (tic-tac-toe with an AI, snake step function, a tile-collision function, a level parser, a card-game scorer). They separate models and show whether the game flow helps. Same format as `write-*`.
7. **Training data.** The curriculum generator (`tools/curriculum`) can get a family "build a small game from a one-line request" with real file trees and a policy in C, as the composed scenarios do for other stacks. Only worth doing after items 1 to 3 exist, because the data must show the verification loop.

## 5. Proposed order

| Step | Content | Effort (estimate) | Done when |
|---|---|---|---|
| G1 (built) | `katana game check <folder>`: headless Chrome, console errors, screenshot, pixel and frame counters, text result | 1 to 2 days | a hand-written 40-line canvas game and a broken copy give different results |
| G2 (built) | Game `KATANA.md` template and skill `game-new <name>` that writes the skeleton | 1 day | the skeleton passes `game check` untouched |
| G3 (built) | Flow `game` in `flow.c` plus contract; `Render` allowed in it | 1 day | `katana flow sim` walks design to deliver |
| G4 (built; no FLUX image tried) | Sprite post-processing helper and sprite-sheet packer | 1 to 2 days | one FLUX image becomes a transparent sprite at a fixed size |
| G5 (built: `tools/codebench/README.md`, game tasks) | 6 to 8 game codebench tasks | 2 days | `katana codebench verify` passes them |
| G6 (built: `x-game`, `docs/curriculum.md`; not trained) | Curriculum family for games | 2 to 3 days | `katana curriculum check` 0 problems |
| G7 (built; nobody has listened to it) | Sound: tone table and Web Audio helper in the skeleton | 1 day | skeleton plays a beep on key press |

Everything is behind existing conventions (new things on by default, `=0` off; names in English; code in C for anything in the binary, Python allowed for helpers humans run).

## 6. Risks and open questions

- A 35B model with 3 billion active parameters writes game loops well but loses track in files over a few hundred lines; the "small files, pure logic" rule is not optional.
- Without vision the agent cannot judge how a game looks or feels. It can only check that it runs, draws something and responds to input. The owner remains the judge of fun and art.
- GPU sharing between the model and FLUX can fail or stall on 4 GB; art generation should be an explicit, separate step.
- Licensing of generated art and of any downloaded asset is the owner's decision.
- Game design (is it fun) cannot be measured by the engine; keep the scope to what can be checked.

## 7. Decisions needed from the owner

1. Target: browser games first (recommended) or something else?
2. Art: simple shapes first with art added later (recommended), or art from the start?
3. Whether to spend training time on games before the verification loop exists (recommended: no).

## 8. What is built, and how to use it (2026-12-27)

Code: `src/app/game.c` (the commands), `data/game/` (the browser skeleton and the skill, embedded in the binary by `tools/gengame.sh`), the `game` flow in `src/agent/flow.c`, `plugins/godot`, `plugins/unreal`. Test: `sh tools/tooltest/game.sh ./katana`.

### Commands

| Command | What it does |
|---|---|
| `katana game new <folder> [--title T] [--engine NAME]` | writes a small game that already runs, with rules, tests and `KATANA.md`; never overwrites. Without `--engine`, a browser game |
| `katana game check <folder> [--shot FILE] [--timeout S] [--url URL]` | runs the game without a screen and reports in text. The last line is `game check: ok`, `game check: FAILED` or `game check: NOT RUN`; exit code 0, 1 or 3 |
| `katana game run <folder> [--port N] [--no-open]` | a browser game that loads models: serves it to this machine only and opens the browser |
| `katana game run`, `shot`, `script <folder> ...` | engine projects, see the plugins below |
| `katana game poker [<folder>] [--no-open]` | a finished game: No-Limit Hold'em against bots in the browser (section 9) |
| `katana game sprite <image> --out <png> [--size 64]` | removes a plain background, crops, and fits the subject to a fixed size with a transparent background |
| `katana game sheet --out <png> <sprite>... [--js NAME]` | packs sprites in a grid and writes the index as `.json`, or as `.js` for a page opened from disk, which cannot read JSON |
| `katana game picture <png> [<earlier png>]` | what a screenshot shows, as text |
| `katana game engines` | what is installed |
| `katana game setup` | copies the `game-new` skill and links the plugins into `~/.katana` |

**Browser check.** It runs `node tests.js`, then opens `index.html` from disk in headless Chrome or Chromium (`KATANA_CHROME` names another), as the owner would. It reports exceptions and `console.error` with file and line, missing files, canvas size, frames run, pixels that differ from the background, and pixels that changed while it pressed the arrow keys, space, enter and clicked. A page that never returns fails after the time limit. Chrome is driven through a pipe, so no port is opened and the page is not modified; it does not use the video card. The picture goes to `<folder>/.katana/game/shot.png`. A static picture or a stopped frame loop is a warning, not a failure, because a turn-based game may do that.

**Skill `game-new`.** It is built in: `Skill(game-new)`, or `/game-new name=<folder>` in the console. The system prompt does not mention it until `katana game setup` has run, because the prompt lists only the skills in folders. The default prompt was left unchanged on purpose.

**Flow `game`.** design, skeleton, mechanic, check, fix, art, polish, deliver. It is entered by the skill or by any `katana game` command, moves only on what the commands return, and lasts across requests. `Render` inside it means art and does not open the `image` flow. Like the other flows it is work state for resuming, not text added to each turn (`docs/flows.md`).

**Sprites.** The background color is read from the image border. Only what is connected to the border is removed, so the same color inside the drawing stays (`--holes` removes it too). `--pixel` gives hard edges, `--bottom` aligns characters by their feet, `--pad N` leaves a margin. An image without a plain background is refused with the reason. Style line, prompt and seed are kept by a rule in the skeleton's `KATANA.md` (`art/prompts.txt`), not by the program; `katana render generate` takes `--seed`, the `Render` tool does not.

### Engine plugins

An engine is a program of the user. katana never installs one, and nothing about an engine is compiled into the binary. A plugin is a folder in `~/.katana/plugins/<name>/`, or in `plugins/<name>/` next to the katana executable, with two files:

- `game`: a line `marker: <file name pattern>`. A folder with a matching file belongs to this plugin.
- `run`: an executable called as `run <verb> <folder> [options]`, with the verbs `doctor` (one line, no folder), `new` (`--title T`), `check`, `run`, `shot` and `script`. It prints `error: <file>:<line>: <message>` lines and the same last line and exit codes as above. `KATANA_BIN` holds the katana executable, for `game picture`.

| | Godot (`plugins/godot`) | Unreal (`plugins/unreal`) |
|---|---|---|
| Finds the engine by | `KATANA_GODOT`, PATH, `KATANA_GAME_ENGINES` (folders separated by `:`), usual folders | `KATANA_UNREAL` (engine folder or editor program), PATH, `KATANA_GAME_ENGINES`, usual folders |
| `check` | import, load every script and scene, `tests/run_tests.gd`, 120 frames of the main scene, a picture (`--no-shot` skips it) | project file, `Tests/rules_test.cpp` with the system compiler, C++ build, all blueprints |
| `run` | `[scene] [--frames N]` | `[map] [--seconds N]`, stopped at the limit |
| `shot` | virtual screen drawn by the CPU (`xvfb-run`); `--display` uses the real screen | off-screen, but it needs the video card: free the language model first |
| `script` | a GDScript `SceneTree` file | a Python file of the editor; `--editor` opens the whole editor, which creating maps needs |
| Skeleton | GDScript, rules separate from nodes | C++ with the rules in one header without engine code, and the map built by `Content/Python/build_map.py` |

All example games are the same small original one: gather sparks before the lantern goes out.

### What was checked, and what was not

- Browser: run with the Chrome of this machine, on the skeleton and on broken copies (exception, error in a key handler, missing file, blank canvas, endless loops, failed test, module from disk).
- Godot: the plugin and its skeleton were run with the real 4.7.2 found in the owner's home folder (`~/godot`), on copies in a temporary folder, including parse, runtime and missing-resource errors, an autoload, an endless loop and a picture. Other versions, C# projects, `--display` and a large project were not tried. The test script uses a stand-in.
- Unreal: **no engine was available.** Only the plugin's own logic was tested, against a stand-in whose log lines follow the documented form. Not checked: that the C++ skeleton compiles in the engine, that `build_map.py` builds the map, the command-line options, the error patterns against a real log, and `shot`. The rules header and its tests do compile and pass with `g++`.
- Sprites: tested on a drawn disc, not on an image from the render models.
- No language model used any of this.

## 9. Mesa Âmbar: poker against bots (2026-12-27)

It is the module `pokertable` (needs `game`): `katana module off pokertable` takes the command away. `katana game poker` writes the game to `~/.katana/games/poker` and opens it in the browser; opening `data/game/poker/index.html` does the same. The screen is in Portuguese. There is no server, no network and no library.

**Scope.** Play money, one person against the eight bots of the folder. The game has no way to read, type in or follow a table of another program or site, and it must not get one.

**What it has.**

- Texas Hold'em without limit, 2 to 9 seats, cash (blinds 5/10, 100 big blinds, automatic rebuy) or a one-table tournament (blinds rise every 8 hands, antes, prizes by place). Side pots, returned uncalled chips, short all-ins that do not reopen the betting, odd chips to the left of the button, losers may hide at showdown.
- Eight styles of bot, one per name, unknown to the player: rock, solid, loose-aggressive, calling station, maniac, scared, trapper, tilter. The names keep their style and their profile between sessions (`localStorage`) until the player asks for new opponents.
- Tab "Agora": suggestion with size, equity with its error, pot odds, position, stacks, and the value of each play. Before a bot acts, the forecast of its action; after it, forecast against fact.
- Tab "Adversários": the profile that builds up from what each bot shows, and how often the forecast was right with the profile and without it.
- Tab "Revisão": every hand of the session (the last 200), a grade for each decision, the play by play and everybody's cards.

**How the numbers are made.** The poker math (evaluator, Monte Carlo equity, hand percentiles, pot odds, profile label) is `src/games/poker_core.c`, compiled to WebAssembly by `tools/genpoker.sh` into `src/mathwasm.js`; run it again after changing the C file (it needs `clang` and `wasm-ld`; nobody else does). The rest is JavaScript:

- Forecast: counts of fold, check, call and raise in six situations, mixed with an average player worth 5 observations, then corrected for the price and the position.
- Ranges: one weight for each of the 1,326 hands of a rival, multiplied at each action by how well the hand fits it.
- Advice: the value of folding, calling and three to five raise sizes in the current betting round. Later rounds enter only as a fixed discount on equity, a raise is assumed to be called by the one most likely caller, and tournament prizes are not considered. It is a guide against these bots, not an equilibrium solution.
- Forecast, ranges and advice use the public actions and the player's own cards. Two tests hide the bots' cards and styles and require the same answer.

**Checked.** `node tests.js` in the folder (hand order and ties, blinds, minimum raise, side pots, split pots, odd chip, elimination order, chip conservation over hundreds of bot hands, tournaments to the end). A simulation of 800 hands with eight bots: the forecast with the profile beat the average-player forecast in squared error for all eight, and matched the action in 55% (maniac) to 84% (rock) of the cases. The page was played by a script in headless Chrome: cash with 2 and 6 seats, a tournament with 9, and a 420-pixel window.

**Not checked.** No person has played it, and nobody has listened to the sounds. Browsers other than Chrome were not tried.
