#!/bin/sh
# Testa, sem modelo, a deteccao e o corte do laco de web: buscas que voltam vazias/bloqueadas em volta do mesmo
# assunto (a sessao do mexico fez 10+ variacoes de query sem resposta, nenhuma identica, e nunca cortava) viram
# falha (rp_failed) e contam no mesmo obstaculo (bk_key_of), ate o pedido ser encerrado (bk_limit).
# `katana toolrun notes` ganha a linha "RESULT <ferramenta> <texto>": resultado sintetico de uma chamada, so para
# conferir a classificacao de falha e a chave/corte do obstaculo sem rede. "USER" recomeca o pedido (zera o bk).
# Uso: sh tools/tooltest/webloop.sh /caminho/do/katana
K=${1:?usage: webloop.sh /path/to/katana}
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
T=$(cd "$T" && pwd -P)
export HOME="$T/home"; mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 2
unset KATANA_UI KATANA_CONFIRM
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
no() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
r() { "$K" toolrun notes 2>/dev/null; }

EMPTY='[search: empty, sources: none (encyclopedia-pt failed: unexpected format; general-1 failed: no results, a challenge page). no result about "x". Try other words'
OK='[search: ok, sources: encyclopedia-en, 8 results] 1. Something'
BLOCKED='[web: blocked, via plain, 0 of 0 bytes of text, quality 0]'

# ---------- classificacao: busca vazia e falha, busca ok nao e ----------
o=$(printf '%s\n' USER "RESULT WebSearch $EMPTY" | r)
has "busca vazia e falha" "failed=1" "$o"
has "busca vazia: chave do obstaculo e a busca web" "key=the web search" "$o"
o=$(printf '%s\n' USER "RESULT WebSearch $OK" | r)
has "busca com resultado nao e falha" "failed=0" "$o"
o=$(printf '%s\n' USER "RESULT WebFetch $BLOCKED" | r)
has "pagina bloqueada e falha" "failed=1" "$o"
has "pagina bloqueada: chave e a pagina web" "key=the web page" "$o"

# ---------- corte: 8 buscas vazias em volta do mesmo assunto (queries diferentes) encerram o pedido ----------
seven=$(printf 'USER\n'; for i in 1 2 3 4 5 6 7; do printf 'RESULT WebSearch %s %d\n' "$EMPTY" "$i"; done)
o=$(printf '%s\n' "$seven" | r)
no "7 buscas vazias ainda nao cortam" "cut=1" "$o"
eight=$(printf 'USER\n'; for i in 1 2 3 4 5 6 7 8; do printf 'RESULT WebSearch %s %d\n' "$EMPTY" "$i"; done)
o=$(printf '%s\n' "$eight" | r)
has "8 buscas vazias cortam o pedido" "cut=1" "$o"

# ---------- pedido novo (USER) zera o obstaculo ----------
reset=$(printf 'USER\n'; for i in 1 2 3 4 5 6 7 8; do printf 'RESULT WebSearch %s %d\n' "$EMPTY" "$i"; done; printf 'USER\nRESULT WebSearch %s z\n' "$EMPTY")
o=$(printf '%s\n' "$reset" | r | grep '\[result:' | tail -1)
has "pedido novo recomeca a contagem (bk volta a 1)" "bk=1" "$o"
no "pedido novo: a primeira busca nao corta" "cut=1" "$o"

echo "----"
echo "$N testes, $F falhas"
[ "$F" = 0 ]
