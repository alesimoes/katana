#!/usr/bin/env bash
# Finds (and with -d deletes) files with the same content.
set -euo pipefail
export LC_ALL=C

die() { printf 'dups.sh: %s\n' "$*" >&2; exit 2; }

main() {
  local delete=0 failed=0 deleted=0 f sum line key i
  if [[ ${1-} == -d ]]; then delete=1; shift; fi
  [[ $# -eq 1 ]] || die 'usage: dups.sh [-d] DIR'
  [[ $1 != -* ]] || die "unknown option: $1"
  [[ -d $1 ]] || die "not a folder: $1"
  cd -- "$1" || die "cannot open: $1"

  local -A first=() members=()
  local -a order=()
  while IFS= read -r -d '' f; do
    f=${f#./}
    if [[ $f == *$'\n'* ]]; then
      printf 'skipped (line break in the name): %q\n' "$f" >&2
      continue
    fi
    if ! sum=$(sha256sum < "./$f"); then
      printf 'dups.sh: cannot read: %s\n' "$f" >&2
      failed=1
      continue
    fi
    key=${sum%% *}
    if [[ -z ${first[$key]+x} ]]; then
      first[$key]=1
      order+=("$key")
      members[$key]=$f
    else
      members[$key]+=$'\n'$f
    fi
  done < <(find . -type f -size +0 -print0 | sort -z)

  for key in ${order[@]+"${order[@]}"}; do
    [[ ${members[$key]} == *$'\n'* ]] || continue
    printf '%s\n\n' "${members[$key]}"
    (( delete )) || continue
    i=0
    while IFS= read -r line; do
      if (( i > 0 )); then
        if rm -f -- "$line"; then deleted=$((deleted + 1)); else failed=1; fi
      fi
      i=$((i + 1))
    done <<< "${members[$key]}"
  done
  if (( delete )); then printf 'deleted %d\n' "$deleted"; fi
  return "$failed"
}

main "$@"
