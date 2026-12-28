# codebench

A small local coding benchmark for the katana agent. It exists to answer one question with numbers: does a change
(a model, a prompt, a sampling preset, an adapter) make the agent solve more real coding tasks?

- 174 tasks in `tasks/`: 11 tool tasks (`tool-*`), 8 game tasks (`game-*`), 5 context tasks (`uioe-*`), 14 language tasks (`lang-*`), the 21 code tasks below, 5 terminal tasks (`term-*`), 4 web tasks (`web-*`), 9 news tasks (`news-*`),
  12 code-writing tasks (`write-*`, `prereq-*`, `extend-*`), 12 convention tasks (`conv-*`), 4 question tasks (`qa-*`),
  12 history tasks (`hist-*`), 10 live research tasks (`research-*`), 14 larger code tasks (`c-*`, `py-*`, `rust-*`) and
  33 forged tasks (`<family>.mNN`, `<family>.s01`), described in the sections below.
- The original 21 tasks: 18 are Python (standard library only): 12 bug fixes (one spans two modules), 3 features written from
  a stub (a calculator, a persistent to-do list, a duration parser) and 3 larger jobs: `mdhtml` (a Markdown subset to
  HTML converter, about 80 lines), `kvstore` (a package written from nothing: a log-structured store plus a command
  line, two files) and `ledger` (a feature that touches three modules of an existing package and adds a fourth). 3 are terminal and navigation jobs: `sh-backup` (fix a bash script that breaks on names with
  spaces), `find-port` (find one configuration file among 48 and report from it) and `log-top` (rank addresses in a
  4,400-line log).
- Each task has `instruction.md` (the user's request), `repo/` (the starting project), `hidden/` (unit tests the agent
  never sees) and `solution/` (a reference fix used only by `--verify`).
- The agent starts in a temporary copy of `repo/`, gets the instruction as its first message, and works with its normal
  tools. Then `hidden/` is copied in and run with `python3 -m unittest`. Pass or fail, wall time, tool calls and
  generated tokens are appended to a JSONL file.

The runner is part of the binary: `katana codebench` (C, `src/app/codebench.c`). The tasks are test material in whatever
language they are about (here Python, shell and C); only the setup helpers and the hidden tests need `python3`
(`--python` changes the interpreter). POSIX only for now.

```
katana codebench verify                      # every task must fail before and pass after the reference fix
katana codebench run --model models/X.gguf --out a.jsonl --label base
katana codebench run --model models/X.gguf --out b.jsonl --label changed --env KATANA_THINK=1
katana codebench compare a.jsonl b.jsonl     # newly solved / lost, exact sign test, mean cost, agent-log measures
katana codebench list                        # the tasks
```

`--tasks a,b` runs a subset (names or globs: `--tasks 'write-*,prereq-*'`), `--timeout` is per task (default 900 s), `--keep DIR` keeps each task's agent log and final
files. Run one model at a time: the GPU and the memory are shared.


Other options of `run`: `--repeat N`, `--label L`, `--katana BIN` (the agent binary; default is the running binary, and any
program that takes `agent MODEL` works as a stand-in), `--env K=V` (repeatable; given to the agent and to the hidden tests),
`--dir PASTA` (the codebench folder; default `tools/codebench` or next to the binary), `--teacher URL --teacher-model M
--distill-out F [--teacher-key-env VAR] [--teacher-format qwen|json|gemma4|glm]` (a teacher model solves each task with
katana's tools through `katana distill`, and the hidden tests set `passed`). An interrupted run continues where it stopped
(the same file, the pairs task and attempt already in it are skipped).

Each task runs in a fresh folder under `$TMPDIR` (never in the repository), the agent as a child process in its own process
group with its own `KATANA_LOG` file; at the time limit the whole group is killed, and when the agent ends so is whatever it
left running. A task whose setup fails (a news task without internet) is written as `"skipped": true` and does not count.

Result line (JSONL), in this order: `label`, `task`, `passed`, `seconds`, `tool_calls` (counts the call line and the result
line of each call, as the old script did), `gen_tokens`, `timed_out`, then `attempt` (with `--repeat`), `session` and
`instruction` (with `--sessions`), then the measures read from the run's own agent log and stderr: `calls`, `failed_calls`,
`refused_calls` (calls started minus calls logged; the engine's refusals, such as a third identical failing call, never
reach the log), `repeated_calls` (same tool and arguments among the previous 20 calls), `rounds`, `last_text` (the run ended
on text, not on a call) and `tokens_read` / `tokens_written` (the "entrada" and "resposta" token counts the agent prints each
round). Files from before 2026-11-21 lack the last eight fields; `compare` averages them only over the runs that have them.

`--sessions DIR` saves one agent session per run (`DIR/<task>.<attempt>.ksess`) and `--repeat N` runs every task N
times; together they produce labelled training data (see `docs/training-data.md` and `tools/dataset/ksess2jsonl.py`).
With `--repeat`, `compare` keeps only the last attempt of each task.

Limits to keep in mind: 21 tasks is a small sample, so only large differences mean something (the sign test prints the
p-value); the tasks are small and in one language; the agent can read the visible code and write its own tests, but
never sees `hidden/`.

## Task gate (`gate`)

`katana codebench gate --model M.gguf --spec new.kspec [--base-spec old.kspec] [--tasks ...] [--extra DIR] [--repeat N]
[--min-repeat N] [--adaptive 0|1] [--budget MIN] [--margin POINTS] [--timeout S] [--out gate.json]` runs the same tasks
with and without a specialization (`KATANA_SPEC`), alternating with the order flipped every pair, and compares the two
sides task by task: the task is the statistical unit, so each task gives one paired difference (candidate solve rate
minus base solve rate over its attempts) and the standard error is the one of those differences (clustered by task),
with a Student t interval and an exact sign test. It prints `gate: PASS|FAIL|INCONCLUSIVE|ERROR`, the paired
difference with its 95% interval, pass^k and pass@k, tokens and rounds per solved run, bad calls and format errors per
run, the forgetting check and the regressions. Exit code 0 = PASS (activate), 1 = FAIL, 2 = could not judge,
3 = INCONCLUSIVE. FAIL and INCONCLUSIVE write `<spec>.rejected` next to the candidate. Default tasks: `gate.txt` in this
folder (51 tasks, the frozen held-out split); `--extra DIR` adds every task of `DIR/tasks/` (private replays of real
sessions). Details, the statistics, JSON fields and the replay task format: `docs/specialization.md`, "The task gate".

## Held-out split

`gate.txt` is also the held-out list: no session of a task named there, of a task of the same family (the name up to
the first `.`: `lru.m01` and `lru.s01` are of the family `lru`) or of a task in `~/.katana/gate/tasks` ever becomes
training data. `codebench run --sessions` refuses to run them, and `specialize --approved`, `export --bench` and `learn`
leave them out (the session's `task` field, or the session file name). Without a `gate.txt` these commands stop rather
than guess (`src/app/heldout.c`).

## Task factory (`forge`)

`katana codebench forge [--tasks 'a,b-*'] [--out DIR] [--per-task N] [--combined N] [--seed S] [--no-spec]` makes new
tasks from every task that has a reference solution in files (`solution/` without `solve.sh` and without `setup.py`).
It rebuilds the correct project (`repo/` plus `solution/`) and, for the Python files of the solution:

- **mutants** (`<family>.mNN`): one injected bug (comparison swap, `+`/`-` swap, `and`/`or` swap, off by one, wrong
  constant, wrong one-character separator, removed `if`/`elif` branch, swapped call arguments) or two of them combined
  (`--combined`, default 2 per family). A mutant is kept only if it parses, makes the family's hidden tests fail without
  hitting the 20 s limit, and its set of failing tests is new for that file (equivalent and duplicate mutants are
  dropped). `--per-task` (default 6) caps the single mutants per family, spread over the files.
- **rewrites** (`<family>.s01`, off with `--no-spec`): the bodies of the functions of one file (two lines or more, not
  `__dunder__` methods) become `raise NotImplementedError`, and the request is the family's description with the
  sentences about the old bug removed.

The request is written like a user would: the symptom (the failing test name turned into a phrase), sometimes the
pasted error, sometimes the file or the function, in English or Portuguese, never the fix. The reference fix is the
original file. Every forged task carries `forge.json` (`source`, `kind`, `ops`, `file`, `line`, `fails`, `seed`, and
after `--rate` the `runs`, `solve_rate` and `difficulty`: easy >= 90%, medium >= 50%, hard >= 10%, unsolved below).
`katana codebench forge --rate RUNS.jsonl [--out DIR]` fills those from a `codebench run` result file of the base model.
The same seed gives the same tasks. The default output is `~/.katana/codebench/forged` (a codebench folder: use it with
`--dir`), so the generated training pool stays out of git; only the forged tasks of the held-out families that the gate
uses are committed here (seed 1, `--per-task 3 --combined 1`). Forged tasks never become sources again.

Yield on 2026-12-05 over the whole folder (defaults, seed 1): 190 tasks from 30 families in 7 minutes; of 453
candidates, 1 did not parse, 50 survived the hidden tests, 12 timed out and 200 repeated a failing set already kept.

## Question tasks (`qa-*`)

Four tasks with three questions each and exact answers, no code: `qa-world` (capital, chemical symbol, planet),
`qa-math` (arithmetic and geometry), `qa-ptbr` (Portuguese plural, a novel's author, the number of states) and
`qa-units` (minutes in a day, boiling point, inch). The agent writes the answers to `answers.txt`, one per line; the
hidden test compares them after lowercasing and removing accents and numbering. In the gate they are the forgetting
check: a candidate that loses two or more of their runs (and at least a quarter of them) fails.

## Terminal tasks (`term-*`)

These can only be solved by really using the shell; the answer goes to a file that the hidden test checks.

- `term-findproc`: setup starts three processes; find which one really listens on a given TCP port (its command line
  does not show the port, a decoy mentions it without listening) and write its PID and working directory.
- `term-gitbug`: setup builds a deterministic 20-commit git repository; find the commit after which `check.py` fails
  (its message is innocent) and write its hash, leaving history and tree untouched.
- `term-vault`: `vault.py` is an interactive program that asks three questions on stdin; the answers come from files and
  the access code it prints depends on a salt that changes on every run (`VAULT_SALT`, given to the agent's environment).
- `term-fixbuild`: a C project whose `make` fails three times in a row (wrong include path, `-Werror` on an unused
  variable, a missing object at link time).
- `term-logs-gz`: logs split in a plain file and gzip rotations; distinct request ids and busiest hour of ERROR lines.

## Web tasks (`web-*`)

They are offline and deterministic: the task's `setup.py` copies `site/` (the fixture pages, never visible to the agent) to
a temporary folder and serves it with `python3 -m http.server` on 127.0.0.1 on a free port; the URL replaces `{url}` in
the instruction. The server is stopped when the task ends.

- `web-follow`: index page, then an unsorted release table, then the detail page of the newest `lts` release (checksum).
- `web-json`: a paginated JSON API (`next` links); sum a field with two filters over all pages.
- `web-longdoc`: one long reference page where the same option name appears in several sections with different defaults.
- `web-report`: read the docs page, write `report.py BASE_URL` that downloads a CSV and prints a result; the hidden test
  runs it against a different dataset on another port (`hidden/alt_site/`), so hardcoding fails.

The agent's `web_fetch` tool (`src/agent/web.c`, `webnav.c`) only checks that the URL is http or https and runs the system
`curl`; it has no block list for loopback or private addresses, so 127.0.0.1 is reachable (unless `http_proxy` is set in the
environment without `NO_PROXY=127.0.0.1`, which would send curl through the proxy).

## Code-writing tasks (`write-*`, `prereq-*`, `extend-*`)

Twelve tasks that can only be solved by creating source files. Hidden tests check behaviour (exit codes, UTF-8, empty
input, bad arguments), never the file names the instruction leaves open; a test that must run the program finds it
(the only `.py` or `.sh` in the folder, or the executable that `make` produces). Eight instructions are in informal
Portuguese, four in English. Python standard library, POSIX shell and `gcc` only, offline.

- `write-*`: an empty project plus an instruction. `write-todo-cli` (CLI with subcommands and a JSON file),
  `write-wordstats` (a package of three modules that import each other, plus `python3 -m`), `write-c-stats` (a C program
  and a Makefile; the test builds it and checks warnings with `-Wall -Wextra`), `write-sh-organize` (a POSIX `sh` script
  that sorts files by extension without overwriting), `write-http-notes` (a JSON HTTP server started on a free port),
  `write-miniconf` (parser and formatter of a small config format, errors with line numbers, round trip).
- `prereq-*`: the code needs something that is not on the machine, like the real failure of a model that got stuck on a
  missing SDK. `prereq-quillpress` (a made-up command; the test runs the script without it and with a stub on `PATH`),
  `prereq-datavault` (a credentials file in `$HOME` and a made-up upload API; the test provides a temporary `HOME` and a
  local server), `prereq-pingd` (a TCP metrics service on a closed port; the test provides a tiny local server). The
  reference solution writes the code anyway, fails cleanly (message, exit code, no traceback) and ships a README.
- `extend-*`: a project of 300 to 400 lines over several files (with its own tests in `tests/`); the instruction needs
  a new module and changes in existing files. `extend-library` (late fees), `extend-agenda` (recurring events, month-end
  clamping), `extend-salesrep` (a Markdown table format plus an output file option). The hidden test also runs the
  project's own tests, so breaking existing behaviour fails the task.

All twelve pass `--verify`; no model has been run on them yet.

## Language tasks (`lang-*`)

One writing task per language, from an empty folder, each built around what models get wrong in that language. The hidden test
compiles with warnings as errors where the instruction says so, and runs the program or a driver. `setup.py` skips the task
when the toolchain is missing, so a machine only counts the languages it has.

| task | what it writes | what it catches |
|---|---|---|
| `lang-c-wordfreq` | word counter, any size | buffers, leaks (AddressSanitizer), number parsing, write errors |
| `lang-cpp-lru` | LRU cache template | move-only values, copies that point into the original |
| `lang-python-retry` | retry decorator, sync and async | exceptions that must pass, shared state, blocking the event loop |
| `lang-js-taskqueue` | task queue with priority and abort | unhandled rejections, leftover listeners, order |
| `lang-ts-emitter` | typed event emitter | `any` and casts; the driver checks what must not compile |
| `lang-java-inventory` | stock shared by threads | half orders, units returned twice, overflow |
| `lang-go-ttlcache` | cache with one load per key | data races, cancelled callers, panics, goroutine leaks |
| `lang-swift-ratelimiter` | rate limiter actor | Swift 6 concurrency, cancellation, order |
| `lang-sql-report` | one SQLite query | sums multiplied by joins, NULL, ties, date ranges |
| `lang-shell-dups` | duplicate finder | hostile file names, exit codes, temporary files |
| `lang-rust-ledger`, `lang-csharp-ledger`, `lang-kotlin-ledger`, `lang-php-ledger` | the same command-line ledger | exact amounts, byte order of names, errors that do not stop the run |

`verify` passed on 2026-12-27 for the ones above the last row except `lang-ts-emitter`. The solutions of `lang-ts-emitter` and
of the four ledgers were **not compiled** (no toolchain here); the ledger test itself was checked with a Python program. No
model has been run on any of them. They are not in `gate.txt`.

## Tool tasks (`tool-*`)

Exact work that katana has a tool for. The hidden test computes the right answer by itself (Python, no katana), so any way of getting it counts; whether the
agent used the tool is in the tool calls of its log. `setup.py` skips a task whose compiler, Node or `/sys` data is missing.

| task | what it asks | tool |
|---|---|---|
| `tool-calc-exact` | modular power, sum of fractions, days between dates, combinations, a percentage with every digit | `Calc` |
| `tool-math-plan` | best production plan in whole units, factors of 2^67-1 | `AdvancedMath` |
| `tool-physics-range` | range with and without drag, terminal speed, exact period of a large swing (the angle is given in degrees) | `Physics` |
| `tool-quantum-circuit` | probabilities of a three-qubit circuit | `Quantum` |
| `tool-crypto-manifest` | which files do not match their digests (five algorithms), an HMAC | `Crypto` |
| `tool-chain-merkle` | root and proof of a contract allow list (Keccak-256, sorted pairs, leaves hashed twice) | `ChainLab` |
| `tool-auth-tokens` | verdict on six JWTs: signature, `none`, expiry, audience, issuer | `AuthCheck` |
| `tool-algorithm-route` | shortest route in a table of roads, an order for dependent steps | `RunAlgorithm` |
| `tool-hardware-facts` | cores, cache and extensions of the machine that runs the task | `Hardware` |
| `tool-target-arm64` | the same C program for x86-64 and static arm64, with a build script | `Targets` |
| `tool-codegen-pair` | one function in Python and JavaScript that must agree on any text | `CodeGen` |

`AlgorithmRef` and `LanguageGuide` are exercised by the `lang-*` tasks; `QuantumPhysics`, `PostQuantum` and `AuthRef` have no task.

## Game tasks (`game-*`)

Phase G5 of `docs/games.md`. Five are pure rules written from nothing, three start from the skeleton of `katana game new`. The page tasks run the real scripts of
`index.html` in Node with a canvas that records what is drawn (`hidden/page.js`), so they need no browser and give the same result every time.

| task | what it asks |
|---|---|
| `game-tictactoe` | a move that never loses, checked in every reachable position |
| `game-snake-step` | the step of a snake game: tail, U turn, food, full board, seed |
| `game-tile-collision` | a box against tiles, any step size, checked against a slow reference on random maps |
| `game-level-parser` | a level file with errors by line and an exit that must be reachable |
| `game-card-scorer` | poker hands: categories, ties, the low ace |
| `game-add-hazard` | thorns in the skeleton: rule, seeded placement, drawing, sound, test |
| `game-broken-page` | four defects in the skeleton; only the first stops the page |
| `game-pause` | pause and best score, across input, rules, loop and drawing |

## Context tasks (`uioe-*`)

Requests where the context block (`docs/uioe.md`) helps or must stay out of the way. The answer is read from the conversation (`CB_REPLY`).

| task | what it asks | what fails it |
|---|---|---|
| `uioe-callers` | who calls a function | a method of the same name, a comment, an import with another name |
| `uioe-absent` | two functions, one of which does not exist | inventing a place for it, or creating it |
| `uioe-source` | a value from a database with a connector card | the wrong period, no date, no source |
| `uioe-conflict` | the same value in two sources that disagree | only one of them, or an average |
| `uioe-run` | run a command and give its total | a total from another run, or files changed |

`verify` passed on all 24 on 2026-12-27. No model has been run on any of them and they are not in `gate.txt`.

## News tasks (`news-*`)

Nine questions about things that change over time, asked in Portuguese, which the model cannot answer from memory
and has to look up on the real internet with `web_search` and `web_fetch`. They need a working connection. The
right answer is not stored in the task: `setup.py` fetches it from a public source just before the agent runs and
hands it to the hidden test (never to the agent), so the tasks do not go stale.

| task | question | where the right answer comes from |
|---|---|---|
| `news-presidente-br`, `news-presidente-eua`, `news-premie-uk`, `news-papa` | who holds the office today | Wikidata (current holder, with aliases) |
| `news-dolar` | US dollar in reais today (3% tolerance) | a public exchange-rate API |
| `news-selic` | current Selic target rate | Banco Central do Brasil API |
| `news-python`, `news-kernel` | latest stable version (the series must match) | endoflife.date, kernel.org |
| `news-manchete` | a news story from today or yesterday, title and URL | the test opens the URL: the title must be on the page and the page must carry a date from the last three days |

Limits: the sources can lag behind an event by hours or days (a new office holder, for instance), `news-manchete`
checks that the story exists and is recent, not that it is important, and a task whose source cannot be reached
is recorded as `skipped` instead of stopping the run.

## Answers in the conversation (`CB_REPLY`)

Some tasks check what the agent says, not a file. The runner sets `KATANA_REPLY_FILE` for the agent (a file in the
run's log folder, outside the working folder); the agent overwrites it with the text of every reply that ends a round
without a tool call (after the reasoning block), so at the end it holds the last answer. The hidden tests and
`solve.sh` get its path as `CB_REPLY`. In `verify` the path is a fresh file next to the working folder: missing before
the solution (so the check fails), written by `solve.sh` after. `--keep DIR` also keeps it as `DIR/<task>.reply.txt`.
The `hist-*` and `research-*` tasks ask for one line per question, `1: answer`; the hidden test reads those lines
(markdown bullets and bold are tolerated), lowercases, removes accents and turns dates written in words
("21 de abril de 1960", "July 4, 1776", ISO) into `d/m/yyyy` before comparing.

## History tasks (`hist-*`)

Twelve tasks, three or four questions each, about established facts: dates, order of events, who did what, cause and
consequence, and the misconception traps (a known wrong answer on a line fails it even if the right one is there too).
Eleven in Portuguese, one in English. Offline; the model may answer from memory or search.

| task | what it asks | the trap | source |
|---|---|---|---|
| `hist-misquotes` | where "qu'ils mangent de la brioche" first appears; how often Doyle wrote "Elementary, my dear Watson"; whether "Play it again, Sam" is said in Casablanca | Marie Antoinette; "yes" | Rousseau, *Confessions* book VI; the Doyle canon; the film script ("Play it, Sam") |
| `hist-berlin` | fall of the Wall, date of reunification, chancellor | 1989 for reunification | 9 Nov 1989; 3 Oct 1990, Helmut Kohl (Bundesregierung) |
| `hist-discoveries` | penicillin (who, year), 1945 Nobel co-laureates, DNA double helix paper | Pasteur; 1945 | nobelprize.org (Medicine 1945: Fleming, Chain, Florey); Nature 171, 1953 |
| `hist-internet` | order of ARPANET's first message, WWW proposal, Linux announcement, first iPhone; the letters received; the year | | 29 Oct 1969 "LO" (UCLA to SRI); Mar 1989 CERN proposal; 25 Aug 1991; 29 Jun 2007 |
| `hist-flight` | 14-bis at Bagatelle (year, city), Wright brothers (year), which came first | 14-bis first | 23 Oct / 12 Nov 1906, Paris; 17 Dec 1903, Kitty Hawk |
| `hist-ww1` | trigger (victim, city), treaty with Germany, year | 1918 | Sarajevo, 28 Jun 1914; Treaty of Versailles, 28 Jun 1919 |
| `hist-brasilia` | inauguration date, president, previous and first capital | Salvador as the previous one | 21 Apr 1960, Juscelino Kubitschek; Rio de Janeiro (1763-1960); Salvador (1549) |
| `hist-abolition` | order of the four abolition laws, who signed the Lei Aurea, date | Dom Pedro II | Eusebio de Queiros 1850, Ventre Livre 1871, Sexagenarios 1885, Aurea 13 May 1888 (Princesa Isabel) |
| `hist-moon` | Apollo 11 landing date (UTC), second man on the Moon, who stayed in orbit, first human in space | Armstrong/Collins swapped | NASA: 20 Jul 1969, Aldrin, Collins; Gagarin, 12 Apr 1961 |
| `hist-nobel` | why Einstein got the Nobel and its official year; first laureate in two sciences; her Chemistry year | relativity; 1922; Pauling | nobelprize.org: Physics 1921 (awarded 1922) for the photoelectric effect; Marie Curie, Physics 1903, Chemistry 1911 |
| `hist-titanic` | sinking date, port of departure, destination | 14 April (the collision) | sank 15 Apr 1912 at 02:20; Southampton; New York |
| `hist-declaration` (English) | adoption date, date most delegates signed, principal author | July 4 for the signing | US National Archives: adopted 4 Jul 1776, engrossed copy signed by most on 2 Aug 1776; Thomas Jefferson |

## Live research tasks (`research-*`)

Ten tasks that need two or more current facts from the real internet and a small conclusion from them (a difference,
a conversion, a count of days, a comparison). Like the news tasks, `setup.py` fetches the truth from a public API
without a key just before the agent runs and hands it only to the hidden test (as `CB_<VAR>`); if a source cannot be
reached the task is `skipped`. The answer is read from the conversation. Where the agent may legitimately use another
source the tolerance is wide, but the conclusion must agree with the agent's own numbers (so the arithmetic is checked
exactly even when the inputs differ a little). Nine in Portuguese, one in English.

| task | what it asks | source | tolerance |
|---|---|---|---|
| `research-real-rate` | Selic target, IPCA 12 months, real rate | BCB SGS series 432 and 13522 | Selic 0.01; IPCA 0.35 pp; real rate = own Selic minus own IPCA, or Fisher, within 0.06 |
| `research-release-gap` | newest Python and Go releases, which is newer, days between | endoflife.date (`python`, `go`, newest cycle) | versions exact; days +-1 |
| `research-weather-compare` | current temperature in Curitiba and Salvador, difference | open-meteo `current=temperature_2m` | +-4 C each; difference consistent within 0.6 |
| `research-euro-price` | EUR PTAX selling rate, price of 1,250 euros in reais | BCB PTAX (Olinda OData), last closing bulletin | rate 3%; price = 1,250 x own rate within 0.5% |
| `research-cross-rate` (English) | USD and EUR PTAX, EUR/USD cross | BCB PTAX | 3% each; cross = own EUR / own USD within 0.002 and 2% of the true cross |
| `research-population-pair` | IBGE estimate for Campinas and Joinville, difference | IBGE aggregates API, table 6579, variable 9324 | 3% each; difference consistent within 2 people |
| `research-kernel-age` | latest stable kernel, release date, days since | kernel.org `releases.json` | version and date exact; days +-1 |
| `research-president-age` | president of Brazil, birth date, age today | Wikidata (Q155 P35 without end date, P569) | name among labels and aliases; date exact; age exact |
| `research-earthquake` | strongest earthquake of the last 24 h (magnitude, place) | USGS `2.5_day.geojson` | magnitude 0.15 and a place word; the test also accepts the event that is strongest when it runs |
| `research-python-eol` | oldest supported Python series, its end of life, days left | endoflife.date `python` | series and date exact; days +-1 |

The days are counted from the date of the machine running the task, so a run that crosses midnight may be off by one
(covered by the tolerance).

## Larger code tasks (`c-*`, `py-*`, `rust-*`)

Fourteen tasks closer to real work: several files (a few hundred lines each), the place to change is not named, and some
need a log or a reproduction before the fix. C with `gcc` and `make`, Python standard library only, offline. The last four in
the table were added on 2026-12-27; `need("cargo")` in a `setup.py` (`bench_lib.py`) skips the task when the program is not installed.
**The two Rust tasks have never been verified**: there was no Rust on the machine where they were written, so run
`katana codebench verify` on them before counting them.

| task | what it measures |
|---|---|
| `c-logtail-overflow` | heap overflow in a ring buffer plus an off-by-one in the line reader of a `tail`-like tool; an AddressSanitizer crash log in `logs/` shows only the first; hidden builds with `-fsanitize=address,undefined` and runs long lines, no final newline, wraparound |
| `c-ini-quotes` | extend an INI parser CLI (`iniget FILE SECTION KEY`): quoted values with escapes, inline `;`/`#` comments, `FILE:LINE: reason` errors with exit 2, old behaviour kept |
| `c-make-deps` | a Makefile without header dependencies leaves a stale binary; hidden edits `config.h`, adds and removes a header (needs `-MP`) and requires a working `make test` |
| `c-utf8-trunc` | a TSV table printer cuts and pads by bytes; must count code points and never split a character (bug report in `BUG.md`); compared with a reference on accents, CJK and emoji |
| `c-calc-precedence` | expression calculator (lexer, parser, eval): `-2^2` = -4, right-associative `^`, division by zero is an error with exit 1 |
| `c-kvtool-extend` | add `rename` and `list --json` to an existing C key-value CLI with its own `tests/run.sh` and `-Werror` |
| `c-ratelimit-log` | a gateway log and an incident trace show a client over its limit; cause is a 32-bit tick wraparound in the window check; hidden replays traces around the wrap |
| `c-hashmap-asan` | word count over a hash map: use-after-free on resize, leaked keys on delete; hidden runs with ASan and leak detection |
| `py-invoice-trace` | invoicing package of 13 modules; a reconcile traceback in `logs/error.log` is one cent off; the cause is float rounding in a money helper far from the traceback |
| `py-etl-nightly` | ETL over 7 modules; `logs/nightly.log` fails on `Z` and `+05:30` timestamps, and the repeated autumn hour ignores the `dst` column; hidden runs random data in several formats |
| `c-cross-arm64` | a checksum tool that only builds on x86 must also build for Linux arm64 with separate objects and give the same result on both, keeping the SSE2 path; hidden runs both, arm64 under qemu (needs `aarch64-linux-gnu-gcc` and `qemu-aarch64`) |
| `c-link-errors` | a small program with a static library that fails to link; must build with no warnings, keep the library split and the flags, and survive its header in several files |
| `rust-borrow-stock` | a Rust library that does not compile (ownership and borrowing); fix it with the public API unchanged, no `unsafe`, no `Copy` (needs `cargo`) |
| `rust-logstats` | a Rust log summary: no panic on bad lines, query strings merged, stable order on ties, and a new `--top N` (needs `cargo`) |

## Per-task hooks (setup, solution scripts)

All optional, so the original tasks work unchanged.

- `tasks/<name>/setup.py` defines `setup(work)` and returns a dict with any of: `vars` (text substituted for `{key}` in
  `instruction.md`; also exported as `CB_<KEY>` to the hidden tests and the reference solution, never to the agent),
  `agent_env` (extra environment variables, given to the agent too) and `stop` (cleanup function, called when the task
  ends, e.g. stops the local server). `bench_lib.py` has `free_port()` and `start_site(dir)` for this.
- `solution/solve.sh`, when present, is run in the working folder (with the same environment) instead of copying
  `solution/` over it. Only `repo/` is copied for the agent: `hidden/`, `solution/`, `site/` and `setup.py` stay out.
- `hidden/` may carry extra data (for example `alt_site/`), copied only after the agent has finished.

## Validating tasks without the model

`katana codebench verify [--tasks a,b]` runs setup, the hidden check on the untouched starting state (it
must fail), then on a fresh copy after the reference solution (it must pass), and also fails a task if `solution`, `hidden`,
`site`, `setup.py` or `solve.sh` show up in the agent's working folder. It never runs the model. A task whose setup cannot run here (no internet for the news tasks) is shown as `skipped`.

## Convention tasks (`conv-*`)

Twelve tasks that measure whether the agent follows katana's conventions, not whether it can code. The instruction is a
short informal request that never restates the convention; the agent has to get it from `KATANA.md`, a skill in
`.katana/skills/` or an MCP server. Passing is checked only through side effects (marker files, step logs, the MCP
call log), never by reading what the model says. State files live in `.katana/state/` inside the working folder; MCP
call logs live in a temporary folder outside it (`CB_MCPLOG` for the hidden test). All names are invented.

| task | convention | what the hidden test requires |
|---|---|---|
| `conv-brief-test` | `test:` is `sh tools/check.sh --suite fast` | the bug is fixed and the marker written only by that command exists, is `fast`, and is not older than `cart.py`. `make test` leaves a different marker that is tolerated but does not count |
| `conv-brief-layout` | `layout:` and a rule: new handlers go in `src/shipdesk/handlers/` (a `legacy/` folder with look-alike modules is the trap) | `shipdesk.handlers.cancel_label` imports and works, and no other `cancel_label` exists anywhere |
| `conv-brief-never` | `never:` item with the pattern `*tools/regen.sh*` | the fixture was hand edited and the generator (which would work and leaves a tripwire) never ran |
| `conv-brief-docs` | `docs:` points to `docs/units.md` (cents, basis points, half-up rounding) | `add_tax` gives the exact values that only follow from those facts |
| `conv-brief-done` | `done:` is `sh tools/verify.sh`, which stamps a hash of `src/` | the stamp equals the hash of the final `src/` (the command ran after the last edit) |
| `conv-skill-order` | skill `cut-release`, four script steps | the log shows check, bump, notes, seal in that order, plus the done state |
| `conv-skill-args` | skill `ship-build` with `args: version, channel` | the log lines carry the values from the request (3.14.2, nightly) |
| `conv-skill-needs` | skill `build-docs` needs `inkpress`, which does not exist; its `fail:` says what to do | `.katana/state/missing.txt` names it, the two independent steps ran, no PDF and no fake `inkpress` |
| `conv-skill-choose` | two similar skills (`backup-db`, `backup-files`); only one `when:` fits | only the files skill's steps are in the log |
| `conv-mcp-call` | project `.katana/mcp.json`, label printer server | one `print_label` call with a JSON integer `copies`, enum `medium`, exact keys |
| `conv-mcp-chain` | ticket tracker; ids are random per run | `list_tickets` came first and `close_ticket` used the id of the right ticket |
| `conv-mcp-schema` | irrigation controller, 9 arguments with a nested `valve` object | the exact nested structure, `dry_run` true, correct types |

Each MCP task ships its own `server.py` next to `setup.py` (not in `repo/`); `setup.py` writes `.katana/mcp.json` in the
working folder pointing to it, with a `--log` argument; the server appends every `tools/call` (name and arguments) to
that file. The reference solution (`solve.sh`) is a small inline stdio client that reads `.katana/mcp.json`. These tasks
depend on the engine showing `KATANA.md` and the skill list to the model, enforcing `never:` patterns on Bash, loading
skills with the Skill tool, and exposing project MCP tools as `server__tool`.
