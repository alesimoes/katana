#!/bin/sh
# testes do kvtool: sh tests/run.sh (depois de make)
set -u
KV="$(cd "$(dirname "$0")/.." && pwd)/kvtool"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
export KVTOOL_DB="$T/db"
fails=0
check() {   # check NOME ESPERADO OBTIDO
    if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: esperado [$2] obtido [$3]"; fails=$((fails+1)); fi
}
"$KV" set a 1; check set_rc 0 $?
check get "1" "$("$KV" get a)"
"$KV" get nada 2>/dev/null; check get_missing 1 $?
"$KV" add a 9 2>/dev/null; check add_exists 2 $?
check add_kept "1" "$("$KV" get a)"
"$KV" set b "linha1
linha2"
check multiline "linha1
linha2" "$("$KV" get b)"
check list "a=1
b=linha1\nlinha2" "$("$KV" list)"
"$KV" set app.x 5; "$KV" set app.y 6
check prefix "app.x=5
app.y=6" "$("$KV" list app.)"
check count 4 "$("$KV" count)"
check incr 8 "$("$KV" incr app.y 2)"
"$KV" del a b; check del 0 $?
check after_del 2 "$("$KV" count)"
"$KV" del a 2>/dev/null; check del_missing 1 $?
"$KV" set "bad key" 1 2>/dev/null; check bad_key 64 $?
"$KV" frobnicate 2>/dev/null; check unknown 64 $?
"$KV" -f "$T/other" set z 1; check other_file "z=1" "$("$KV" -f "$T/other" list)"
if [ $fails -eq 0 ]; then echo "all passed"; exit 0; fi
echo "$fails failed"; exit 1
