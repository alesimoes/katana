Write `dups.sh`, a bash script (coreutils and findutils only) that finds files with the same content.

`./dups.sh [-d] DIR`
- Looks at the regular files under DIR, recursively, without following symbolic links and ignoring empty files.
- For each group of two or more files with equal content it prints the paths relative to DIR, one per line, sorted bytewise (`LC_ALL=C`), then an empty line. Groups come in the order of their first path. Nothing found: prints nothing, exits with 0.
- With `-d` it also deletes every file of each group except the first one, and prints `deleted N` as the last line (also when N is 0).
- Names may have spaces, quotes, `*`, backslashes, accents or a leading `-`. Names with line breaks: skip the file and print a line to stderr that starts with `skipped`.
- Wrong usage (no DIR, more arguments, unknown option) or DIR that is not a folder: message on stderr, exit code 2, nothing deleted. If some file cannot be read: message on stderr, the others are handled, exit code 1.
- It must be executable, pass `bash -n` and `shellcheck` without warnings, and leave no temporary files.
