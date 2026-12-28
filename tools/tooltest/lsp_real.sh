#!/bin/sh
# Ferramenta LSP e validacao do Edit por simbolo contra um servidor de linguagem DE VERDADE (clangd), sem modelo:
# sh tools/tooltest/lsp_real.sh /caminho/do/katana    Sem clangd no PATH o teste e pulado (nada e instalado).
# Pasta temporaria (em $TMPDIR) que cria e apaga. Uma linha por checagem; FAILED n ou OK n checks no fim.
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
command -v clangd >/dev/null 2>&1 || { echo "SKIP: clangd nao esta no PATH"; exit 0; }
T=$(mktemp -d) || exit 2
export KATANA_LOG="$T/log"
export KATANA_LSP_C="$(command -v clangd) --background-index=false -j=2 --log=error"
export KATANA_LSP_DIAG_WAIT=20
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 2
N=0; BAD=0
out=
ok()   { N=$((N+1)); echo "ok   $1"; }
fail() { N=$((N+1)); BAD=$((BAD+1)); echo "FAIL $1"; echo "     got: $(printf '%s' "$out" | head -c 900 | tr '\n' '|')"; }
has()  { case "$out" in *"$2"*) ok "$1";; *) fail "$1 (missing: $2)";; esac; }
L()    { out=$("$K" tool LSP "$1" 2>&1); }

printf -- '-std=c11\n' > compile_flags.txt
mkdir .git
cat > a.c <<'XX'
static int add(int a, int b) {
    return a + b;
}

int twice(int x) {
    return add(x, x);
}
XX
printf 'int broken(void) {\n    return missing_name;\n}\n' > bad.c

L '{"operation":"hover","filePath":"a.c","line":6,"character":12}'
has "hover: signature" "add"
L '{"operation":"goToDefinition","filePath":"a.c","line":6,"character":12}'
has "goToDefinition" "a.c:1:12"
L '{"operation":"findReferences","filePath":"a.c","line":1,"character":12}'
has "findReferences: count" "2 references"
has "findReferences: call line" "a.c:6:12"
L '{"operation":"documentSymbol","filePath":"a.c"}'
has "documentSymbol: add" "Function add"
has "documentSymbol: twice" "Function twice"
L '{"operation":"prepareCallHierarchy","filePath":"a.c","line":1,"character":12}'
has "prepareCallHierarchy" "add"
L '{"operation":"incomingCalls","filePath":"a.c","line":1,"character":12}'
has "incomingCalls" "twice"
L '{"operation":"workspaceSymbol","filePath":"a.c","query":"twice"}'
has "workspaceSymbol" "twice"
L '{"operation":"outgoingCalls","filePath":"a.c","line":5,"character":5}'
case "$out" in *"add"*) ok "outgoingCalls";; *"returned an error"*) ok "outgoingCalls: not supported by this clangd, reported as an error";; *) fail "outgoingCalls";; esac
L '{"operation":"diagnostics","filePath":"a.c"}'
has "diagnostics: clean file" "No diagnostics"
L '{"operation":"diagnostics","filePath":"bad.c"}'
has "diagnostics: undeclared name" "bad.c:2:12: error"

out=$("$K" tool Edit '{"file_path":"a.c","symbol":"twice","new_string":"int twice(int x) {\n    return add(x, nope);\n}"}' 2>&1)
has "Edit by symbol: graded by the real server" "[lsp "
has "Edit by symbol: reports the new error" "nope"

if [ "$BAD" -gt 0 ]; then echo "FAILED $BAD of $N"; exit 1; fi
echo "OK $N checks"
