# The agent's tools (`src/tools/`)

The katana agent's tools live in `src/tools/`, one file per tool or small family, and the table in
`src/tools/table.c` is the only list the dispatcher accepts (plus the tools of the connected MCP servers).
Background commands go through `Bash` with `run_in_background`, `Monitor` and `TaskStop`.
Recipes are read through `Skill`; the memory file and `katana memory` stay, and a session can also write to it
with the `Remember` tool (`src/tools/table.c`, over `tool_remember` in `src/agent/memory.c`; 2026-11-29, stress-test
finding F7: without it a model asked to remember something had nothing to call).

Design: one shell tool that keeps its working directory, whole-file and exact-snippet file tools with a
"read before you change" rule, search with output modes, a task list edited item by item, and the less common tools
listed by name with their required arguments and called directly (no loading step; a wrong call returns the tool's usage).

## Status (2026-11-21)

Every tool has a test script in `tools/tooltest/` that runs it without a model
(`./katana tool <Name> '<json>' [<Name> '<json>' ...]`; several pairs run in one process).

| File | Tools | Checks |
|---|---|---|
| `bash.c` | `Bash`, `TaskStop`, `Monitor`, `SendInput` (`sendinput.sh`) | 49 |
| `read.c`, `write.c`, `edit.c`, `notebookedit.c` | `Read`, `Write`, `Edit`, `NotebookEdit` | 125 |
| `filewalk.c`, `grep.c` | `Grep` (`filewalk.c` keeps only the pattern matcher, the file list and the growing text buffer that `Grep` and the UIOE file connector use) | - |
| `regex.c` | the regular-expression engine used by `Grep` | 415 |
| `src/compute/chain_*.c` | `ChainLab` (blockchain and distributed systems, computed locally; `docs/compute/blockchain.md`; `chain.sh`, `katana chaintest`) | 10 + chaintest |
| `symbols.c` | `Symbols` (def, refs, callers, callees, uses, outline, at, deps, impact, flow, tree over the symbol index; work in `src/coder/symtool.c`) | - |
| `auth.c` | `AuthRef`, `AuthCheck` (`docs/auth.md`; work in `src/auth/`, catalog in `data/coder/auth/`, `auth.sh`) | see `auth.sh` |
| `find.c`, `findgraph.c` | `Find` (navigation: index, search, references; added 2026-11-22) and its file graph, sparse activation and neighbour note | 59 |
| `webfetch.c`, `websearch.c` | `WebFetch`, `WebSearch` | 45 |
| `tasks.c`, `askuserquestion.c`, `planmode.c` | `TodoWrite`, `AskUserQuestion`, `EnterPlanMode`, `ExitPlanMode` | 80 |
| `agent.c`, `messages.c`, `workflow.c` | `Agent`, `SendMessage`, `ListAgents`, `SubagentHandback`, `Workflow` | 42 |
| `mcpres.c`, `toolsearch.c`, `skill.c`, `reportfindings.c` | `ListMcpResourcesTool`, `ReadMcpResourceTool`, `WaitForMcpServers`, `ToolSearch`, `Skill`, `ReportFindings` | 71 |
| `table.c` (`ct_remember`, over `agent/memory.c`) | `Remember` (`memory.sh`) | 7 |
| `worktree.c`, `powershell.c`, `notify.c` | `EnterWorktree`, `ExitWorktree`, `PowerShell`, `PushNotification`, `SendUserFile`, `EndConversation` | 61 |
| `lsp.c` | `LSP` | 39 |
| `schedule.c` | `CronCreate`, `CronDelete`, `CronList`, `ScheduleWakeup` | 156 |
| `src/organizer/` | `Organizer`: tasks, reminders, calendar, notes, contacts, routines ([`organizer.md`](organizer.md)) | `organizer.sh` |
| `render.c` | `Render` (2026-11-24: `katana render generate` for an image and a request; `from` starts from an earlier picture, `region`/`mask`/`expand` redraw only part of it, `docs/render.md`; `tools/tooltest/render.sh` and `imageflow.sh`, fake engine via `KATANA_RENDER_BIN`; not in the prompt declarations) | 21 |
| `calc.c`, over `src/compute/` | `Calc` (2026-12-27: exact and numeric calculation, `docs/compute.md`; `calc.py` compares it with python3 on random cases) | random |
| `hardware.c` (over `src/hw/`) | `Hardware` (2026-12-27: the machine's CPU, SIMD extensions, cores, caches, NUMA and GPUs with what they mean for code; notes per architecture and example kernels with vendor sources, `docs/hardware.md`; `tools/tooltest/hardware.sh`; not in the prompt declarations) | 81 |
| `src/video/tool.c`, over `src/video/` (module `video`) | `Video` (2026-12-27: recorded video files: metadata, timeline, questions answered from batches of frames outside the conversation; `Read` of a video gives the first two; decoder is the plugin `plugins/ffmpeg`; `docs/video.md`; `tools/tooltest/video.sh`; not in the prompt declarations) | 81 |
| `targets.c`, `skillpack.c` | `Targets` (what this machine can compile C and Rust for, project templates, `docs/targets.md`) and the built-in skills `build-*`; `targets.sh` | 116 |
| `codegen.c` | `CodeGen` (a code spec in, checked and tested code out, in Python, JavaScript, TypeScript, C or Go; new file or change by symbol; `KATANA_MODULES=-codegen` turns it off; work in `src/coder/codegentool.c`, see `docs/codegen.md` 9; `tools/tooltest/codegen.sh`) | - |
| `crypto.c` | `Crypto` (2026-12-27: encodings, compression, hashes, ciphers, signatures, RSA and curves of `src/compute/`; `docs/compute/crypto-classic.md`; `crypto.sh`; listed by name, not declared) | 147 |
| `src/compute/phys_*.c` | `Physics` (2026-12-27: numerical physics by problem name, `docs/physics.md`; `tools/tooltest/physics.sh`; not in the prompt declarations) | 20 |
| `src/compute/quantum_tool.c` | `Quantum`, `QuantumPhysics`, `PostQuantum` (2026-12-27: quantum simulator and simulated key distribution, quantum physics and mathematics, post-quantum cryptography; `tools/tooltest/quantum.sh`; see `docs/compute/quantum.md`; listed by name, not in the prompt declarations) | 79 |
| `src/defense/av_tool.c` | `MalwareDefense` (2026-12-27: malware scan, startup check, ransomware detector, quarantine and catalog of `src/defense/`, `docs/malware.md`; 2026-12-28: static analysis in depth, behaviour of running programs, changed files, prevention report, ATT&CK techniques and search; changes to files always ask the user; module `malware`: `katana module off malware` turns it off; `tools/tooltest/malware.sh`; listed by name, not in the prompt declarations) | 23 |
| `src/defense/net/tool.c` | `NetDefense` (2026-12-27: one tool with `op`: audit of this machine, logs, captures, own intrusion rules, web code review, own site, threat model, attack catalog; `docs/network-defense.md`; module `netdefense`, needs `auth`: `katana module off netdefense` turns it off; `tools/tooltest/netdefense.sh`) | 169 |
| `advancedmath.c` | `AdvancedMath` (2026-12-27: one tool, `op` plus that operation's arguments, over the exact math of `src/math/`, `docs/math.md`; `KATANA_MODULES=-math` turns it off; `tools/tooltest/advancedmath.sh`, which also runs the 233 cases of `katana mathtest`) | 12 |
| `dissect.c`, over `src/forensic/` | `Dissect` (2026-12-27: any file bit by bit, read-only, with x86 and arm64 disassembly, `docs/forensic.md`; module `forensic`; `tools/forensictest/run.sh`; listed by name, not declared) | - |
| `audit.c`, over `src/audit/` | `Audit` (2026-12-27: security and reliability defects in source code, read-only, `docs/audit.md`; module `audit`, also `katana audit`; `tools/audittest/run.sh`; listed by name, not declared) | - |
| `src/audio/asr_tool.c` | `Transcribe` (speech in a WAV file to text with time stamps, `docs/asr.md`; module `asr`; needs weights supplied by the user) | - |
| `../studio/tool.c`, over `src/studio/` | `Studio` (2026-12-27: a whole game from a description, built, checked, played and repaired by the program; `docs/studio/architecture.md`; `katana module off studio` turns it off; `tools/tooltest/studio.sh` and `tools/studiotest/run.sh`; listed by name, not in the prompt declarations) | - |
| `../studio/tools.c`, `../studio/<part>/tool.c` | `StudioParts`, `StudioCompare`, one per drawing technique (`StudioClusters`, `StudioDisplacement`, `StudioCurves`, `StudioSplats`, `StudioVolume`, `StudioParticles`, `StudioLayers`, `StudioCloth`), `StudioCharacter`, `StudioFivem`, `StudioVehicle`, `StudioGenerate`, `StudioHair`, `StudioLight`, `StudioMechanics`, `StudioTest`, `StudioModel`, `StudioFinish`, `StudioAnimation`, `StudioScene`, `StudioExport`, `StudioMaterial`, `StudioPhysics`, `StudioSound`, `StudioRender` (2026-12-27: one per capability; the ones not built yet say so; `docs/studio/tools.md`); `GameProject`, `GameThing`, `GameChapter`, `GameMission` (`docs/studio/director.md`) | `studio_tools.sh`, `studio_vehicle.sh`, `studio_director.sh` |
| `src/games/tool.c` | `Poker` (2026-12-27: one tool, `op` plus that operation's arguments, over `src/games/poker_*.c`, `docs/poker.md`; study only, never a live game; module `poker`, needs `math`: `katana module off poker` turns it off; `tools/tooltest/poker.sh`, which also runs the known-answer cases of `katana poker selftest`) | 25 |

Measured: the 1251 checks pass; `tools/traintest/run.sh` passes, including a whole-loop run with the tiny test model
and the mock teacher with this set (Write, Edit, Bash with the working-directory reset, Grep).

The prompt declares 11 tools (the lean list of `docs/tools-review.md`): `Bash`, `Read`, `Edit`, `Write`, `Find`, `Symbols`,
`Grep`, `TodoWrite`, `AskUserQuestion`, `WebSearch` and `WebFetch`, and lists the rest with their required arguments, to be
called directly by name (see "Direct calls" below; `Skill`, `ToolSearch` and `SubagentHandback` are not listed: skills are named in
the environment block, `ToolSearch` is only a keyword search, the hand-back exists only inside a sub-agent). File names are found with `Find` or `Bash ls`, changes in many places are `Grep` plus
`Edit` (`replace_all`) or a `Bash` script, and the plan is `TodoWrite`. Tools added later (`Remember`, `Render`, `CodeGen`, `Targets`,
`Crypto` and others) are listed by name like the other less common ones. The teacher takes its tool list from the
prompt, so it follows the switch.

The declarations in the prompt are a short form kept in `src/tools/table.c` (`g_ct_short`): the system prompt is
8.8k characters (19k with the full descriptions).
`ToolSearch` returns the full description and schema of any tool.

## Calc (2026-12-27)

`Calc(expression, digits?, timeout_ms?)` computes what the model would otherwise work out by itself: arithmetic, percentages, dates, units,
statistics, algebra, calculus, numeric methods. It is listed by name, and one line of "How to work" tells the model to use it for every
calculation. Language, functions and limits: `docs/compute.md`. Not measured: no run with a model, so how often the models call it is unknown.

## Algorithms: RunAlgorithm and AlgorithmRef (2026-12-27)

Two tools that are not declared in the prompt; they appear only by name in the "more tools" line. Both are on by default;
`KATANA_MODULES=-algorithms` removes them from the prompt. Test: `tools/tooltest/algo.sh ./katana` (no model).

**`RunAlgorithm(algorithm, input?, file_path?, offset?, limit?)`** (`src/compute/algo_*.c`) runs an algorithm over data
given by the user, so the model does not have to simulate it: `sort`, `search`, `kth`, `count`, `shortest_path`,
`topological_sort`, `max_flow`, `mst`, `components`, `knapsack`, `coin_change`, `longest_increasing_subsequence`,
`interval_scheduling`, `lcs`, `edit_distance`, `find`, `common_substring`, `palindrome`, `word_frequency`, `anagrams`.
Calling it with only `algorithm` returns the input shape of that algorithm; an unknown name returns the list. Numbers are
fixed-point decimals (9 places, magnitude up to 1e18): sums of weights and values do not round, and a number that cannot
be kept exactly is refused. Text positions are in characters. `file_path` takes a JSON object with the same fields, or a
plain text file (one value per line). Limits: 200000 items, about 3e7 dynamic-programming cells, 5000 nodes for max flow.

**`AlgorithmRef(query, language?)`** (`src/compute/algo_ref.c`) is a catalog of structures and algorithms to consult before
writing one: complexity, when to use it, when not to, and a reference implementation in C, Python or JavaScript. The data is
in `data/coder/algo` (`catalog.txt` and `advanced.txt`, plus one file per entry in `c/`, `py/` and `js/`). The part of each file after the `--- tests ---` line holds its tests and is not shown. The query is a
name or a problem, in English or Portuguese; the search also uses the concepts of the pattern base
(`data/coder/kb/concepts`). `KATANA_ALGO_DIR` overrides the folder.

Not measured: no run with a model, so it is unknown whether the models call these tools from the name alone.

## Direct calls (N7, 2026-12-03)

Real log (`~/.katana/agente.log`, last 7 days, 821 calls): 118 calls (14%) were `ToolSearch`, each a full model turn (about 70 s on
this machine), even `select:Write`, `select:Read` and `select:Bash`. Now no tool needs a loading step:

- **Prompt.** The "more tools" line lists every tool of the table that is not declared, with its required arguments, `...` when it
  has optional ones: `TaskStop(task_id), Monitor(command, description, ...), ..., Remember(fact), ...` (`ct_sig`, `ct_sigs` in
  `table.c`). `ToolSearch` is no longer declared.
- **Argument check against the full schema** (`ct_check_args` in `table.c`, before every tool of the table): a number or a
  true/false argument with another value (`limit: "abc"`) is refused before the tool runs, with the usage. A missing required argument
  or a name the schema does not have does not block (some tools accept another shape); if the tool then fails, its error is followed
  by `wrong arguments for X: missing ... / Y is not an argument of X` and the usage. An unknown argument on a call that works gets
  `[katana: Y is not an argument of X and was ignored; its arguments: X(a, b?, ...)]`.
- **Usage on the first error.** The usage (`Usage of X:` first sentence of the description, then each argument with type,
  `required` and its description, cut at 110 characters; `ct_usage`) follows the first error of a tool in a conversation, for tools
  outside the lean list (the lean ones are declared, or trained into the model). MCP tools: the first error of a tool carries
  `[katana: arguments of X: <schema>]`.
- **`ToolSearch`** stays for a keyword search, a question about a tool's description, and the full schema of an MCP tool whose card is
  cut. `select:` of a tool of the table still answers (no turn is saved once the call is made, so the answer is useful), with
  `[X: no ToolSearch is needed before a call. Call it directly by name; ...]`.
- **Constrained decoding** (`callgrammar.c`) takes every tool of the table with its full schema first; a tool the prompt also declares
  keeps the full set of properties, but the required list and the free-text properties are those of the short declaration (what the
  model read). Found on the way: the scan of the `<tools>` block stopped at the phrase "within <tools></tools> XML tags" of the
  prompt and found no tool at all, so the declared required lists were never applied.
- **Curriculum.** `x-tools` and `x-rare` call the tools directly (no `ToolSearch select:` before, no "get the tool" plan step; the
  `sel` column of `x-rare` is gone); `curriculum check` rejects a `ToolSearch select:` of a table tool followed by a call to it; the
  coverage tier of `ToolSearch` is C. `x-concept` (a question answered from a tool's description) and `mcp-schema` keep their `select:`.
- Prompt sizes (`katana agentsys`, bytes, same machine): qwen 10650 -> 10556, json 10422 -> 10328, glm 10489 -> 10395,
  gemma4 9710 -> 9630.
- Test: `tools/tooltest/directcall.sh` (38 checks), `katana calltest` (149, 7 new for direct calls). Nothing measured with a model.

Not measured, not done:
- No run with Qwen3.6 or Gemma 4 yet: the effect of this set on the local models is unknown.
- Run end to end in the agent loop without a model (`tools/tooltest/e2e.sh`: tiny model plus a scripted teacher
  program): delivery of scheduled prompts and session mail, `SubagentHandback` inside a sub-agent (its text comes from
  the `KATANA_TEST_SUB_OUTPUT` hook), `SendMessage` continuing a sub-agent, `LSP` against a fake server,
  `EndConversation`. `tools/tooltest/lsp.sh` also tries a real clangd: symbols and diagnostics pass, `goToDefinition` returned
  nothing on 2026-12-27 (not investigated). Servers other than clangd are tried by `tools/tooltest/lsp_real.sh`. Not exercised: `PowerShell` with a real `pwsh`.
- `EndConversation` stops the turn: later calls of the same turn do not run, nothing more is generated, and it is
  refused inside a sub-agent. The interface gets `END <reason>`; a turn the agent starts by itself (scheduled prompt,
  session mail) is announced with `WAKE <origin><TAB><text>`.

## LanguageGuide and the check after an edit (2026-12-27)

`LanguageGuide(language, topic?)` returns a short guide to write one of 14 languages well. `Write` and `Edit` also compile or lint
the file when the tool of the language is installed, and say what to install when it is not. Everything about it, including what
was not tested, is in `docs/languages.md`. Off: `KATANA_MODULES=-languages` (all), `KATANA_LANGCHECK=0` (only the check).

## Contract

```c
static const char CT_X_DESC[]  = "...";   /* description shown to the model */
static const char CT_X_PROPS[] = "...";   /* JSON schema properties, without the outer braces */
static const char CT_X_REQ[]   = "...";   /* required names */
static void ct_x(const char *js, const char *end, char *out, size_t cap);
```
`src/tools/common.c` has the argument readers (`ct_str`, `ct_int`, `ct_bool`, `ct_has`: top-level keys only) and
the record of files seen in the conversation (`ct_seen_mark`, `ct_seen`). `src/tools/table.c` has the table, the
dispatcher, the declarations for the prompt and the hooks the agent loop calls (`ct_session_reset`, `ct_read_line`,
`ct_end_check`). The result is text in `out`; an error starts with `error: ` and tells the model what to do next.

**Token limit per argument (2026-12-08).** Every argument of a tool call has a token limit enforced by the call
grammar (`src/agent/callgrammar.c`, `cg_field_cap`): 16384 for file contents and long texts (`Write.content`,
`Edit.old_string/new_string/edits/insert_after`, `NotebookEdit.new_source`, `Workflow.script`, `ExitPlanMode.plan`,
`Agent.prompt`, `SubagentHandback.message`), 4096 for commands and prompts (`Bash/PowerShell/Monitor.command`,
`SendInput.text`, `SendMessage.message`, `CronCreate/ScheduleWakeup.prompt`, `WebFetch.prompt`,
`Render.request/brief`, `Physics.input`, `ReportFindings.findings`, `AskUserQuestion.questions`, and any argument of a tool outside the
table, such as MCP tools), 1024 for everything else (paths, patterns, queries, `TodoWrite.todos`, ...). Past the limit
only the closer of the argument, of the call and of the turn can be generated (no new argument, no new call), and the
loop does not run the cut call; the model gets:
`error: the `<argument>` argument of <Tool> passed the limit of N tokens and was cut, so NOTHING was run. Send it again,
shorter; for a long file write the first part with Write and append the rest with Bash (cat >> file <<'EOF').`
Calls earlier in the same turn run normally. `KATANA_CALL_FIELD_MAX=N` sets one limit for every argument; 0 turns it off.

## The tools

### Bash, TaskStop, Monitor, SendInput
`Bash(command, timeout, run_in_background, description)`. A new shell per command; the working directory persists
between calls when it stays inside the agent's folder (otherwise it is reset and the result ends with
`Shell cwd was reset to <dir>`); environment variables do not persist. `timeout` in milliseconds, default 120000,
ceiling 600000. At the timeout the command is moved to the background (a command starting with `sleep` is killed)
and the result gives a task id and the output file. Output goes to a file: a successful result comes inline up to
about 30000 characters, above that the file path and a 2000-character preview; a failed result inline up to about
10000, otherwise head and tail. Exit code 1 is not a failure for `grep`, `rg`, `find`, `diff`, `test`, `[`,
`git diff`, `git grep`. `run_in_background` returns at once with a task id; `TaskStop(task_id)` stops it.
`Monitor(command, description, timeout_ms)` starts a command in the background with a deadline (5 min default,
30 max) and returns the output file; lines are not delivered as events yet.

**Terminal, questions and secrets (2026-11-25).** Every `Bash`, `run_in_background` and `Monitor` command runs in its own
pseudo-terminal (`posix_openpt`; stdin, stdout and stderr are the terminal, the shell is the session leader and the
terminal is its controlling tty, so programs that read `/dev/tty` work too). A small copier process (`ctb_pump` in
`src/tools/bash.c`, its own session, ignores SIGINT/SIGHUP) reads the terminal and appends to the output file with terminal
escape sequences removed (CSI color/cursor, OSC titles, charset switches), `\r\n` turned into `\n`, a lone `\r` (progress
bars) turned into a line break and other control bytes dropped; it exits when the last process lets go of the terminal.
The child environment adds `TERM=dumb` and `NO_COLOR=1`, keeps `GIT_TERMINAL_PROMPT=0` and `PAGER=cat`, and the terminal is
200x50 with `ONLCR` off. If the terminal cannot be opened, the command falls back to stdin from `/dev/null` and output
straight to the file.

**Trash instead of real deletion (2026-11-29, F4 of the stress test).** When the whole `Bash` command is a single
`rm` invocation (optionally `-f`, `-r`/`-R`, `-v`, `--force`, `--recursive`, `--verbose`, `--`), with every target
inside the working folder (or a folder already liberated this session) and either existing or covered by `-f`,
`ctb_trash_rm` (`src/tools/bash.c`) moves the targets to `~/.katana/trash/<timestamp>-<pid>-<seq>/` instead of
deleting them, and the result names where each one went. Entries older than 7 days are removed for good the next
time any such `rm` runs (`trash_cleanup`). Nothing is asked and nothing is blocked: this is a safety net against an
accidental "delete the important files", not a new confirmation step. Real coverage, stated plainly: anything
outside that one shape — chained with `;`/`&&`, a pipe, command substitution, a redirection, a subshell, a
variable, brace expansion, a glob, an unrecognized flag, `-i`, a target outside the working folder, or a target
that does not exist without `-f` — runs exactly as before, with no net (`find -delete`, `xargs rm`, a script that
calls `rm` internally, and `rm a; rm b` all fall outside it and really delete). `trash_move` tries `rename()` first
and falls back to a recursive copy-then-remove on `EXDEV` (home and the working folder are commonly different
filesystems). Test: `tools/tooltest/trash.sh`.

Question detection: while waiting, after `KATANA_PROMPT_WAIT` ms without new output (default 2000, 300 to 30000), katana
looks at every thread of every process in the command's session (`/proc/<pid>/stat` for the session,
`/proc/<pid>/task/<tid>/syscall` and the fd link; x86-64 and arm64). A thread blocked in `read` on the terminal (or
`/dev/tty`) is a question. A process whose sleeping threads are all in `nanosleep`/`clock_nanosleep`/`wait4`/`waitid` (a
`sleep`, a shell waiting for its child) is only counting time: not a question. Any other wait (`sigsuspend`, `futex`,
`epoll_wait`, `poll`, as in multi-threaded tools whose main thread parks in `sigsuspend` and whose reader thread polls stdin)
means "cannot tell", and then the last output line decides: it counts as a question when the output does not end with a
newline and the line ends with `:`, `?`, `]`, `)`, `>` or names a prompt (`password`, `passphrase`, `[sudo]`, `PIN`, `code`,
`token`, `login`, `username`, `(y/n)`, `[Y/n]`, `select`, `path to`, `enter`, `choose`). Chosen criterion for false
positives: `sleep 4`, `printf Loading:; sleep 5` and a loop that prints `Loading:` every second are not questions (sleep
only, or output keeps changing); a program that prints a line ending in `:` without a newline and then computes silently
in a `futex`/`poll` wait for longer than `KATANA_PROMPT_WAIT` is still taken for a question (known limit; the model sees it
with its context and can just wait or read the output file). A program that reads its terminal with no prompt (`cat` with
no file) gets a question with an empty prompt.

A question does not wait for the timeout: the command becomes a background task (it keeps its terminal). A background task
(`run_in_background`, `Monitor`, or a command already moved to the background) that stops at a question unseen by the model
gets a note at the end of the result of the next tool call (`ctb_bg_note`, called from `ct_dispatch`):
`[background task <id> (<command>) stopped at a question]` plus the block below. A task that keeps waiting at a question
with no new output for `KATANA_PROMPT_MAX` seconds (default 900) is stopped by the job poll; stopped and finished tasks are
cleaned as before (job table, exit handler, reaper).

Answering a question works in three levels, in this order:

1. **What katana already knows (deterministic, no model).** The result carries `[waiting for input: "<prompt line>", task
   <id>]`, the prompt context (the last 12 lines, up to 800 bytes, as `[prompt context (last lines of the output): ...]`
   when the output shown does not already end with them: a prompt like `Path to Tool.xip:` only makes sense with the line
   before it) and `[hints found by katana (nothing was typed): "<value>" (<note>); ...]` (`ctb_hints`): for a path prompt
   (`path`, `file`, `directory`, `folder`, `location`, or a file name in the prompt), the files named or with the extension
   named in the prompt (or the 3 lines before it) found in the shell folder, `~/Downloads`, `~/Desktop` and the home folder
   (no recursion; same name first, then newest; with the size); for a user/login/e-mail prompt, the system user name and
   `git config user.email`; for a yes/no prompt, the bracketed default first. Secret prompts get no hints. Katana never
   types a hint by itself.
2. **The model answers.** The block ends with the policy: answer with `SendInput(task_id, text)` only when the value is
   known (the user said it, it is in the files, or a hint fits); otherwise call `SendInput(task_id, ask_user=true,
   ask="<short question>")` instead of guessing or running the command again; never type secrets. When the same prompt
   comes back right after the model's answer, the next block says so (`[the same question came back after your answer:
   ...]`).
3. **The user types.** With `ask_user=true`, for a secret prompt, or automatically when the same prompt comes back a second
   time after the model's answers, katana asks the user (`input_ask`, `src/agent/sudo.c`). With the desktop (`KATANA_UI`) it
   emits `\x01ASKINPUT <id> <masked 0|1> <prompt line>\t<model question>\t<context>\t<hints>` (context with `\n` and
   `\\` escaped; hints separated by `\x1f`, best first; none when masked) and reads one line back: `\x01ASKINPUT
   <id>\t<text>` or `\x01ASKINPUTCANCEL <id>`. In the terminal it shows the context and hints and reads `/dev/tty` (echo
   off when masked; an empty line takes the first hint; gives up after `KATANA_PROMPT_MAX` seconds). With neither
   (headless) it cancels. A non-secret answer is written to the terminal and comes back to the model as `[user answered:
   "<text>"]`, so it learns the value. A cancel sends Ctrl+C to the program (`[input cancelled by the user]` in the output).
   The time the user takes does not count against the timeout.

Secrets: a question is a secret when the terminal has echo off in line mode (what password readers do) or the prompt line
mentions a password, passphrase, `passwd`, PIN, OTP, 2FA, code, token, secret, verification or one-time. Katana does not
hand a secret question to the model: it asks the user at once (level 3, masked). The text is written straight to the
command's terminal with echo turned off during the write (and turned back on 0.3 s later if it was on), so it never
reaches the output file; the output gets `[secret entered by the user]` (or `[secret cancelled]`, and Ctrl+C is sent to the
command). Up to 3 secret questions per wait are asked; the next one is cancelled. The secret is kept only in a static
buffer that is wiped after the write: it is not in the tool result, `agente.log`, the `\x01TOOL`/`TOOLOUT`/`TOOLLIVE`
markers, the desktop session files or any error message. The HTTP agent API (`src/app/agentapi.c`) has no input dialog: it
answers `ASKINPUTCANCEL` and emits a `secret_refused` (masked) or `input_refused` event.

**`SendInput(task_id, text, newline=true, eof=false, ask_user=false, ask)`** writes into the task's terminal (at most 4096
bytes; `eof` adds Ctrl+D, end of input for a program reading the terminal). `ask_user=true` (no `text` needed) hands the
question to the user (level 3) with `ask` as the question shown to them. If the task is sitting at a secret question, the
model's text is wiped unused and the user is asked instead. After writing it waits like `Bash` does, until the task exits,
stops at its next question (`[waiting for input: ...]` again) or 20 s pass, and returns the new output (echo of what was
typed included, for non-secret text). Errors: no such task, task finished, task without a terminal, terminal not taking
input after 2 s. The typed text is replaced by `***` (`job_redact`, `src/agent/jobs.c`) in the action log (`agente.log`),
the `\x01TOOL` marker and the headless event stream, and the desktop shows only "Respondendo ao comando: tarefa N"; it does
stay in the model's own conversation, like any tool argument, which is why secrets never go through `SendInput`.

**PATH.** The command's `PATH` is katana's own plus the usual user program folders that exist and are not already in it:
`~/.local/bin`, `~/.cargo/bin`, `~/.local/share/swiftly/bin`, `~/go/bin`, `~/.bun/bin`, `~/.deno/bin`, `~/.dotnet/tools`,
the newest `~/.nvm/versions/node/*/bin` and `/usr/local/go/bin` (`ctb_path`).

**Bash knows the environment (N9, 2026-12-03).** In `~/.katana/agente.log` over the 7 days before, 30 of 221 `Bash` calls
failed, and almost all of them for environment reasons rather than a wrong command: `python: command not found` (the
machine has only `python3`), `pip` refused by PEP 668 (`externally-managed-environment`), Node's `Cannot find module` for
a path that did not exist (a `.sh` run with `node`), `adb: no devices/emulators found`, and exit 143 from a
`pkill -f <pattern>` that killed its own shell. What changed:
- *The script no longer travels in the shell's command line.* `ctb_spawn` passes it in the environment variable
  `__KT_S` and runs `bash -c '__KT_s=$__KT_S; unset __KT_S; eval "$__KT_s"'`, so `pkill -f`/`pgrep -f` no longer match
  the shell running the command. Error messages, `$?`, `exit` and the `EXIT` trap behave as before.
- *Automatic rewrites, only where the meaning stays the same* (`ctb_rewrites`, `src/tools/bash.c`). When `python` is
  missing from PATH and `python3` exists, the script defines `python() { command python3 "$@"; }`. When `pip` is missing,
  it defines `pip` as `pip3`, or as `python3 -m pip` when that module exists. This happens only when every
  occurrence of the name outside quotes is in command position (`ctb_cmdpos_only`). So `command -v python`,
  `which pip`, `sudo python`, `timeout 5 python`, `xargs python` or `env python` leave the command unchanged, and the
  hint below handles them. The first line of the result says what happened:
  `` [rewritten: `python` is not installed here, so it ran as python3] ``.
  Everything else gives only a hint and never changes the command (no `--break-system-packages`, no package installs).
- *Hints that know the machine* (`cmd_hint`, `src/agent/diagnose.c`). `diag_which` searches the Bash PATH. `diag_py`
  probes `python3 -I` once per process to learn whether it is externally managed (PEP 668), whether `python3 -m venv`
  works (on Debian/Ubuntu it does not without `python3-venv`) and whether `python3 -m pip` exists. Each hint is one
  line and uses the shell's final folder (`g_diag_dir`). The hints:
  - `pip install` refused: if a `.venv` already exists, use `.venv/bin/pip install <the packages from the command>`.
    Otherwise run `python3 -m venv .venv && .venv/bin/pip install ...`, or, when venv is missing, install
    `sudo apt install python3-venv` first or use `python3-<name>`. Mention `pipx` when it is installed. Use
    `--break-system-packages` only when the user asks for it.
  - `ModuleNotFoundError`: if a `.venv` exists, run with `.venv/bin/python`. On an externally managed machine, give
    the venv route. Give the pip name when it differs from the module name (`yaml` -> `pyyaml`, `cv2` ->
    `opencv-python`, `PIL` -> `pillow`, ...).
  - `python`/`pip`/`pip3: command not found` when no rewrite ran: use `python3`, `pip3` or `python3 -m pip`, or the
    venv route.
  - Any other `command not found`: `/usr/lib/command-not-found` (Ubuntu/Debian, 3 s at most) gives the apt package
    (`sudo apt install fastboot`), or the full path when the program exists outside PATH.
  - `source .venv/bin/activate` with no venv: activation does not carry to the next call anyway, so call
    `.venv/bin/python` directly.
  - Node `Cannot find module`: for a path, say the file is not there (and use `bash` or `python3` for a `.sh` or `.py`).
    For a package, run `npm install` where `package.json` is, or `npm init -y && npm install <name>` when there is none.
  - `no devices/emulators found`, `device unauthorized` or `device offline`, even with exit 0 from `adb devices`: ask the
    user to connect the device and accept USB debugging, check with `adb devices -l`, and do not retry in a loop.
  - Exit 143 (SIGTERM): when the command has a kill, its pattern matched the process that ran it, so check with
    `pgrep -af`. Otherwise the stop came from outside the command. Exit 124 from a `timeout` inside the command: give
    it a longer limit or use `run_in_background`.
  Katana's own timeout keeps its existing message. Tested without a model in `tools/tooltest/bash.sh` (fake PATH with
  a fake `python3` that answers the probe, a fake `pip` that prints the PEP 668 refusal, and fake `pip3`, `node` and `adb`).

Engine notes after a failed `Bash` (`bash_env_hint`, `src/agent/loop.c`): output that says the command wanted a terminal or
an answer (`Operation unsupported`, `not a tty`, `no tty present`, ...) gets the `no_tty` note (answer the question with
`SendInput` when the value is known, `ask_user=true` when it is not, never type secrets, or use the flag form; check the real state first); `command not found` and similar get
`not_in_path` (the usual folders are already in PATH; find the program elsewhere and prefix PATH). Test script:
`tools/tooltest/sendinput.sh`.

### Read, Write, Edit, NotebookEdit
`Read(file_path, offset, limit, pages)`: lines prefixed with their number; 2000 lines by default; a `PARTIAL view`
notice when the range does not fit; notices for an empty file and an offset past the end; a directory and binary
files are errors with a hint; PDF, docx, xlsx, pptx and OpenDocument files as numbered text extracted in C (`pages` picks PDF pages or slides);
notebooks as cells. Marks the file as seen (not for PDF and office files, so they are not overwritten with text).
`Edit(file_path, edits)`: several changes to one file in one call, applied in order in memory, all or none, written once. `edits` is an
array of `{old_string, new_string, replace_all}` or plain text blocks (`<<<<<<<`, old, `=======`, new, `>>>>>>>`, each marker
on its own line, nothing escaped; an empty new part deletes the lines). Up to 64 changes.
`Edit(file_path, old_string, new_string, replace_all)`: exact replacement; the file must have been read (in full, or in slices
that together cover lines 1..total; a file read only in part accepts an `old_string` that matches exactly once and refuses one that matches many places);
`old_string` must occur once unless `replace_all`; non-UTF-8 files refused; result shows the changed lines; syntax
check and undo. A file with CRLF line ends is matched with the model's `\n` text (old and new are converted; in a mixed file only when the text does not match as given). After a write, what `Read` and `Find` had delivered for that file is forgotten, so the next `Read` delivers the text again.

**Edit for a small model (N8, 2026-12-03).** Built from the failures of the last 7 days of `agente.log` (Edit failed 10 of 18) and
session 20261201-193312-406, where the model sent the same `old_string == new_string` Edit 8 times (old and new were both the
heading `## O que o Landerlan diz`: the plan driver reopened the "write the protocol" step, the file was already written, the fetched
pages had been removed from the context, and the model wanted to add a section under that heading without having the content;
the error "identical; nothing to change" told it neither what to do instead nor that the file was fine). What changed:
- `Edit(file_path, insert_after, new_string)`: adds `new_string` (only the new lines) on its own line right after the line that
  contains `insert_after`; `insert_after ""` appends at the end of the file. Also allowed as an item of the `edits` array.
- `old_string == new_string` is still an error, but the message says in one line what to do: if the file is right, do not call Edit
  again (mark the step or answer); to add lines, use `insert_after`.
- **Already applied:** when `old_string` is not in the file but `new_string` is (re-sent after a success), when a replacement whose
  `new_string` contains `old_string` is re-sent (it would otherwise apply twice), or when the lines of an `insert_after` are already
  right after the anchor (or at the end), nothing is written and the result is `No change needed: ... already applied. Do not send it
  again; go on with the next step.` It is not an `error:`, so it does not count as a failure; in `edits`, skipped items are marked
  and nothing is written when all are already applied.
- **Tolerant match, unique only:** with no exact match, the old text is searched by whole lines, first ignoring spaces at line ends,
  then also the indentation; it is used only when it matches exactly one place (otherwise the error lists up to six line numbers).
  On an indentation match `new_string` is re-indented by the difference (spaces or tabs). Line-number prefixes copied from `Read`
  (`    12<TAB>`) are removed from old and new when every line has one. The result notes which tolerance was used.
- Every message ends with the next action; none invites repeating the same call. The write itself was already atomic (temporary
  file renamed over the target, batch C), for `Write` too. Tests: `tools/tooltest/files.sh` (section N8).
`Write(file_path, content)`: whole file, never appends; overwriting needs a previous read of the whole file (slices that cover it count); any size; overwriting a file that changed on disk since the last `Read` works and the result says so. Every write (`Write`, `Edit`, `NotebookEdit`, edit by symbol) goes to a temporary file next to the target and is renamed over it (the mode of the old file is kept, the original stays untouched if the write fails); when `/undo` could not keep a copy (file above 8 MB or unreadable) the result says that.
`NotebookEdit(notebook_path, cell_id, new_source, cell_type, edit_mode)`: replace, insert, delete (`new_source` is not needed to delete); untouched cells
stay byte for byte.

**Write scope (2026-11-29, F5 of the stress test).** `Write`, `Edit` (plain, `edits` and by `symbol`, including
`where=delete`) and `NotebookEdit` refuse a `file_path` outside the current working folder, with a clear `error:`
that names the folder (never a crash); `Read` is unaffected, on purpose (a model may need to read outside to get
context). `agent_write_access` (`src/agent/tools.c`) decides: `KATANA_WRITE_SCOPE=0` removes the limit for the
whole session (the old behaviour: any folder); `KATANA_WRITE_ROOTS=/a:/b` (colon-separated absolute paths) opens
extra folders for the session without removing the limit everywhere. Both are read once, from the environment the
human user set before starting katana: the model cannot widen its own scope. `Bash` is not covered (a shell
redirection or `rm` outside the folder still works as before, by the owner's design: "the user's request is the
authorization"); only the dedicated file tools gained a scope. Test: `tools/tooltest/writescope.sh`.

**Map of a large file (2026-11-22).** `Read(file_path)` with neither `offset` nor `limit` on a source or text file of a known
extension (c h cpp hpp cc js mjs cjs ts tsx py kt java go rs sh md qml ps1) that has more than 200 lines or 8 KB does not return
the whole file. It returns a header line (`[path: N lines, B bytes]`), a map of at most 60 symbols with their line numbers in
file order (functions, classes, structs and enums, markdown headings, shell functions and `# ---` section headers, the first 12
top-level `#define`s; when there are more than 60 an even sample is shown), the first 40 lines numbered, and the note
`[katana: file has N lines; this is its map and its start. Read a part with offset and limit (40 to 80 lines), or search inside it with Grep (-n -C 2).]`.
The matchers are simple hand-written line patterns (`ct_outline` in `src/tools/read.c`), a guide for where to read, not a parser.
Any `offset` or `limit` gives the old behaviour; files below the threshold, other extensions, PDFs and notebooks are unchanged;
`katana tool Read` uses the map too. The file counts as partly read: `Edit` needs a whole read, so for a large file read it
with `offset=1` and a `limit` as large as its line count first (the `Edit` error says so). If the file was already read whole
in the conversation, the unchanged/changed-part notes of the delta reading (`facts.c`) come first. Switch:
`KATANA_READ_OUTLINE_LINES=N` changes the line threshold (the byte threshold becomes 40 x N).

**Repeated identical calls.** In the agent loop (`rr_check` in `src/agent/loop.c`), when the model repeats, in the same request,
a `Read`, `Grep`, `Find`, `Symbols`, `WebSearch`, `WebFetch` or MCP tool marked `readOnlyHint` (server of the user's own configuration) with the same arguments as a
call that already succeeded, the call is not run again: the result is the note `[katana: you already made this exact call at step N
of this request; its result is above in this conversation, or listed there as removed to save context. Do not repeat it: pick a
different place to look ...]`. From the
third repetition on the note is firmer and lists what the model can still do (another part with offset and limit, `Grep` with
`output_mode` content, `-n -C 2`, `Find` or `Bash ls` for the defining file, or answer saying what is unknown). `Bash`, `Write`, `Edit` and
the other tools are not covered; any call to one of them that is not a read clears the table, because the same read may then
give another result (the delta notes take over). Failed calls are not recorded (the failure-repetition rules handle them). A new
user request starts over. Test: `tools/tooltest/loopnotes.sh` (`katana toolrun notes`).

### Grep
`Grep(pattern, path, glob, type, output_mode, -i, -n, -A, -B, -C, multiline, literal, head_limit, offset)`: katana's
own backtracking engine (`src/tools/regex.c`) over UTF-8. Syntax: `.` `^` `$` `\A` `\z` `\Z` `\b` `\B` `\<` `\>`;
classes `[...]` with `[[:alpha:]]` and the other POSIX names; `\d` (0-9) `\w` `\s` `\h` `\v` and negations; `\p{L}`
`\p{Lu}` `\p{Ll}` `\p{N}` `\p{Nd}` `\p{P}` `\p{Z}` `\p{Latin}` `\p{Greek}` `\p{Cyrillic}` and `\P{..}` (approximate
tables: Latin, Greek, Cyrillic, Armenian, Hebrew, Arabic, CJK, kana, hangul); escapes `\t \n \r \f \e \a \0 \xHH
\x{H..} \uHHHH`; groups `(...)` `(?:...)` `(?<n>...)` `(?P<n>...)` `(?>...)`; `|`; `* + ? {n} {n,} {n,m}` greedy,
lazy (`?`) and possessive (`+`); lookahead and lookbehind (lookbehind up to 255 characters, no unbounded repetition);
`\1`..`\99`, `\k<n>`; flags `(?imsx)`, `(?-i)`, `(?i:...)`; `\Q...\E`; a `{` that is not a repetition is literal.
Case folding covers accented Latin, Greek and Cyrillic. Each search call has a step budget (10 million plus 100 per
byte); past it the tool returns "pattern too slow on this input". Modes `files_with_matches` (default), `content`,
`count` (also `files`, `lines`, `matches`). Skips binary files and ignored files: `git ls-files` inside a repository,
otherwise the `.gitignore` files of the folder, its parents up to the working folder and its subfolders (`!`, `/`,
`**`, trailing `/`). Forgiving: an invalid pattern is searched as plain text; with zero matches it tries the pattern
as plain text, ignoring case and without `glob`/`type`, and says what it found; `include`, `case_insensitive`,
`ignore_case`, `context`, `regex: false`, `fixed_strings`, `literal` are accepted; a missing `path` names the only
file or folder with that name, if there is one. `KATANA_REGEX_TEST=1` with `subject` and no `path` matches the pattern
against `subject` and prints the spans (used by `tools/tooltest/regex.sh`).
Nested roots: searching from a folder does not descend into a subfolder that has its own `katana init` (marker
`.katana/coder/ROOT`) or is a linked git worktree (`.git` is a file pointing into `worktrees/`), the same decision the index
makes (`rt_skip_subdir`, `src/coder/roots.c`); this holds in both file lists (git and `.gitignore` walk). Searching with
`path` set to that nested folder (or from inside it) works normally, since it is then the root of the search.

### Find (navigation)
`Find(query, path, limit, mode)` (`src/tools/find.c`): the navigation tool. The model says what it is looking for, in
plain words and/or identifiers, and gets a few precise candidates instead of whole files. Read-only (runs in plan mode).
- `mode=search` (default): up to `limit` candidates (default 6, max 12), best first. Each one is
  `file:firstLine-lastLine` (a 40-line chunk), the symbols defined in that chunk (`defines:`; `sections:` for
  Markdown headings), the 1 to 3 lines of the chunk with the most query terms, `calls:` (up to 4 names used in the
  chunk that are defined elsewhere, with `file:line` of the definition: the outgoing edges) and `also referenced in:`
  (other files that use the symbols defined on the shown lines: the incoming edges). The answer stays under about
  1500 characters (`KATANA_FIND_CHARS`); candidates that do not fit are counted at the end. It ends with
  `Follow a symbol with Find mode=refs, or Read a part with offset and limit.`
- `mode=refs` with a symbol name in `query`: where it is defined (exact case first, then any case) and the lines
  that use it, grouped by file (definition file first, documentation last), each use with the function it is in
  (`301 (in onMessage): ...`), up to `limit` files and 3 lines per file.
- `path`: a subfolder or one file of the working folder (filters the results); a folder outside the working folder
  gets its own index.

**Index (the coder store; `docs/code-index-lifecycle.md`).** `Find` keeps no index of its own. It reads the coder store (`<root>/.katana/coder/store` or the home index, see `katana coder status`) and the files
themselves; `Find` writes no cache file and makes no walk of the tree (the only update is the shared
`index_ensure`, which creates the coder index on the first call in a folder and keeps it current, as `Symbols` and the coder layer
already did). Per call (`src/coder/findstore.c`):
1. *Candidates.* The query is tokenised as always; for each term the lexicon of the store gives the files that have it (normalised
   and original spelling keys, search fields path, name, word, part). A file-level BM25F over those postings (path and name weigh 3,
   word 1, part 0.5; coverage bonus; the same documentation, config and test factors as the ranking) picks the best 100 files
   (`KATANA_FIND_CAND`, 10 to 300). Added to them: the files the coder name and text engine suggested for the question (`CoderHits`, up to 12) and
   the files that define a name equal to a query term (symbol index, so a common word such as `list` still reaches the file that defines `list`).
2. *Mini-index.* Only those files are read from disk, cut into 40-line chunks and tokenised with the same code as before (path, symbol
   names, body fields); the usual ranking runs over them. The idf uses estimates of the whole project: document frequency of the term in the
   store lexicon (files) times the chunks per file seen in the candidates; the term table is kept between calls (so the per-request state
   keeps working) and the chunk postings of recently read files (300 files, keyed by path, mtime and size) are kept in the process, so a second
   question about the same files neither reads nor tokenises them again.
3. *Graph.* The file graph is a section of the store (`STS_GRAPH`, `src/coder/graph.c`) derived from the levels already indexed, not from
   the files: `sym` edges join the references and the definitions of the symbol index (and, for the same defined names, the files whose text
   has the name, from the lexicon, because comments, strings and properties are not references); `path` edges are the imports resolved to files
   (N3) plus files that name another file with its extension (lexicon again); `rare` edges join files that share a name that is referenced in 2 to 4
   files and defined nowhere, or a text key (event, route, environment variable, config key) found in 2 to 4 files; `co` edges come from `git log`.
   The crawler writes it when its queues are empty (`graph_on_quiet`); a `Find` on a folder whose graph is missing or no longer matches
   the documents (one signature over content hashes, so compaction does not invalidate it and an edit does) derives it in the same call, up to
   `KATANA_FIND_GRAPH_MAX` files (default 30000; above that an older graph is used as it is), and saves it. Neighbours that enter the answer through an edge (and the file they came from) are read and added to the
   mini-index for the chunk, the symbols and the `why:` line. The neighbour note in the agent loop reads the graph from the store and never
   creates an index or a graph.
`calls:`, `called by:`, `links:` and `next:` still come from the symbol index; `also referenced in:` now lists files with real references to the
symbols defined on the shown lines (documents of plain text are not listed: they have no references). `mode=refs` is answered by the symbol index
and, when it does not know the name, by the text path over the files that contain it (up to 300, from the lexicon). A first call in a folder without an
index creates it (a few seconds for a large folder) and answers. If the coder index cannot be created or read the call falls back to the old
index of its own. `KATANA_FIND_TIME=1` prints the times (index, candidates, mini-index, graph and where it came from).
`KATANA_FIND_DEBUG=1` also prints the candidate scores and the activation.
Memory: nothing of the project stays in the heap except the term table, the 300 recent files and the graph rows of the call (the segments are mapped
and shared with the crawler and other sessions). The output format (lines, budget, request state, dedupe, next page) is unchanged.
Known difference from the old ranking: only the candidates enter the chunk-level ranking, so a file that does not reach the candidates is never scored
(`KATANA_FIND_CAND` raises the number); the idf is an estimate; the graph has fewer text-only edges for languages without import resolution.
If the coder index cannot be created, `Find` answers with an error: there is no second index.

**Chunk index (built per query over the candidate files).** Files come from the store catalog (which applies `.gitignore` as `Grep` does); `Find` skips `.git`, `node_modules`, `build`, `dist`, `vendor`,
`.katana`, `target`, `.venv` and similar folders, files above 300 KB, binary files (a NUL byte in the first 8 KB) and
extensions that are not source or text (c h cpp hpp cc glsl comp js mjs ts tsx py kt java go rs sh md qml ps1 xml
toml yml yaml cfg txt cmake gradle swift m, a few more). Each file becomes 40-line chunks with stride 25, three fields per chunk: path,
names of the symbols defined there, body. Terms: accents folded, each identifier kept whole (`listSessions` ->
`list_sessions`) and split (camelCase, snake_case), lower case, stop words removed, simple stemming. Symbols come from
per-language line rules (functions, classes, structs, `#define`, typedefs, globals, JS `const x = () =>`, methods,
Python/Go/Rust/Kotlin/Java definitions, shell functions, QML `id:`/`property`/`signal`, PowerShell functions,
Markdown headings). The reference graph is the inverted index itself: the whole-identifier term leads to every chunk
that names it; one-part names are confirmed word by word in the file text.

**One entry point for search (decided by katana, not by the model).** The model has one rule: `Find` first, `Grep`
only for an exact pattern, `Find` or `Bash ls` for file names. `Find` looks at the question and picks the channel:

| Question | Channel | What is added to the usual answer |
|---|---|---|
| text in double quotes (3+ characters) | literal check by the coder engine, files are re-read | `Literal text found:` with `[confidence high] file:line: text`, or `NOT FOUND (literal): ...` |
| one identifier or file name (has `_`, `.`, `/` or camelCase) | exact lookup by the coder engine | `Found by name or text (checked in the files):` with the first line that has the text, or the file named like that; with none, `NOT FOUND: nothing is named "x"` and up to 2 `[probable]` similar names or spellings |
| a description in words | the usual `Find` (BM25 + file graph); with `KATANA_CODER=full` the coder engine (exact, sub-word, BM25, trigram, literal and conceptual channels) is a second layer | with `full`: `Also from the text search:` up to 3 files the graph did not show (only `[exact]`, or `[probable]` with a concept+operation pair in the path) and `NOT FOUND in the index: ...` |

The usual candidates (file:range, `defines:`, `calls:`, `also referenced in:`) always come out whole after the added
lines; the coder lines are a few short lines, the file graph is never replaced. Coder results are kept only for files
that the `Find` index lists too (the coder index does not read `.gitignore`). `[confidence high]` means the text was found in
the file (or the file has that name); `[confidence low]` means a similar spelling or a weaker channel. There are no fixed grades: a lookup tries the exact
name first, then derived matches, then probable ones, and each result carries its confidence level. When `Find` finds
nothing, the message says what was not found.

`KATANA_CODER`: `off` = `Find` exactly as before (no coder index is created); `names` (alias `exact`) = the coder engine
only for a quoted text or an identifier/file name, without the conceptual channel; `full` (default) = also for descriptions in
words, with the conceptual channel (knowledge base).

The coder index lives in `<working folder>/.katana/coder/store` (ignored by git; `~/.katana/coder/...` when the folder
is not writable), the same store as `katana coder index`. It is created by the first query that needs it and updated
incrementally on every such query (files with a new mtime or size are read again). `KATANA_FIND_TIME=1` prints the time.
`katana coder ...` keeps working unchanged (`katana coder search` and the `Find` layer run the same engine, `cs_search_core`
in `src/coder/search.c`, which `coder_lookup` calls without printing).

*Memory.* `Find` does not search saved facts: they are a separate source (the memory file, `katana memory`); mixing the two
would return facts as if they were code locations.

**Guiding an investigation (Find as a whole).** After the BM25 score, each file score is multiplied by adjustments whose weights
are constants at the top of `src/tools/find.c` (`FD_W_*`): README and other `.md` x0.45 and config/text files x0.72 unless the
question talks about documentation, install or usage; test files (`test-*.mjs`, `*_test.*`, `tests/`) x0.55 unless the question
talks about tests; a bonus for the idf-weighted share of question terms found in symbols DEFINED in the file (`sessionId`
matches `session`), in the path, and anywhere in the file (a rare term such as the product name weighs more); a bonus for
files in the same folder as something already shown or read in this request; a bonus for the top-level folder that holds most
of the score of the best 12 files. `KATANA_FIND_DEBUG=1` prints the scores before and after. Per request (reset with the read
cursor) `Find` remembers the ranges it pointed to and the ranges `Read` delivered: a candidate whose chunk is at least half seen
is left out and listed in one `(already shown, skipped)` line, and the next candidate takes its place; a second `Find` with
(almost) the same words says so and returns the next page. The end of the answer has `next: file:lines (calls X)` /
`(callee X)`: callers and callees (from the coder symbol index) of the symbols that match the question, in ranges not yet
read ; the "linked files you have not read yet" note skips files already named there.
For each of the first three results that is code (and when the folder has a coder index), the old `calls:` line of names is replaced by
three short lines about the symbol that contains the best line: `called by: connect (grey-channel.mjs:55-78), main (...)` (callers, same
file or not, by confidence, up to 3, `(+N)`; `nothing indexed (entry point or called by name from outside)` when none), `calls: toBridge
(grey-channel.mjs:53), ...` and `links: sends "register" -> handled in channels.mjs:33` / `handles "x" <- sent from a.mjs:61` (text-key links,
see `docs/code-intelligence.md` 12.8; at most two lines, closest to the best line first). Callers/callees of a file-private symbol in
another file or of another language family are demoted, and low-confidence ones are left out when better exist. Without an index the old `calls:` line stays.
`mode=refs` with a phrase (two or more words) runs a normal search with a one-line explanation; a single name with no
definition suggests similar names from the symbol index (case and underscores, part of an identifier, edit distance).
Output target is about 3000 characters (`FD_OUT_CHARS`, `KATANA_FIND_CHARS`).

**Ranking.** BM25 per field (weights path 3, symbols 1, body 1; k1 1.2, b 0.75), a coverage bonus of 10% per distinct
query term present in the chunk's symbols or body, file score = best chunk + 0.3 x second chunk. This is the best
algorithm of the research bench (`tools/findbench/bench.py`: weights 3/2/1, bonus 5%) ported to C, with the symbol
weight and the bonus retuned by measurement. The parameters are fixed (`wp=3, ws=1, wb=1, k1=1.2, b=0.75, cover=0.1, agg=0.3, idw=1, symb=0, docpen=1`: `idw` is the weight of query terms
written as identifiers; `symb` the bonus for a chunk defining a symbol named in the query; `docpen` the factor for
documentation files when the query has identifiers). `KATANA_FIND_TIME=1` prints the times to stderr.

**Measured (2026-11-22, this machine).** Questions are commit messages, the answer is the set of files of the
commit (`bench.py REPO --n 100 --stem --uniq`; `--katana ./katana` runs the C tool with the same questions; `--uniq`
drops repeated messages, which made hit@1 swing by 15 points on one repository).

| Repository (indexed files) | Python hit@1 / @5 / @10, MRR | C `Find` hit@1 / @5 / @10, MRR |
|---|---|---|
| test repository, C++/Python, seed 1 (5349) | 62 / 81 / 90, 0.711 | 64 / 89 / 93, 0.744 |
| same, seed 2 | 66 / 91 / 97, 0.760 | 67 / 95 / 97, 0.787 |
| katana, seed 1 (991) | 53 / 76 / 84, 0.626 | 57 / 83 / 86, 0.674 |
| katana, seed 2 | 55 / 77 / 87, 0.651 | 61 / 82 / 89, 0.705 |
| greymod (314; only 83 questions) | 65 / 93 / 94, 0.762 | 66 / 94 / 94, 0.769 |

Times (C, whole `katana tool Find` process): cold index of the 5349-file test repository 1.15 s (Python bench: 18 s),
katana 0.29 s, greymod 0.08 s; a call that reuses the index 0.14 s on the large repository (load 19 ms, file listing
and stat 102 ms, invert 18 ms), 0.02 s on katana; the query itself 1 to 7 ms. Index file 18.5 MB (large repository),
5.3 MB (katana); peak memory of the process 55 MB. Tuning (k1, b, field weights, aggregation, coverage, identifier weight,
symbol bonus, documentation penalty) moved hit@5 by at most 2-3 points either way on 100 questions, within noise;
the one change kept (symbol weight 2 -> 1, coverage 5% -> 10%) was equal or better in hit@5 and MRR on all five
rows above against the ported Python parameters (e.g. test repository seed 1: hit@5 82 -> 89). Symbol bonus 0.3 and
identifier weight 1.8 made results worse; the documentation penalty did nothing measurable.

The multi-hop case (the cause is in files that do not contain the words of the question) is the reason for `calls:`
and `mode=refs`. `tools/tooltest/find.sh` replays it on the greymod tree before the fix (commit 03ee8cf, question
"why does the gkatana command not show on the phone?"): `Find "gkatana celular Grey"` -> `linux/install.sh` (gkatana
uses the same channel as the older terminal command); `Find "sessoes de terminal listadas no celular" path=bridge` -> `bridge/server.mjs:326-365`
with `calls: listSessions (bridge/sessions.mjs:132), terminalSessionIds (line 114), approve (bridge/channels.mjs:106)`
(the three files of the fix in one answer); `Find terminalSessionIds mode=refs`
-> used in `onMessage`; `Find listSessions mode=refs` -> defined in `bridge/sessions.mjs:132`, used in
`bridge/server.mjs`; `Find createChannels mode=refs` -> `bridge/channels.mjs`. No whole file is read. The tree is
a detached worktree in `GREY_BEFORE` (default `/tmp/katana-grey-before`; the test skips this part when it is missing).

Not verified: whether Qwen3.6 actually calls `Find` and follows `calls:` / `mode=refs` instead of reading whole files
(no run with the model yet). `Find` is in the core list of the system prompt (`src/agent/prompt.c`, declared with its full schema, with a short guide
to which file tool to use when); the prompt grew by about 850 bytes. Windows: not available yet.

**File graph, sparse activation and the neighbour note** (`src/tools/findgraph.c`, ported from the research in
`docs/investigation-engine.md`; no language model was run to build or check it).
- *Graph.* (The graph is derived from the store, see "Unified index" above.) Nodes are the indexed files. Four undirected edge types, stored as one CSR (int32 destination, float32
  weight, 1 byte type mask) in memory. It is built lazily, the first time a search or the neighbour note needs
  it, and rebuilt whole (all files re-read once, plus one `git log`) whenever the index changed.
  - `sym` (weight idf): an identifier used in file A and defined, by the index's symbol rules, in file B. Only code files
    (not Markdown or config); names defined in more than 3 files or used in more than max(30, 2% of files) files are skipped,
    so there are no hubs.
  - `path`: file A names file B: a path-like string ending in a known extension (matched by file name, at most 3 files
    with that name), a relative import (`'./x'`, `'../y/z'`, tried as stem, as given, and as `/index`), or a Python
    `import`/`from ... import`.
  - `rare` (weight idf / (df-1)): an identifier-like token (underscore or camelCase, 6+ letters) found in 2 to 4 files that
    is not a defined symbol.
  - `co`: files changed together. Once per rebuild, `git log --no-merges --relative --name-only -n 2000` through
    `popen`; commits with more than 40 files are ignored; weight 1/(n-1) per pair, summed and capped at 3. No git, not
    a repository: skipped silently.
  Each type is row-normalised, scaled by beta (sym 1, path 1, rare 1, co 0.5), then each row is normalised to 1.
  Measured size on the katana tree: 1003 files, 3389 sym + 1614 path + 1395 rare + 6629 co edges (258 commits), 20646 CSR
  entries, 0.2 MB, 177 ms to build. The specification predicted about 3 MB for the 4.7k-file repository (not rebuilt here).
- *Ranking of `Find search`.* Per-field BM25 as before, then: request words are dropped from the query (a short built-in
  Portuguese and English list: find, explain, why, where, project, code, file, descubra, onde, projeto, arquivo, nada...;
  if every term would be dropped, none is); the best 40 files (normalised by the best, below 0.15 dropped) become the
  active set; 2 rounds of spreading, the best 20 active files pushing `0.5 x activation x edge weight` to their neighbours,
  keeping only the best 20 new nodes (lateral inhibition); the files with activation of at least 0.15 x the maximum, filtered
  by `path`, are returned best first (default 6, max 12). No abstention and no automatic seed: the model always asks.
  A candidate that entered through an edge (and not through a text match) gets a line `   why: via <file> (symbol X)`,
  `cites the path of <file>`, `its path is cited by <file>`, `shares identifier X with <file>` or `changes together with
  <file>`, and its chunk is the one holding the symbol when known. Output format and the 1500-character budget are unchanged
  otherwise.
- *Neighbour note.* After each successful `Read`, `Grep` or `Find` result in the agent loop (`loop.c`, just before the plan
  note), `[katana: linked files you have not read yet: a (why), b (why), c (why)]` is appended: at most 3 graph neighbours
  of the file read (Read) or of the first 3 files in the result (Grep, Find), excluding the files shown in the result, files
  `Read` earlier in this request and files already named in an earlier note, only for neighbours whose summed edge weight
  is at least 0.06. No note after a repeated call, an error, or a short re-read (limit <= 80) of a file already read; at
  most one note per result and 8 per request (state reset with the repetition table at each new request).
  The index must already exist: in the default mode the note reads the graph section of the coder store of the working
  folder when there is one (it never creates an index or a graph; a folder that was never indexed gets no note); in
  the old mode it is used if the process has the old index in memory (any earlier `Find`) or if the working folder
  already has `.katana/cache` (then it is loaded once per process); the loop never creates cache files for a folder
  that never used `Find`.  `Find` with `mode=neighbors` and a path in `query`
  prints the note a `Read` of that file would get (research and test aid, not in the tool schema).
- *Limits and pending.* Portuguese questions against English code remain the biggest failure: the graph cannot bridge a
  seed that is wrong. Next experiment: a Portuguese-English term map taken from the folder itself (comments and
  identifiers) used to expand the query before BM25. The co-change edge is noisy in repositories with large commits and
  has beta 0.5. A file changed by the agent in this session is not in the graph until the next index update and rebuild.
- *Not verified.* The research numbers (R@5 15.9% to 33.0% in Python on 46 questions) were not reproduced in C; no
  comparison of the C ranking against the old ranking was run (no benchmark by the owner's decision); the neighbour note
  was exercised only through `mode=neighbors`, never inside a real agent loop with the model; whether the model follows the
  notes is unknown; Grep and Find result parsing was not run on real outputs of every output mode; Windows has no `Find`
  (stubs only); the 4.7k-file size and build time were not measured; the persisted graph was reloaded and a bad/old
  cache file was not injected by hand.

### Edit by symbol (validated edit loop)
`Edit(file_path, symbol, where, new_string)` (`src/tools/edit.c` hands over to `src/coder/symedit.c`): the same tool, so the prompt still declares 12 tools
(the short declaration of `Edit` grew by about 330 characters, about 80 tokens). `symbol` is a name, `Class.name` (also `Class::name`, `Class#name`) or
`name:LINE`; it is resolved by a fresh parse of the file with the family scanner of `src/coder/` (the disk wins, no stale index) and an ambiguous name is an
error that lists the candidates. No `Read` is needed. `where`: `replace` (default: the whole definition, header and decorators included; a leading comment in
`new_string` replaces the attached one), `body` (what is inside the braces, or the indented block in Python), `before`, `after` (insert next to it, after the
attached comments), `delete`. `new_string` is written without the symbol's own indentation; the engine indents it.

Validation runs BEFORE writing, so a refused edit leaves the file untouched (it is the automatic undo; the `~/.katana/undo` copy is made only when it writes):
1. brackets of the new region and of the whole file (mask without comments and string contents; a file that was already unbalanced is not blamed);
2. the family scanner on the new file: the symbol still exists and has the same kind (function, method and constructor count as one);
3. the language syntax tool on a temporary copy (python ast, `node --check`, `bash -n`, `php -l`, `ruby -c`, json), refusing only what the file did not already fail;
4. then the report. Every finding carries its grade, never "exact": `[structural]` (scanner facts about this file: signature changed with parameter count,
   decorators dropped, symbols that appeared or disappeared), `[derived]` (callers by equal name: same file from the new parse, other files from the symbol index; says
   when the name has several definitions), `[lsp NAME]` (only the errors the edit INTRODUCED, from a diagnostics comparison before and after, with a short deadline:
   `KATANA_EDIT_LSP_MS` 2500, `KATANA_EDIT_LSP=0` off; no server or no answer never blocks and prints nothing). `KATANA_EDIT_TIME=1` adds the milliseconds.

Languages: every family the scanner covers has symbols (replace, before, after, delete). `body` needs a brace family or Python. Brackets are checked for the brace
languages, Python, shell, PowerShell, JSON and CSS; keyword-end languages (Ruby, Lua) and markup rely on the scanner and the syntax tool only. Tested in depth on C
and Python, structurally on JS, Go, shell, Java, Rust and Markdown. Limits: a legitimate region with `#if` branches that open braces is only compared on the whole
file; a scanner limit (macros that hide braces) can refuse a good edit, then use `old_string`/`new_string`; callers by name are not name resolution; no type
inference. Tests: `tools/tooltest/symedit.sh` (with `tools/tooltest/fake_lsp.py`). Measurement against the traditional edit: `tools/editbench/bench.py`.

### Symbols (structural queries from the symbol index)
`Symbols(action, name, file, line, limit, depth, path)` (`src/tools/symbols.c`, work in `src/coder/symtool.c`): the
`katana coder def|refs|callers|callees|uses|outline|at|deps|impact` queries as one tool for the agent. Read-only (runs in
plan mode). One declaration with an `action` instead of nine tools, so the prompt does not grow: `Symbols` is in the
core list of `src/agent/prompt.c` (the lean list, 2026-11-23; it has a short form in `g_ct_short`), with one decision rule
against `Find` and `Grep` in the rules text. Nine alias tools were not added: each would cost a name in the by-name
list and a full declaration in every `ToolSearch` answer for no gain.
- `def` (`name`): where it is defined, `file:lines`, the signature line. `refs` (`name`): every occurrence by kind, each
  with the function it is in. `callers` / `callees` / `uses` (`name`): who calls it / what it calls in call order /
  occurrences that are not calls. `outline` (`file`): the symbols of a file, nested, with line ranges. `at` (`file`,
  `line`): the symbol containing the line and its enclosing symbols. `deps` (`file`): imports out and imported-by.
  `impact` (`name`, `depth` default 3, max 6): callers of callers (what a change can break). `flow` (`name` = a text key, or
  `file` [+ `line`], or nothing): links that go through TEXT, not through a call or import: who sends/emits/writes/calls a key
  and who handles/reads it (message `type` values, event names, HTTP routes, environment variables, config keys, subcommands).
  `flow name=register` lists PRODUCE and CONSUME sites (`file:line`, the enclosing function, the line) and the producer ->
  consumer LINKS with a confidence; `flow file=bridge/grey-channel.mjs` lists what that file sends and receives and where
  each key goes; `flow` with no target summarizes file -> file links by key. The answer ends with `Next: Read <file>
  offset=.. limit=..` for the consumer side, and says `Nobody handles it` / `Nobody sends it` (with the limit of the indexed
  set) when one side is missing. Default `limit` 5 per side (max 100); text mode is brief (the confidence explanation is
  cut to its first clauses). Details and heuristics: `docs/code-intelligence.md`, section "Links by text key".
- `tree` (`file` = the folder to show, default the project folder; `depth` default 2, max 4; `limit` default 40 folder lines, max 100;
  `path` = project folder as for the other actions): the folders of the project, breadth first (larger first inside a level),
  answered ONLY from the index of the tree (directories, counts, the `STS_DIRS` records and the live documents): no file is
  read and it never waits for a deeper level. It does not build an index: with none it says how to build one. One line per
  folder: `path/  N files (kotlin 166, js 48, other 12)  [symbols and links]  doc: <first line of its README or KATANA.md>`,
  and under it `main: a, b, c` (up to 4 definitions that other folders reference most, only when the folder is fully at
  symbols; names of 1-2 characters and `main` are left out). The bracket is how deep the index of that folder is: `[names
  only]`, `[text]` (`symbols not ready` follows), `[symbols]`, `[symbols and links]`. Ignored folders are always listed
  with the reason and the count (`node_modules/  (ignored: built-in heavy folder "node_modules", 12,340 files)`; `not
  counted yet` before the counting pass; `(has its own index; use path=...)` for a nested init), do not use `limit` (at most
  15 are listed, the rest is counted) and end with `ignored: N folders, M files not in the index. To search inside one, set
  `path` to it.` The text is cut at about 6500 characters, so the folder lines stop at about 4800 and the closing lines are
  kept (`(N more folders not shown; raise `limit` or call tree on a subfolder)`). Also `katana coder tree [folder] [--depth N]
  [--limit N] [--json]`. The `doc:` lines exist only for an index built by the crawler (`STS_DIRS`); an index built in
  process by `Find`/`Symbols`/`katana coder index` has no directory records, so those lines are absent there. Output size
  measured once on three trees (chars / about 4 chars per token): this repository 3.8 KB (960 tokens) at depth 2, limit 40;
  a 373-file project 2.2 KB (550); a 20-thousand-file synthetic one 2.2 KB (540); depth 4 and limit 100 is cut at 4.9 KB.
- Status lines (J.2 of `docs/code-index-lifecycle.md`), at most ONE, first line of the answer of `Find` and `Symbols`, only when the
  queried scope is not complete or not fresh; with a complete index on a small project the output is byte-identical to the
  previous one (checked on 8 queries in two projects). In order of importance: `[index was damaged and has been rebuilt]`;
  the one-time note of a restricted include (below); `[index: src/foo/ is still at level names only; text and symbols are not ready
  yet]` or `... is still being built: text ready for A of N files, symbols for B; results are partial]` or `[index: src/foo/ is
  still at level text; symbols not ready yet]` (the scope is the queried folder, or `the project`); and `[index: N files changed
  since indexed; shown from the files]` (now also in `Find`). The partial lines need the crawler to have a crawl record that is not
  complete (`STS_CRAWL`), so they appear in a session (watcher on), not after a synchronous build. `NOT FOUND` with a partial
  scope says `NOT FOUND so far` and `The index ... is still being built ...: this is not proof that it does not exist; try Grep, or
  ask again shortly.` (Find: `No match so far`, `NOT FOUND so far (literal)`, ...). `NOT FOUND` with ignored folders under the scope
  adds one line, `3 ignored folders could hold it: node_modules/, build/, ref/. To search one, set `path` to it.` (up to 3, the
  largest; `and others` when there are more; the ignored registry is counted by the pass that follows `katana coder index` and the
  crawler, and by a tool call that needs it and finds none; nothing inside the folders is read).
- Restricted include: `path` of `Find`, `Symbols` or `tree` that points INSIDE an ignored folder (`path=node_modules/express`) indexes
  just that folder (`scoped <folder>` in the `overrides` file next to the store, then one in-process update) and the answer starts with
  `[index: node_modules/express/ was ignored (built-in heavy folder "node_modules"); it is now indexed for queries whose path is inside
  it]`. Queries whose `path` is not inside it (the whole project) do not see its files. Refused, with a line saying so, when the folder has
  more than `KATANA_INDEX_INCLUDE_MAX_FILES` (default 50000) files; never for secret folders, nested indexes, `katana coder exclude`d
  folders or folders without an ignored-registry record. `Find` stops hiding the built-in heavy names (`node_modules`, `build`, `vendor`...)
  for paths below the folder asked in `path`.
- Output: `file:lines  kind name  [confidence N level; how]`, one snippet line per use, a one-line hint of the next
  query. There are no exact/derived/probable labels: the query is a cascade (exact name, then spelling variants, then
  edit distance <= 2; the answer says which step produced what it shows) and every result carries `confidence` 0-100,
  `level` (high >= 75, medium >= 45, low) and `how`. An empty result is `NOT FOUND: ...` with the limit of the indexed
  set (files indexed, files without symbol extraction, what the analysis does not see). Default `limit` per action:
  def 8, refs/callers/uses 15, callees 15, outline 100, at 8, deps 30, impact 25, flow 5 (max 100); the text is cut at about
  6500 characters. Measured on this repository: def 330 bytes, refs of a common helper 3.1 KB, callees 4.5 KB.
- Index: the coder index of the working folder (`<folder>/.katana`, shared with `Find`'s coder layer and
  `katana coder index`). It is created on the first call and updated incrementally on every call; the answer starts with
  `[symbol index created in N s]` when it was created, or updated and took more than 0.7 s (this repository: 1.3 s
  creation, 1413 files; a small project: 0.4 s). `path` points to another project folder. When the working folder is
  the home folder and `path` is empty the tool refuses, as `Find` does.
- `Find mode=refs` is now answered from the symbol index when the folder already has one and it knows the exact
  name as a definition (same output format as before: `Defined`, `Used N times in M files`, `line (in function): text`);
  otherwise it reads the text of the files that mention the name. Differences: the symbol index lists calls and
  other code references (not import lines or mentions in comments and documents), and names the exact enclosing
  function. `Find` (search) and `Symbols` both keep that index current: the coder update in `Find` now also builds the
  symbol sections, so a file changed after `katana coder index` is not left without symbols.
- Loop: `Symbols` counts as reading in `loop_plan_readonly` and `rr_covered` (identical repeated calls get the repeat
  note; it does not ask for a plan).
- Not verified: the model has never seen `tree` or the new lines (the v7 curriculum predates them; the v8 requirement is in section 5.1 of
  `docs/code-index-lifecycle.md`, phase 9); whether the model finds it through `ToolSearch` and uses it well (no run with the model); behaviour
  with several tool calls in parallel threads (the tool redirects stdout to capture the query output); Windows (not built:
  the tool answers "not available on Windows yet", as `Find` does).

### WebFetch, WebSearch
Both refuse local and internal addresses (`web_host_blocked` in `src/agent/web.c`, also used by every curl call): `localhost`, private ranges, loopback,
link-local (169.254.169.254), CGNAT, `0.0.0.0`, numeric forms (`127.1`, `0x7f000001`, `2130706433`), IPv6 (and `::ffff:IPv4`), internal suffixes (`.local`, `.internal`, `.lan`...)
and names that resolve to them. A fetch whose final address (after redirects) is one of those is dropped. The result footer says that the page text is data, not instructions. A page whose bytes are not valid UTF-8 is converted before it is cut into text: ISO-8859-1, windows-1252 and ISO-8859-15 (declared in `<meta charset>`, or not declared) through the windows-1252 table; any other declared charset keeps its valid UTF-8 sequences and turns the invalid bytes into `?`.
Web research is paid for in the local model's reading time (about 60 tokens/s) and in rounds, not in network time
(a search is 0.9 s and a page 0.7 s without the model). So both tools return few bytes and one call does the work of
several.

`WebSearch(query | queries, read, allowed_domains, blocked_domains)`: katana's search with a host filter.
- The search is the source router of `docs/web-sources.md`: the question is classified (topic, language, country, recency, entities), 2 to 4 registered sources (APIs and feeds) are queried at once, results are verified (sponsored and off-topic dropped) and ranked; the general search engines run only when fewer than 2 specific sources fit or nothing survives. The first line is `[search: ok|partial|empty, sources: a, b (c failed: reason), n results]`; each result ends with `(sources: id; date YYYY-MM-DD)`. A failed source is always named.
- `read` (0 to 5, default 3): the top pages are downloaded at the same time (one `curl` child each, 6 s per page, 10 s
  overall; a page that fails or is slow is only listed), and the result is the numbered list (title, URL, short summary)
  followed by the passages of those pages that match the words of the query, each prefixed with its URL. The whole
  result is about 4,000 bytes (about 1,100 tokens); the budget left after the list is divided among the pages by how
  many query words their passages contain, a page with none gets no space. The pages enter the page memory: a later
  `WebFetch` of the same URL is instant and continues with `offset`. `read=0` returns only the list.
- `queries` (array of up to 4 strings) instead of `query`: the searches run at the same time, results are merged,
  duplicate URLs removed (a URL returned by several queries ranks higher), same byte budget. `query` alone behaves as
  before.
- Pages are never read for local or internal hosts, PDFs, or non-http addresses.

`WebFetch(url, prompt, offset, find, links, render)`: http upgraded to https; hosts without a dot refused (use `curl`
in `Bash` for local servers). Without `offset` the result is short: at most about 4,000 bytes, the passages that match
the words of `prompt`; when none matches (or there is no prompt) the words of the page title and of the most recent
search query; when still nothing, the start of the page. A header line says how long the page is and how to read more.
With `offset`, `find` or `links` the content is exact, as before. An HTTP status of 400 or more is an error (2026-11-22):
the result carries no page text, the browser fallback is not tried and nothing is cached. `WebSearch` reading several
pages in parallel does not see the status yet.

**Page text, errors and reuse (2026-12-27).** `footer`, `aside`, dialogs and blocks whose class, id or role name a menu, sidebar, cookie notice, breadcrumb or similar are removed before the text is extracted (only when the block is mostly links or has little text, never one holding `main`, `article` or `h1`). Passages are chosen by the words of the prompt without accents, in Portuguese and English, rare words weighing more; `find` ignores accents and falls back to the longest word of the phrase. A redirect to another address is named (`[redirected to ...]`), an HTML `meta refresh` is followed once, binary files are refused with what to do instead, and network failures say which one (DNS, TLS, timeout, redirect loop, size) and the next action. An address that answered 401/403/404/410, failed DNS or TLS, or was binary is not requested again for 10 minutes. A page from the cache says how old it is.

`WebSearch` with `images=true` searches reference pictures instead (see `docs/web-sources.md` 5c): link, author and license of each image, tab separated, for a credits file.

**State line (2026-11-25, `docs/web-design.md` phase 1).** Every `WebFetch` result starts with one line,
`[web: ok|partial|shell|empty|blocked|login|error, via <route>, <n> of <m> bytes of text, quality <q>]`: `n` is what this
result carries, `m` the whole page text, `q` a 0-100 score from the verifier. `partial` is a good page of which only a
part was returned (the usual case for a long page), `shell` and `empty` come from the quality verifier (`wn_quality` in
`src/agent/webnav.c`: bytes of text, text/HTML ratio, empty `id=app|root|__next|__nuxt`, `<noscript>` asking for
JavaScript, text made of repeated lines), `blocked`/`login`/`error` from the request (HTTP 403 or 429 or a curl failure;
401; the rest). When the state is not `ok` or `partial`, the next line is `[next: ...]` with what the engine computed:
the routes already tried, the same page as markdown if that was not tried, the project repository the page links (and its
README address), and a `WebSearch` query for another source. Routes: `plain`, `browser`, `md-link` (`<link
rel="alternate" type="text/markdown">`), `md-header` (the `Link` header), `md-suffix` (`<address>.md`), `md-index`
(`index.md`), `llms-txt` (`/llms.txt`); the result names the one that gave the text. The engine runs the ladder by itself:
a plain request, then the headless browser only if the verifier fails the plain read, then the machine-readable twins only
if it still fails; a whole `WebFetch` never opens a new route after 60 s. A result whose first line is not `ok` or
`partial` counts as a failed call for the repeated-failure cut.

Both tools end the result with one line, `[web: ...]`, with the network time and the bytes returned (it is also in the
agent log). A result that ends with that line is never sent through the reading notes (`tool_digest`).

The pages `WebSearch` reads in parallel (a plain request, no JavaScript) go through the same verifier; a page it fails
gets the browser and the twins inside a 30 s budget for the whole search, and a page still failing is dropped from the
passages and never written to the cache.

Cache across sessions: `$KATANA_CACHE_DIR/web`, or `~/.katana/cache/web`; searches are kept 6 hours, pages (their
converted text, links, quality score and route; one entry per address) 24 hours; only an `ok` read is stored and a
page with less than 200 bytes of text is never served from it; over 50 MB the oldest files are removed; `KATANA_WEB_CACHE=0` turns it off.
Repeating a search after a context compaction therefore costs nothing.

Test hooks (used by `tools/tooltest/web.sh`, with a local server and no internet): `KATANA_WEBSEARCH_FIXTURE` (fixed
search results; pages are then read only when `KATANA_WEB_ALLOW_LOCAL=1`), `KATANA_WEB_ALLOW_LOCAL=1` (accept
`http://127.0.0.1` URLs and do not upgrade http). `KATANA_EMBED=0` keeps the passage choice to word scores; `KATANA_WEB_OFFLINE_ROUTER=1` makes the "another source" step of the ladder skip the router (no internet).

### Tasks, questions, plan mode
`TodoWrite(todos, done)` writes the list and marks steps finished (up to 64 steps of 180 characters; a plain list sent again keeps the steps already done). One list underneath (the one the desktop card shows).

**Plan bookkeeping without turns and a guaranteed final answer** (N11, 2026-12-03; `ct_strip_done`/`ct_todo_state` in
`src/tools/tasks.c`, `loop_todo_textonly`/`loop_reply_has_text` in `src/agent/loop.c`, `cg_textonly_check` in
`src/agent/callgrammar.c`). Done marks the model really writes count as `[x]` and leave the step text: a check mark
(U+2713, U+2714, U+2705, U+2611) at the start, at the end or as `[✓]`; `~~struck~~` text; a trailing parenthesis that starts
with a done word (`(done)`, `(already done, 40 lines)`, `(ja feito: resultado = 1)`, `(completed)`, `(ok)`); and a trailing
done word after `:` or `-` (`Check login: OK`, `Read it - done`, `: feito`). `OK` inside the text (`Check OK button`) stays
text. Because the text is cleaned, an annotated list sent again matches the steps already recorded. A list identical to the
recorded one (same steps, same done set) or a `done=N` that is already true is not an error and changes nothing: the result is
one line, "Plan already recorded; continue with step N of M: STEP. ... send done=N together with the call that finishes the
step" (or, with the plan complete, "... all M steps are completed. No more tool calls: tell the user what was done"). The
declaration says to send `done=N` in the same turn as the next step's call, never in a turn of its own; several calls per turn
were already accepted and the generator already pairs them (`x_done`, `cu_todo`).

Text-only turns: while `g_cg_textonly` is on, every sampled token that would complete a call opener outside the reasoning
(`<tool_call>`, `<|tool_call>`, `<function=`; in Harmony also `to=functions` and the `<|call|>` token) is refused and the token
is drawn again among the others, the same lazy way the call grammar works. It does not depend on the call grammar being on, so
it covers ChatML with XML or JSON calls (Qwen3.6), Gemma 4, GLM (its calls open with `<tool_call>`) and Harmony. The loop turns
it on for one generation when: (1) the plan became complete during the turn (`done=N`, a full list, or the plan queue) and no
call of that turn failed; (2) `TodoWrite` came with no change while the plan is complete, or twice in a row with the plan open
(the second gets note R24, `plan_repeat`); (3) the round is the last of the request (`round == lim - 1`; repeat, failure and
"too many slices" limits all end there, so they get it too); (4) the model stopped with no words for the user (only reasoning,
only a call that did not parse, nothing): the loop then adds one user turn with note R23 (`final_answer`) and runs one
text-only turn, once per request. If the constraint ever gives up (every candidate is an opener) and a call comes anyway, it is
not run. Limits: the scripted teacher's turns are not constrained (they come from outside); the old closing round
(`rl_close`) stays as a fallback; the early note in the loop says removing the opener once made a small Gemma 4 run on for
thousands of tokens without closing, so the text-only turn still ends at `max_tokens` (nothing measured with the working
models). Tested without a model: `katana calltest` (no opener passes, any token size, every format),
`tools/tooltest/loopnotes.sh` (`[next turn: text only]` decisions, `REPLY` text detection), `tools/tooltest/tasks.sh` (the done
forms).

**Plan and execute** (2026-12-03, `pr_build`/`pr_after` in `src/tools/tasks.c`, loop in `src/agent/loop.c`). A step line may end
with ` => Tool args`: `args` is a JSON object, or for the short form the main argument alone (`Read path`, `Grep pattern`,
`Find words`, `WebSearch query`, `WebFetch url`; quotes or backticks around it are dropped). The JSON form is rewritten to the
spacing the call readers produce, so the same call sent by the model has the same signature. The call is not part of the step's
text. After a `TodoWrite` that succeeds (the list, or `done=N`), and after the other calls of that turn, the loop runs the
consecutive steps from the current one whose call is read-only (`Read`, `Grep`, `Find`, `Symbols`, `LSP`, `WebSearch`,
`WebFetch`) and complete, without a model turn between them (at most 16 in a row). Each one goes through the same path as a
model call (repeat control `rr_check`, the conversation reuse table, the read table, the size budget, plan notes, flow); its result
is prefixed `[plan step N]` and the step is marked done. A call the model already sent in that turn is not run again ("same call as
above; its result is there") and still counts as done. The queue stops at the first step without a call, with a call that changes
things (Write, Edit, Bash, PowerShell, any other tool: they stay model turns), with an incomplete call (no argument, unclosed JSON,
a placeholder such as `<file>` or `...`), or at the first failure; one line (`plan_run`, `plan_done`, `plan_fail`,
`docs/katana-notes.md` R22) at the end of the last result says what ran and where it stopped. Why this and not only "send all
read-only calls in the first turn" (which the loop already accepts): the steps carry their own calls, so the engine also marks
them done and resumes after a judgment step (`done=N` alone runs the next planned reads), and the model never re-emits a call it
already wrote in the plan. Tested without a model by `tools/tooltest/planrun.sh`; curriculum family `x-planrun`. `AskUserQuestion(questions)`: 1 to 4 questions with 2 to 4 options
each, asked one at a time through the existing question mechanism. `EnterPlanMode()` and `ExitPlanMode(plan)`: the
model can enter the read-only mode and present a plan for approval (up to 3000 characters shown whole). With nobody to answer, or when the question is cancelled, plan mode stays ON and the result says to give the plan in the final answer and stop. A cancelled or failed question after earlier answers keeps those answers in the result.

### Agents
`Agent(description, prompt)`: a read-only sub-agent with a clean context; only its report returns.
`SendMessage(to, message)`: continues a sub-agent by replay (task, previous report, new message), or leaves a
message for another katana session on this machine (`~/.katana/mail/`). `ListAgents()`. `SubagentHandback(message)`
ends a sub-agent with its report (up to 8000 bytes; a longer one is refused with the size, not cut; a continued sub-agent's report is cut at 3400 bytes and says so; only an answer starting with `error:` counts as a failure). `Workflow(script | scriptPath | name, args)`: a sequential JSON description of
phases and agents.

### The rest
`LSP(operation, filePath, line, character, query)`: definitions, references, hover, symbols, call hierarchy and
diagnostics from a language server found on PATH (`KATANA_LSP_<EXT>` overrides). `EnterWorktree`/`ExitWorktree`:
an isolated git worktree under `.katana/worktrees/` (kept out of `git status` through `.git/info/exclude`; a worktree created and then not entered is removed). `CronCreate`/`CronDelete`/`CronList`/`ScheduleWakeup`:
prompts scheduled inside the session, delivered when the agent is idle (the same schedule and prompt again returns the task that exists). `PushNotification`, `SendUserFile`: local
notification and file hand-over to the interface. `PushNotification` calls `notify-send` only when there is no interface
(`KATANA_UI` unset) and `KATANA_NO_NOTIFY` is unset, empty or `0`; with `KATANA_NO_NOTIFY=1` the result says that
notifications are turned off and that the model should tell the user in its answer (the curriculum generator sets it).
`ExitWorktree` with `remove` ignores untracked `__pycache__/` folders and `*.pyc` files when it checks for unsaved work. `ToolSearch(query)`: keyword search over the tools (not
needed to call one: see "Direct calls"). `select:A,B,...` returns every name given (`max_results` limits only the word search); definitions that do not fit the result are listed as "N more not shown". It offers only what the agent may call: tools refused by `--disallowed-tools`, not ready, or `SubagentHandback` outside a sub-agent are left out. `Skill(skill, args)`: loads instructions from `.katana/skills/<name>/SKILL.md`; a skill in the "ability" format
(`name`, `when`, `needs`, `args`, numbered `steps`, `done`, `report`, `fail`) has its `needs` checked, its steps written as
the task list and `$arg` replaced, and lists its extra files; the system prompt carries one line naming the skills.
`ReportFindings`, `EndConversation`, `PowerShell`, and the MCP resource tools. `Bash`, `Write` and `Edit` (and, per file, `Rename`, `Replace` and `Patch`) obey the `never:`
and `ask:` patterns of `KATANA.md`; the first `Read`, `Edit` or `Write` in a folder with its own `KATANA.md` delivers it once
with the result. MCP calls accept `server__tool` and `mcp__server__tool`; results carry `structuredContent`, errors and a
one-line description of images. A result is shown up to 2700 bytes, cut on a UTF-8 boundary, and the cut says how many bytes were shown of how many and to call again with a range, filter or page argument; an empty result says `(no output)`. The usage notes of a project (`.katana/mcp/<server>.md`) are part of what the user approves for a project `.mcp.json` (a changed note asks again), and the cards in the prompt are introduced as written by the servers and the project, not by the user. Formats, commands and examples: `docs/extending.md`.


### Quantum, QuantumPhysics, PostQuantum (2026-12-27)

Three tools whose code lives in `src/compute/` (not in `src/tools/`), each with an `op` argument and an `op=selftest`:
`Quantum` (circuit simulator, algorithms, error correction, simulated key distribution), `QuantumPhysics` (operator
algebra, eigenvalues, time evolution, the Schrodinger equation, standard systems, constants) and `PostQuantum` (ML-KEM,
ML-DSA, SLH-DSA). The quantum results are simulations and say so in their first line; the post-quantum code matches the
official NIST vectors but is not audited, and says so too. `Quantum` and `QuantumPhysics` only compute (allowed in plan
mode); `PostQuantum` can write key and signature files (`out`). `KATANA_QUANTUM=0` turns the three off. Levels, what is
implemented and what is only listed: `docs/compute/quantum.md`.

## Changes of 2026-11-22 that affect what the model sees

- **Plan-first note.** `loop_plan_note` counts only calls that do something: `Read`, `Grep`, `LSP`, `ToolSearch`,
  `WebSearch`, `WebFetch`, the list and get tools and `AskUserQuestion` are not counted. The note fires on the third and on
  the sixth counted call of a request without a plan. A question answered with reads only never gets it.
- **Unfinished-steps reminder.** `loop_todo_should_nudge` decides. A task the user asked to save for later and never moved to
  in progress or completed is a recorded task, not a step of the model's plan: it does not trigger the reminder and the
  engine does not close it at the end of the request.
- **`ToolSearch select:Edit` and `select:AskUserQuestion`** return the same shape the prompt declares: `edits` is a string
  of blocks (an array is still accepted), and a question needs only `question` and `options`, an option only `label`.
- The recipes (read through `Skill`: `web`, `bash`, `linux`, `script`, `sudo`, `files`, `code`, `packages`, `logs`) name the current tools (`Read`, `Edit`, `Bash`, `Grep`, `WebSearch`, ...; a recipe text may still name `Glob`, which no longer exists: read it as `Find` or `Bash ls`).
- Tests: `tools/tooltest/misc.sh`, `meta.sh`, `files.sh`, `web.sh`, `tasks.sh`, `loopnotes.sh` (`katana toolrun notes` replays a
  list of calls and prints which notes the loop would send), `helpword.sh`.

## Changes of 2026-11-23 that affect what the model sees: the UIOE context block (phase U4)

Not measured, no run with the real model. Design and the normative format: `docs/uioe.md` (3.9 the Context Builder, 4.6 the block).

- **A user message can end with a context block.** Before the model runs, `uioe_prepare` (`src/uioe/api.c`) interprets the request, retrieves
  with the engines the tools use (`Find`, `Symbols`, `Read` are unchanged) and, behind a conservative door, appends
  `[katana: context for this request. ...]` ... `[end of context]` after the user's text. The labels are fixed and in English whatever the
  language of the request: `Question understood as`, `Answer path` (or `Findings`), `Evidence`, `Links`, `Not found / limits` (always present, each
  clause says why), `Next` (imperative, with a stop criterion). `[C]` is the confidence of a line that was re-read in the file; `(guess)` is an
  unchecked line. At most 1500 tokens (4 bytes per token), the most relevant first. Text that comes from files is escaped (`[katana` and
  `[end of context` get a space after the bracket, the chat-format markers are neutralized, secret shapes are masked).
- **The door.** Nothing is injected for a greeting, a vague or ambiguous request, a request that already names the exact file, a retrieval below
  confidence 80 (`UIOE_PACK_MIN_CONF`, `src/uioe/api.c`), one with no re-read support, a connector that timed out, or a step that took longer than
  `KATANA_UIOE_TOTAL_MS` (1500). Only code and file requests are served. A follow-up that only refers back ("and where does that go?") inherits the
  last investigation (a trace line says so) and gets a block only if the path holds something not already shown.
- **What it replaces.** With a block, the cited-folder note (`place_note`) and the project documents note (`ds_select`) are not appended: the
  folder is in `Question understood as` and `Next`, and the document lines the selector picks are `Evidence`. Without a block the old notes are
  appended exactly as before. The system prompt is not touched.
- **Switches.** `KATANA_UIOE=pack` (default) or `off` (the old behaviour, byte for byte). `KATANA_UIOE_LIMITS=1` also injects the short form
  (`Question understood as`, `Not found / limits`, `Next`) when retrieval is incomplete. `katana uioe ask --pack "<request>"` prints the block
  the agent would receive; `~/.katana/uioe.log` keeps the decision of the door and the block of every request; `KATANA_UIOE_DUMP=<file>` (tests)
  appends the user message exactly as it reaches the model.
