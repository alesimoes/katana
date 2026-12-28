# Writing code in many languages

What katana does so that the model writes good code in C, C++, Rust, Python, JavaScript, TypeScript, Java, Go, C#, Kotlin,
Swift, SQL, shell and PHP. Nothing here was measured with a model yet; the tasks for that are listed at the end.

Four pieces, each at the moment it is useful, none in the system prompt (only the tool name `LanguageGuide(language, ...)`
is there, in the by-name list):

| When | What the model gets | Code |
|---|---|---|
| a request that asks for code | the *card* of the language (under 700 bytes), in the context block of the request | `lg_request`, `src/tools/langguide.c` |
| the first `Write`/`Edit` of a file of that language | the same card, if the request did not bring it | `lg_after_write` |
| every `Write`/`Edit` | the result of the compiler or linter on that file | `src/tools/langcheck.c` |
| a build that fails in `Bash` | one line with the likely cause | `src/agent/langhint.c` |
| on demand | the guide, or one section of it | tool `LanguageGuide` |

`KATANA_MODULES=-languages` turns all of it off, `KATANA_LANGCHECK=0` only the check, `KATANA_LANGCHECK_S` changes its time limit,
`KATANA_LANG_DIR` the folder of the guides.

## Guides (`data/coder/lang/<id>.md`)

Sections: `card`, `idioms`, `mistakes` (the ones models make), `memory`, `concurrency`, `check` (build, test, lint, install),
`errors` (how to read them), `example`, `sources` (official documentation; not sent to the model). `LanguageGuide(language)`
returns everything but the example (about 4 to 7 KB) and says which tools of the language exist on this machine;
`topic` returns one section. The line `checked:` of each file says with which compiler the examples were run, or that they
were **not**; the tool repeats it to the model.

A code block marked `run` is a complete program that checks itself. `tools/tooltest/langguide_examples.py` compiles and
runs every one of them with warnings as errors (C and C++ under the sanitizers, Go with `-race`, Swift in Swift 6 mode) and
prints `skip` where the toolchain is missing. State on 2026-12-27:

- run: C, C++, Python, JavaScript, Java, Go, Swift, SQL (SQLite), shell;
- not compiled, no toolchain on the machine: **Rust, TypeScript, C#, Kotlin, PHP**. Run the script where they exist
  before trusting those examples, then update their `checked:` line.

The one-line fragments inside `idioms`, `mistakes` and `errors` are prose, not compiled.

To add a language: a row in `LG` (`langguide.c`), the file, a recipe in `langguide_examples.py`, and, when there is a fast
checker, a branch in `lc_build`.

## Which language

- A request gets cards only if it asks for code (a writing verb or a code word, English or Portuguese). The language comes
  from its name in the text, from a file name (`src/Main.kt`), and for the names that are common words, `C` and `Go`, only from
  forms such as "in C", "em Go", "C program". At most two cards.
- No language named: the folder decides, by its project file (`Cargo.toml`, `go.mod`, `tsconfig.json`, ...), else by the most
  common source extension in `.`, `src`, `lib` and `app`. This needs both a writing verb and a code word.
- Each card goes once per conversation, again after a compaction. A subagent gets its own.

`katana langcard "request" ...` prints what each request would get.

## Check after an edit

It runs after the write, in addition to the syntax check of `code.c`, and is skipped when that one failed.

| Language | Command | Scope |
|---|---|---|
| C, C++ | `gcc`/`clang -fsyntax-only -Wall`, include paths, defines and standard from `compile_commands.json` | the file |
| Rust | `cargo check --offline`, or `rustc --emit=metadata` without a `Cargo.toml` | the project |
| Go | `go vet` (network off) | the package |
| Java | `javac` into a temporary folder | the file |
| Swift | `swiftc -typecheck` | the target or the folder |
| TypeScript | `tsc --noEmit` of the project or of the PATH | the project |
| Python | `ruff` (undefined names and real errors only) or `pyflakes`, also from `.venv` | the file |
| Shell | `shellcheck -S warning` | the file |
| C#, Kotlin, PHP, SQL | none by itself: too slow, already covered (`php -l`), or no single dialect | |

Rules that keep it from misleading the model:

- For the single-file checkers the version before the first edit is checked too: what was already wrong is counted but not
  presented as new. A file that never compiled alone (a part of a single compilation unit, a file outside the compile
  database, a missing external header or Java package) gets no result at all, or one line that says it was not compiled alone.
- Errors of the edited file come first, at most six lines; errors in other files are only counted.
- From `compile_commands.json` only options that change how the code is read are taken (`-I`, `-D`, `-std` and similar), never
  one that runs something (`-fplugin`, `-B`, the compiler path).
- Nothing is downloaded. `cargo check` runs the build script and macros of the project and `node_modules/.bin/tsc` is code of
  the project, so with `KATANA_CONFIRM=1` they do not run by themselves.
- Time limits: 15 s (C, C++, Python, shell), 25 s (Java), 40 s (Go, Swift, TypeScript), 60 s (Rust). A checker that passes its limit says so once and stays off
  for the rest of the conversation. It costs its run time on every edit; on a large C++ file that is noticeable.
- No tool on the machine: one note per language and conversation says that the file was not compiled and what to install.
  katana installs nothing.

The reminder at the end of a request ("the project's check has not run since the last change") now also knows `swift test`,
Maven, Gradle and `composer test`.

## Tests and tasks

- `sh tools/tooltest/langguide.sh ./katana` (no model): guides, cards, checks, hints and the examples. `cargo` and `tsc` are
  imitated by scripts that print the documented format: this tests how katana reads them, not the compilers.
- `katana codebench run --tasks 'lang-*'`: 14 writing tasks, one per language (`tools/codebench/README.md`). To see what this
  work is worth, run them with and without `--env KATANA_MODULES=-languages`.
