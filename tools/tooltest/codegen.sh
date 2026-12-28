#!/bin/sh
# teste da ferramenta CodeGen, sem modelo: especificacao -> codigo, testes isolados, gravacao em arquivo novo e em arquivo que ja existe.
# Alvo sem compilador na maquina e pulado e dito. uso: sh tools/tooltest/codegen.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
export GOCACHE=${GOCACHE:-$T/gocache}
export HOME="$T/home"; mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "ok   $1"; else echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | head -40 | sed 's/^/     /'; F=$((F+1)); fi; }
hasnt() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "FAIL $1: unexpected [$3]"; F=$((F+1)); else echo "ok   $1"; fi; }
eq() { N=$((N+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: [$2] != [$3]"; F=$((F+1)); fi; }
run() { "$K" tool "$@" 2>/dev/null; }
# gen ARQUIVO_DA_SPEC [chave valor]...: o valor true/false vai sem aspas
gen() { run CodeGen "$(python3 - "$@" <<'E'
import json, sys
a = sys.argv[1:]; d = {"spec": open(a[0]).read()}
for k, v in zip(a[1::2], a[2::2]): d[k] = {"true": True, "false": False}.get(v, v)
print(json.dumps(d))
E
)"; }

cat > a.spec <<'E'
const RATE = 2
fn clamp(x: int, lo: int, hi: int) -> int
  if lo > hi
    throw "empty range"
  return max(lo, min(x, hi))
fn twice(xs: list[int]) -> list[int]
  let out: list[int] = []
  for x in xs
    push(out, x * RATE)
  return out
test clamp(15, 0, 10) == 10
test clamp(1, 5, 2) raises
test twice([1, 2]) == [2, 4]
E
# ---- cada alvo: gera, testa isolado, cria o arquivo
for t in python:py:python3 javascript:js:node typescript:ts:node c:c:gcc go:go:go; do
  L=${t%%:*}; R=${t#*:}; X=${R%%:*}; B=${R#*:}
  o=$(gen a.spec target $L); has "$L: code in the answer" "$o" "Nothing was written"
  has "$L: structural grade" "$o" "[structural] spec checked"
  if command -v $B >/dev/null 2>&1; then
    has "$L: tests run" "$o" "[tested] 3 of 3 test lines pass"
    o=$(gen a.spec file_path new.$X); has "$L: file created" "$o" "File created: "
    [ -s new.$X ]; eq "$L: the file is there" $? 0
  else echo "--   $L: no $B here, tests not run"; fi
done
o=$(gen a.spec target c); has "c: the runtime is left out of the answer" "$o" "left out here"
hasnt "no claim of exactness" "$o" "exact"

# ---- erros: so as linhas a corrigir, nada gravado
printf 'fn f(x: int) -> int\n  return y\n' > bad.spec
o=$(gen bad.spec file_path bad.py); has "error: the line" "$o" "line 2:"; has "error: the text of the line" "$o" "| return y"; [ -e bad.py ]; eq "error: nothing written" $? 1
printf 'fn f(x: int) -> int\n  return x + 1\ntest f(1) == 3\n' > fail.spec
o=$(gen fail.spec file_path fail.py); has "failed test: error" "$o" "error: 0 of 1 test line passed"; has "failed test: its line" "$o" "line 3: test f(1) == 3"; [ -e fail.py ]; eq "failed test: nothing written" $? 1
printf 'fn f(n: int) -> int\n  let i = 0\n  while i >= 0\n    i = 1\n  return n\ntest f(1) == 1\n' > loop.spec
o=$(gen loop.spec target python); has "endless loop ends in an error" "$o" "error:"
o=$(run CodeGen '{}'); has "missing spec" "$o" "missing spec"
o=$(gen a.spec target ruby); has "unknown target" "$o" "unknown target"
o=$(gen a.spec target go file_path x.py); has "target and extension disagree" "$o" "does not match"
o=$(gen a.spec file_path x.txt); has "unknown extension" "$o" "must end in"
o=$(gen a.spec file_path no.py symbol clamp); has "symbol needs a file" "$o" "does not exist yet"
o=$(gen a.spec run false); has "run=false" "$o" "[not tested]"
o=$(KATANA_CODEGEN_RUN=0 gen a.spec); has "KATANA_CODEGEN_RUN=0" "$o" "KATANA_CODEGEN_RUN=0"

# ---- raw: marcado, so roda a pedido, e isolado
printf 'fn f(p: str) -> str\n  raw python defines s\n    import os\n    s = str(os.path.exists("%s/secret"))\n  return s\ntest f("a") == "False"\n' "$T" > raw.spec; echo x > secret
o=$(gen raw.spec); has "raw: untrusted" "$o" "[untrusted] line 2: raw python"; has "raw: not run by default" "$o" "is not run unless you ask"
printf 'fn f(p: str) -> str\n  raw python defines s\n    s = open("%s/secret").read()\n  return s\ntest f("a") raises\n' "$T" > raw2.spec
o=$(gen raw2.spec run true); has "raw: run=true cannot read the user's files" "$o" "[tested] 1 of 1"

# ---- .py que ja existe
cat > m.py <<'E'
"""doc"""
import os

RATE = 3

# keep me
def old(a, b=2):   # odd  spacing
    return a+b


class Keep:
    def a(self): return 1

    def b(self):
        return 2


if __name__ == "__main__":
    print(old(1))
E
cp m.py m0.py
printf 'fn old(a: int, b: int = 5) -> int\n  return a + b * RATE\nfn root(x: float) -> float\n  return sqrt(x) + old(1)\n' > merge.spec
o=$(gen merge.spec file_path m.py); has "merge: changed" "$o" "Changed "; has "merge: names of the file are known" "$o" "replaced old"
eq "merge: runs" "$(python3 m.py)" "16"
eq "merge: the rest did not move" "$(grep -c 'def a(self): return 1\|# keep me\|"""doc"""' m.py)" "3"
o=$(gen merge.spec file_path m.py); has "merge: the second time changes nothing" "$o" "No change in"
printf 'class Keep\n  fn a() -> int\n    return 5\n' > cls.spec; cp m.py m1.py
o=$(gen cls.spec file_path m.py); has "merge: a class that would lose a method" "$o" "would be lost"; cmp -s m.py m1.py; eq "merge: refused, file untouched" $? 0
printf 'fn a() -> int\n  return 5\n' > meth.spec
o=$(gen meth.spec file_path m.py symbol Keep.a); has "symbol: one method" "$o" "Changed "; eq "symbol: method works" "$(python3 -c 'import m; print(m.Keep().a(), m.Keep().b())')" "5 2"
printf 'return a - b\n' > body.spec
o=$(gen body.spec file_path m.py symbol old where body); has "where=body" "$o" "Changed "; eq "where=body works" "$(python3 -c 'import m; print(m.old(9, 2))')" "7"
printf 'add-param old c: int = 1\nrename old fresh\n' > ch.spec
o=$(gen ch.spec file_path m.py); has "change spec" "$o" "Changed "; eq "change spec works" "$(python3 -c 'import m; print(m.fresh(9, 2, 3), m.root(4.0))')" "7 -2.0"
o=$(gen ch.spec target python); has "change spec needs a file" "$o" "give its file_path"
printf 'fn broken(\n' > syn.py
o=$(gen merge.spec file_path syn.py); has "a file that does not parse is an error" "$o" "error:"

# ---- .js que ja existe
if command -v node >/dev/null 2>&1; then
  cat > j.js <<'E'
// top
function old(a, b) { return a+b }   // tail

function other(x) {
  return x;
}

module.exports = { old, other };
E
  printf 'fn old(a: int, b: int) -> int\n  return other(a) * b\nfn fresh(a: int) -> int\n  return old(a, 3)\n' > j.spec
  o=$(gen j.spec file_path j.js); has "js: changed" "$o" "Changed "; eq "js: works" "$(node -e 'console.log(require("./j.js").old(4, 5))')" "20"
  eq "js: the rest did not move" "$(grep -c '^// top$\|^module.exports\|^function other(x) {$' j.js)" "3"
  o=$(gen j.spec file_path j.js); has "js: the second time changes nothing" "$o" "No change in"
  printf 'export function old(a, b) { return a + b; }\n' > e.mjs
  printf 'fn old(a: int, b: int) -> int\n  return a - b\n' > e.spec
  o=$(gen e.spec file_path e.mjs symbol old); has "js: symbol" "$o" "Changed "; eq "js: export is kept" "$(node -e 'import("./e.mjs").then(m => console.log(m.old(5, 3)))')" "2"
fi
# ---- .c que ja existe: so o que o codegen gerou
printf 'int main(void) { return 0; }\n' > own.c
o=$(gen a.spec file_path own.c); has "c: someone else's file is refused" "$o" "was not generated by CodeGen"; eq "c: file untouched" "$(cat own.c)" "int main(void) { return 0; }"
if [ -f new.c ]; then
  o=$(gen a.spec file_path new.c); has "c: same spec, no change" "$o" "No change in"
  sed 's/RATE = 2/RATE = 3/; s/\[2, 4\]/[3, 6]/' a.spec > a3.spec; o=$(gen a3.spec file_path new.c); has "c: regenerated" "$o" "File regenerated"
fi
# ---- registro
o=$(run ToolSearch '{"query":"select:CodeGen"}'); has "ToolSearch has the protocol" "$o" "raw python defines data"; has "ToolSearch has the arguments" "$o" "file_path"
o=$(KATANA_MODULES=-codegen run ToolSearch '{"query":"select:CodeGen"}'); hasnt "KATANA_MODULES=-codegen hides it" "$o" "raw python defines data"
o=$(KATANA_MODULES=-codegen gen a.spec); has "KATANA_MODULES=-codegen turns it off" "$o" "turned off the module"
ls -d "$TMPDIR"/katana-codegen-* >/dev/null 2>&1; [ $? -ne 0 ]; eq "no temporary folder left" $? 0
echo; [ $F -eq 0 ] && echo "OK $N checks" || echo "$F of $N FAILED"; [ $F -eq 0 ]
