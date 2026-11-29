#!/bin/sh
# Teste do escopo de escrita (F5 do teste de stress): por padrao Write, Edit e NotebookEdit recusam um caminho
# fora da pasta de trabalho atual; Read continua livre. KATANA_WRITE_SCOPE=0 tira o limite inteiro;
# KATANA_WRITE_ROOTS libera pastas extra (lista separada por ':'). Sem modelo: sh tools/tooltest/writescope.sh /caminho/do/katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
WORK=$(mktemp -d) || exit 2
OUT=$(mktemp -d) || exit 2
trap 'rm -rf "$WORK" "$OUT"' EXIT
cd "$WORK" || exit 2
N=0; BAD=0
has()  { N=$((N+1)); case "$3" in *"$2"*) echo "ok   $1";; *) BAD=$((BAD+1)); echo "FAIL $1"; echo "     esperado (contem): $2"; echo "     obtido: $3";; esac; }
hasnt(){ N=$((N+1)); case "$3" in *"$2"*) BAD=$((BAD+1)); echo "FAIL $1"; echo "     nao devia ter: $2"; echo "     obtido: $3";; *) echo "ok   $1";; esac; }

echo "x=1" > "$OUT/f.py"

has  "Write dentro da pasta de trabalho funciona" "File created successfully" \
     "$("$K" tool Write "{\"file_path\":\"inside.txt\",\"content\":\"hi\"}" 2>/dev/null </dev/null)"

has  "Write fora da pasta de trabalho e recusado" "error:" \
     "$("$K" tool Write "{\"file_path\":\"$OUT/outside.txt\",\"content\":\"hi\"}" 2>/dev/null </dev/null)"
has  "Write fora, recusado: diz a pasta e a saida" "outside the working folder" \
     "$("$K" tool Write "{\"file_path\":\"$OUT/outside.txt\",\"content\":\"hi\"}" 2>/dev/null </dev/null)"
[ -f "$OUT/outside.txt" ] && { N=$((N+1)); BAD=$((BAD+1)); echo "FAIL Write recusado nao deveria ter criado o arquivo"; } || { N=$((N+1)); echo "ok   Write recusado nao criou o arquivo"; }

has  "KATANA_WRITE_SCOPE=0 tira o limite" "File created successfully" \
     "$(KATANA_WRITE_SCOPE=0 "$K" tool Write "{\"file_path\":\"$OUT/off.txt\",\"content\":\"hi\"}" 2>/dev/null </dev/null)"

has  "KATANA_WRITE_ROOTS libera so a pasta citada" "File created successfully" \
     "$(KATANA_WRITE_ROOTS="$OUT" "$K" tool Write "{\"file_path\":\"$OUT/roots.txt\",\"content\":\"hi\"}" 2>/dev/null </dev/null)"
has  "KATANA_WRITE_ROOTS nao libera outra pasta" "error:" \
     "$(KATANA_WRITE_ROOTS="$OUT" "$K" tool Write "{\"file_path\":\"/tmp/does-not-exist-$$/x.txt\",\"content\":\"hi\"}" 2>/dev/null </dev/null)"

has  "Read fora da pasta de trabalho continua livre" "x=1" \
     "$("$K" tool Read "{\"file_path\":\"$OUT/f.py\"}" 2>/dev/null </dev/null)"

o=$("$K" tool Read "{\"file_path\":\"$OUT/f.py\"}" Edit "{\"file_path\":\"$OUT/f.py\",\"old_string\":\"x=1\",\"new_string\":\"x=2\"}" 2>/dev/null </dev/null)
has  "Edit fora da pasta de trabalho e recusado (apos Read)" "outside the working folder" "$o"
has  "Edit fora, recusado: nao alterou o arquivo" "x=1" "$(cat "$OUT/f.py")"

o=$(KATANA_WRITE_ROOTS="$OUT" "$K" tool Read "{\"file_path\":\"$OUT/f.py\"}" Edit "{\"file_path\":\"$OUT/f.py\",\"old_string\":\"x=1\",\"new_string\":\"x=2\"}" 2>/dev/null </dev/null)
has  "Edit fora, com KATANA_WRITE_ROOTS, funciona" "has been updated" "$o"
has  "Edit fora, com KATANA_WRITE_ROOTS, alterou o arquivo" "x=2" "$(cat "$OUT/f.py")"

echo "$N testes, $BAD falhas"
exit $BAD
