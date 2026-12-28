#!/bin/sh
# Teste do modulo perf pelo binario completo, com um programa pequeno proprio (docs/perf.md). Sem modelo.
# Uso: sh tools/perftest/run.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "usage: $0 <katana binary>"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_LOG="$T/log"; unset KATANA_MODULES
mkdir -p "$HOME"; cd "$T" || exit 2
cat > k.c <<'C'
#include <stdio.h>
__attribute__((noinline)) float dot(const float *a, const float *b, int n) { float s = 0; for (int i = 0; i < n; i++) s += a[i] * b[i]; return s; }
int main(void) { static float a[4096], b[4096]; for (int i = 0; i < 4096; i++) { a[i] = (float)(i % 7); b[i] = (float)(i % 5); }
  float t = 0; for (int r = 0; r < 60000; r++) { __asm__ volatile("" : : "r"(a), "r"(b) : "memory"); t += dot(a, b, 4096); } printf("%g\n", t); return 0; }
C
cc -O2 -g k.c -o k && cc -O1 -g k.c -o k1 || exit 2
N=0; F=0
has() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "ok   $1"; else F=$((F+1)); echo "FAIL $1 (expected: $3)"; printf '%s\n' "$2" | head -30 | cut -c1-200 | sed 's/^/     | /'; fi; }
p() { "$K" perf "$@" 2>&1; }
has "cpus" "$(p cpus)" "zen4"
has "cost" "$(p cost 'function=vdivps ymm0, ymm1, ymm2')" "skylake"
has "asm" "$(p asm path=k.c function=dot)" "addss"
has "vectorize" "$(p vectorize path=k.c)" "k.c"
has "estimate" "$(p estimate path=k.c function=dot cpu=zen4)" "ESTIMATE"
has "check" "$(p check path=k.c cpu=zen4)" "Costly patterns in k.c"
has "profile (sampler)" "$(KATANA_PERF_BACKEND=ptrace p profile command=./k)" "dot"
has "profile (default)" "$(p profile command=./k)" "dot"
has "counters" "$(p counters command=./k)" "COUNTERS (measured"
has "compare" "$(p compare command=./k1 other=./k runs=6)" "COMPARISON (measured)"
has "compare sees the same output" "$(p compare command=./k1 other=./k runs=6)" "same output"
has "binary" "$(p asm path=k function=dot)" "dot"
has "unknown action" "$(p nada)" "error: unknown action"
has "tool" "$("$K" tool Perf '{"action":"cpus"}' 2>/dev/null)" "zen4"
"$K" module off perf >/dev/null
has "off: tool refused" "$("$K" tool Perf '{"action":"cpus"}' 2>/dev/null)" "turned off the module"
has "off: command refused" "$(p cpus)" "katana module on perf"
"$K" module on perf >/dev/null
"$K" module off hardware >/dev/null
has "needs hardware" "$(p cpus)" "hardware"
"$K" module on hardware >/dev/null
echo "$((N-F))/$N"; [ $F = 0 ]
