#!/bin/sh
# O prompt so cresce no fim (docs/harness.md): com um modelo minusculo gerado na hora (sem GPU, sem pesos reais), varias mensagens
# seguidas e o registro de cada turno ("[turn] new=N reused=R ... gen_tok=G"): cada turno tem de reaproveitar do cache KV tudo o que o
# turno anterior deixou (R = R' + N' + G'), e o primeiro tem de comecar do prompt de sistema ja calculado. Se o prompt de sistema ou um
# turno antigo fosse reescrito no meio da sessao, R cairia.
# Uso: sh tools/tooltest/prefix.sh ./katana
D=$(cd "$(dirname "$0")/../.." && pwd)
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "uso: $0 <katana>"; exit 2; }
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_CACHE_DIR="$T/cache" KATANA_CPU=1 KATANA_CTX=65536 KATANA_LOG="$T/log" KATANA_WEB=0 KATANA_MAXTOK=2 KATANA_AUTOINDEX=0
mkdir -p "$HOME" "$T/w/lib" "$T/cache"; : > "$T/log"; cd "$T/w" || exit 2
printf 'def total(xs):\n    return sum(xs)\n' > lib/stats.py
printf 'test: python3 -m pytest -q\n' > KATANA.md
python3 "$D/tools/tinymodel/make_tiny_gguf.py" "$T/m.gguf" --arch qwen35moe --template chatml-xml > /dev/null || exit 2
printf '%s\n' "what does lib/stats.py do?" "/plan" "add a mean function" "/plan off" "/cd $T/w" "and the median?" "/exit" | timeout 120 "$K" agent "$T/m.gguf" > "$T/out" 2>&1
python3 - "$T/log" <<'PY'
import re, sys
t = [tuple(int(x) for x in re.search(r"new=(\d+) reused=(\d+) .*gen_tok=(\d+)", l).groups()) for l in open(sys.argv[1]) if "[turn]" in l]
bad = 0
if len(t) < 3: print("FAIL turnos registrados: %d" % len(t)); sys.exit(1)
if t[0][1] > 0: print("ok   primeiro turno comeca do prompt de sistema em cache (%d tokens)" % t[0][1])
else: print("FAIL primeiro turno sem prefixo de sistema"); bad = 1
for i in range(1, len(t)):
    want = t[i-1][1] + t[i-1][0] + t[i-1][2]
    if t[i][1] == want: print("ok   turno %d reaproveita os %d tokens anteriores (novos: %d)" % (i + 1, want, t[i][0]))
    else: print("FAIL turno %d reaproveitou %d de %d" % (i + 1, t[i][1], want)); bad = 1
sys.exit(bad)
PY
