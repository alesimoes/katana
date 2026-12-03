#!/bin/sh
# Teste da ferramenta Remember (F7 do stress test: a unica forma de o modelo gravar memoria persistente
# dentro de uma sessao normal). Reusa tool_remember (agent/memory.c); aqui so confere que a ferramenta do
# agente chega la e se comporta como `katana memory add`, com um arquivo de memoria isolado deste teste.
# Uso: sh tools/tooltest/memory.sh /caminho/do/katana
K=${1:?usage: memory.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
export KATANA_MEM=$(mktemp -u)/memoria.txt
mkdir -p "$(dirname "$KATANA_MEM")"
export KATANA_LOG="$(dirname "$KATANA_MEM")/agente.log"     # as chamadas destes testes nao vao para o ~/.katana/agente.log do dono
trap 'rm -rf "$(dirname "$KATANA_MEM")"' EXIT
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
t() { "$K" tool "$@" 2>/dev/null </dev/null; }

has "Remember grava um fato novo" "ok: saved to memory" "$(t Remember '{"fact":"the preferred test framework is pytest"}')"
has "katana memory list mostra o fato" "pytest" "$("$K" memory list)"
has "Remember sem fact pede o argumento" "error: missing fact" "$(t Remember '{}')"
has "Remember recusa texto curto" "error: fact too short" "$(t Remember '{"fact":"ok"}')"
has "Remember recusa segredo" "error: not saved" "$(t Remember '{"fact":"the API key is sk-abcdefghijklmnopqrstuvwxyz0123456789"}')"
has "Remember mesmo fato no mesmo dia nao duplica" "already in memory" "$(t Remember '{"fact":"the preferred test framework is pytest"}')"
has "Remember fato do mesmo assunto substitui o anterior" "replaced the earlier fact" "$(t Remember '{"fact":"the preferred test framework and runner is unittest now, not pytest"}')"

echo "$N testes, $F falhas"
exit $F
