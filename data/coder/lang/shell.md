# Shell
checked: bash 5 with shellcheck 0.11 (examples run and pass shellcheck), 2026-12-27

## card
- Quote every expansion: "$x", "$@", "$(cmd)". Arrays for argument lists, never a string with options.
- #!/usr/bin/env bash with set -euo pipefail; #!/bin/sh means POSIX only: no arrays, no [[ ]], no pipefail in older shells.
- File names have spaces: for f in ./*.txt, find ... -print0 with read -d '', never for f in $(ls).
- Check: bash -n x.sh && shellcheck x.sh. More than about 100 lines, JSON or arithmetic with decimals: write Python.

## idioms
- cd "$(dirname "$0")" || exit 1 when the script uses its own folder. Functions with local variables; main "$@" as the last line.
- tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT right after creating it.
- Errors: die() { printf '%s\n' "$*" >&2; exit 1; }. printf, not echo, for data.
- ${x:?message} stops when x is empty; ${x:-default}; ${f%.txt}; ${f##*/}.
- while IFS= read -r line; do ... done < file. Pass -- before names that come from outside: rm -- "$f".
- Write to a temporary file and mv it over the target, so nobody sees half a file.

## mistakes
- rm -rf "$dir/" with dir empty deletes /: rm -rf "${dir:?}/".
- cmd | while read ...: the loop runs in a subshell and its variables are lost. Use done < <(cmd) in bash.
- set -e does not stop inside if, && or ||, nor for local x=$(cmd): declare first, assign after.
- ((n++)) returns 1 when n was 0 and set -e ends the script: n=$((n + 1)).
- [ $x = y ] fails when x is empty or has spaces: [ "$x" = y ]. Numbers: -eq, -lt.
- sed -i differs between GNU and macOS. grep returns 1 when nothing matches: grep ... || true under set -e.
- A glob without a match stays as text: shopt -s nullglob, or [ -e "$f" ] || continue.
- sudo cmd > file writes the file without root: cmd | sudo tee file >/dev/null.
- eval and sh -c with outside data run whatever is in it.

## memory
- $(cat bigfile) loads everything: pipe it. One awk instead of a loop that starts grep and cut for each line.

## concurrency
- cmd & pid=$!; wait "$pid" gives its exit code; plain wait always returns 0.
- Parallel over files: find . -name '*.x' -print0 | xargs -0 -P 4 -n 1 cmd
- Only one copy at a time: exec 9>/tmp/x.lock; flock -n 9 || exit 1

## check
- bash -n x.sh (syntax); shellcheck x.sh (quoting and logic; the SCnnnn code has a page at https://www.shellcheck.net/wiki/SCnnnn); trace: bash -x x.sh
- POSIX: sh -n x.sh, shellcheck -s sh x.sh, and run it with dash
- install (Debian/Ubuntu): sudo apt install shellcheck

## errors
- "syntax error near unexpected token": a missing do, then, fi or a quote above; with $'\r' in the message the file has Windows line ends: sed -i 's/\r$//' x.sh
- "unbound variable": set -u found a name that was not set: ${x:-}.
- "[: too many arguments": missing quotes. "bad substitution" or "[[: not found": bash code run by sh.
- "Argument list too long": find ... -exec cmd {} + or xargs.

## example
Arguments, cleanup, names with spaces and an atomic write.
```bash run
#!/usr/bin/env bash
set -euo pipefail

die() { printf 'error: %s\n' "$*" >&2; exit 1; }

# count_lines DIR EXT: prints "lines name" of each DIR/*.EXT, largest first
count_lines() {
  local dir=$1 ext=$2 f n
  [[ -d $dir ]] || die "not a folder: $dir"
  while IFS= read -r -d '' f; do
    n=$(wc -l < "$f")
    printf '%d %s\n' "$n" "${f##*/}"
  done < <(find "$dir" -maxdepth 1 -type f -name "*.$ext" -print0) | sort -rn
}

main() {
  local tmp out
  tmp=$(mktemp -d)
  # shellcheck disable=SC2064  # expand now: tmp is local
  trap "rm -rf '$tmp'" EXIT
  printf 'a\nb\n' > "$tmp/two words.txt"
  printf 'a\n' > "$tmp/-dash.txt"
  out=$tmp/report
  count_lines "$tmp" txt > "$out.part"
  mv -- "$out.part" "$out"
  [[ $(< "$out") == $'2 two words.txt\n1 -dash.txt' ]] || die "unexpected: $(< "$out")"
}

main "$@"
```

## sources
https://www.gnu.org/software/bash/manual/bash.html https://pubs.opengroup.org/onlinepubs/9799919799/utilities/V3_chap02.html https://www.shellcheck.net/wiki/
