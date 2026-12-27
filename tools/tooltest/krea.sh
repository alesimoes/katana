#!/bin/sh
# teste da ida do transformador do Krea 2 sem peso de verdade: tools/krea/tiny_ref.py escreve um modelo minusculo de pesos aleatorios e a
# referencia em numpy; `katana render krea-dit selftest` roda o mesmo modelo em C e compara os estados intermediarios e a saida
# uso: sh tools/tooltest/krea.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
R=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
python3 "$R/tools/krea/tiny_ref.py" "$T" || { echo "FAIL: a referencia em numpy nao rodou"; exit 1; }
O=$(KATANA_CPU=1 "$K" render krea-dit selftest "$T" 2>&1); echo "$O"
C=$("$K" render krea-dit check "$T/tiny.gguf" 2>&1); echo "$C" | tail -3
echo "$O" | grep -q "todos passaram" && echo "$C" | grep -q "tem tudo" && ! echo "$O" | grep -q FALHOU
