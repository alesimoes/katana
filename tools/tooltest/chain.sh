#!/bin/sh
# Testa a ferramenta ChainLab pela porta do agente (katana tool) e roda os vetores (katana chaintest). Sem modelo e sem rede.
# Uso: sh tools/tooltest/chain.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
[ -x "$K" ] || { echo "uso: $0 <binario do katana>"; exit 2; }
N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) printf 'ok   %s\n' "$1";; *) F=$((F+1)); printf 'FAIL %s\n  esperado: %s\n  obtido:   %s\n' "$1" "$3" "$2";; esac; }
run() { "$K" tool ChainLab "$1" 2>&1; }
has "lista por nivel" "$(run '{"op":"list"}')" "level 6, economics, attacks and defence"
has "op desconhecida mostra a lista" "$(run '{"op":"nada"}')" "error: unknown op 'nada'"
has "sem input mostra a forma" "$(run '{"op":"merkle"}')" "input: {leaves:[..]"
has "input como objeto" "$(run '{"op":"rlp","input":{"encode":["cat","dog"]}}')" "0xc88363617483646f67"
has "input como texto JSON" "$(run '{"op":"rlp","input":"{\"encode\":1024}"}')" "0x820400"
has "campos soltos ao lado de op" "$(run '{"op":"rlp","encode":1024}')" "0x820400"
has "nome com hifen" "$(run '{"op":"base-fee","input":{"base_fee":8,"gas_used":30000000,"gas_limit":30000000}}')" "block +1: 9"
has "input quebrado" "$(run '{"op":"rlp","input":"{\"encode\":"}')" "error: input must be a JSON object"
has "erro ensina a forma" "$(run '{"op":"channel","input":{}}')" "channel takes input"
has "catalogo" "$(run '{"op":"ref","input":{"query":"reentrancia"}}')" "vm_demo"
"$K" chaintest || F=$((F+1))
echo "chain.sh: $N testes, $F falhas"; [ $F = 0 ]
