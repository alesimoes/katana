# Source code audit (`src/audit/`, tool `Audit`, module `audit`)

A defensive analyser of source code, written in C with no library. It only reads: nothing of the audited code is run, and a
secret that is found is never printed whole.

```
katana audit [folder or file] [--low] [--groups injection,memory,...]
```

The tool is `Audit(path, groups, rule, min_confidence, severity, tests, from, limit)`. `katana module off audit` turns both off.

## What it looks at

| Group | Rules |
|---|---|
| injection | SQL, command, code, XSS, path, SSRF, deserialization, redirect, template, NoSQL, LDAP, shell variables |
| memory (C, C++) | overflow, unchecked length, off by one, use after free, double free, leak, NULL, format string, `sizeof` of a pointer |
| concurrency | lock not released, double lock, lock order, data race, wait without loop, signal handler, check then use |
| secrets | keys and tokens by shape, passwords in assignments and URLs, secret files tracked by git |
| dependencies | a short built-in list of well-known vulnerable versions (npm, PyPI, Maven, Go) |
| config, crypto | TLS off, debug on, CORS, XML entities, containers, CI pipelines, permissions, weak hash or cipher, predictable tokens |

Data flow is followed through C, C++, JavaScript, TypeScript, Python, PHP, Java, Kotlin, Go and C#, across functions and files,
using the function boundaries of the code index. A check (fixed list, prefix, limit) cleans the value only in the branch
where it holds. A comment `audit:ignore [rule]` on the line, or on the line before, silences it.

## Limits

- It is a static analysis with no types: a clean report is not proof of safety.
- Dependencies: only the built-in list, no vulnerability database; lock files are not resolved.
- Installed external analyzers are not called.
- Sizes of arrays inside C structs are not tracked.
- Files over 1 MB, binary files and more than 4000 files are left out (the report says so); one request has 90 s.
- Known false positives: a length or a capacity that lives in a structure whose buffer was filled from outside is treated as
  outside data too.

## Measured

`tools/audittest/run.sh` scans planted cases (`tools/audittest/cases/`): 63 marked lines, 63 found with the right rule, 0
findings on unmarked lines. These are the project's own cases, and the analyser was corrected against them (the first run found
57), so this is a regression check, not a detection rate on unknown code. There is no measure on an independent corpus yet.
On `src/agent/` of katana (21,000 lines of C): 54 findings, 3 of them high; the three were read by hand and were false
positives (one rule was fixed for it, the two others are the limit above).
