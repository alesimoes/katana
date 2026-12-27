#!/bin/sh
# Teste do registro de modulos (docs/modules.md): lista, ligar e desligar, dependencia, prompt, ToolSearch, ajuda, comandos, skills. Sem modelo.
# Uso: sh tools/tooltest/modules.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "usage: $0 <katana binary>"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_LOG="$T/log"; unset KATANA_MODULES
mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 2
N=0; F=0
ok()  { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; printf '%s\n' "$2" | head -20 | cut -c1-200 | sed 's/^/     | /'; }
has() { if printf '%s' "$2" | grep -qF -- "$3"; then ok "$1"; else bad "$1 (expected: $3)" "$2"; fi; }
hasnt() { if printf '%s' "$2" | grep -qF -- "$3"; then bad "$1 (unexpected: $3)" "$2"; else ok "$1"; fi; }
rc() { if [ "$2" = "$3" ]; then ok "$1"; else bad "$1 (exit $3, expected $2)" ""; fi; }
st() { "$K" module list | awk -v m="$1" '$1 == m { print $2 }'; }
PH='{"problem":"list"}'

has "list: physics on by default" "$(st physics)" "on"
has "show: tools" "$("$K" module show physics)" "Physics"
"$K" module list --json | python3 -c 'import json,sys; m=json.load(sys.stdin)["modules"]; assert any(x["name"]=="physics" and x["on"] and "Physics" in x["tools"] for x in m)' && ok "list --json is valid" || bad "list --json" ""
has "tool runs while on" "$("$K" tool Physics "$PH" 2>/dev/null)" "[many bodies]"
P1=$("$K" agentsys qwen 2>/dev/null); S='{"query":"select:Physics"}'
hasnt "ToolSearch finds it while on" "$("$K" tool ToolSearch "$S" 2>/dev/null)" "No matching"
has "help shows the command while on" "$("$K" --help 2>&1; "$K" help 2>&1)" "katana physics"

has "off" "$("$K" module off physics)" "physics off"
has "off is kept in the file" "$(cat "$HOME/.katana/modules")" "physics off"
has "another process sees it" "$(st physics)" "off"
R=$("$K" tool Physics "$PH" 2>/dev/null)
has "tool refused while off" "$R" "turned off the module physics"
hasnt "tool did not run" "$R" "[many bodies]"
hasnt "ToolSearch does not show it" "$("$K" tool ToolSearch "$S" 2>/dev/null)" '"name": "Physics"'
hasnt "ToolSearch by words does not show it" "$("$K" tool ToolSearch '{"query":"quantum physics simulation"}' 2>/dev/null)" '"name": "Physics"'
hasnt "prompt does not name it" "$("$K" agentsys qwen 2>/dev/null)" "Physics"
hasnt "help does not show the command" "$("$K" help 2>&1)" "katana physics"
R=$("$K" physics selftest 2>&1 </dev/null); C=$?
rc "command refused with 3" 3 $C; has "and says how to turn it on" "$R" "katana module on physics"
has "off again changes nothing" "$("$K" module off physics)" "already off"
"$K" module on physics >/dev/null; has "on again" "$(st physics)" "on"
[ "$P1" = "$("$K" agentsys qwen 2>/dev/null)" ] && ok "the prompt is back as it was" || bad "prompt differs after off and on" ""

"$K" module off nosuch >/dev/null 2>&1; rc "unknown name fails" 1 $?
"$K" module bogus >/dev/null 2>&1; rc "bad usage" 2 $?
has "KATANA_MODULES=-x for one process" "$(KATANA_MODULES=-physics "$K" module list | grep '^ *physics')" "off"
has "and nothing was written" "$(st physics)" "on"

"$K" module off all >/dev/null
[ -z "$("$K" module list | awk '$2 == "on"')" ] && ok "off all" || bad "off all" "$("$K" module list)"
R=$("$K" agentsys qwen 2>&1); C=$?; rc "the core prompt works with no module" 0 $C; has "core tools stay" "$R" "Bash"
has "core tool runs with no module" "$("$K" tool Bash '{"command":"echo core-ok"}' 2>/dev/null)" "core-ok"
for t in Calc Render Crypto CodeGen Quantum AuthRef AdvancedMath AlgorithmRef; do hasnt "prompt without $t" "$R" "$t"; done
"$K" module on all >/dev/null
# cada modulo: desligado sozinho, as ferramentas dele recusam e o comando sai com 3
for m in $("$K" module list | awk '$2 == "on" { print $1 }'); do
  I=$("$K" module show "$m"); "$K" module off "$m" >/dev/null
  for t in $(printf '%s\n' "$I" | sed -n 's/^  tools: *//p'); do has "$m off: $t refused" "$("$K" tool "$t" '{}' 2>/dev/null)" "turned off the module"; done
  for c in $(printf '%s\n' "$I" | sed -n 's/^  commands: *//p'); do "$K" "$c" >/dev/null 2>&1 </dev/null; rc "$m off: katana $c refused" 3 $?; done
  "$K" module on "$m" >/dev/null
done
"$K" module off all >/dev/null
# ligar um modulo liga o que ele precisa; desligar a base desliga quem depende
D=$("$K" module list | sed -n 's/^ *\([a-z]*\) .*(needs \([a-z]*\).*/\1 \2/p' | head -1)
if [ -n "$D" ]; then A=${D% *}; B=${D#* }
  "$K" module on "$A" >/dev/null; has "on $A brings $B" "$(st "$B")" "on"
  "$K" module off "$B" >/dev/null; has "off $B takes $A" "$(st "$A")" "off"
fi
"$K" module on all >/dev/null; [ "$P1" = "$("$K" agentsys qwen 2>/dev/null)" ] && ok "on all: the first prompt" || bad "on all: prompt differs" ""

echo; [ $F -eq 0 ] && { echo "OK $N checks"; exit 0; }
echo "$F of $N checks failed"; exit 1
