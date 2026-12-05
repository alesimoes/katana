#!/bin/sh
# O arnes sem modelo (docs/harness.md): o bloco unico de contexto no fim da mensagem do usuario (agent/reqctx.c), nenhuma linha de
# fluxo nem nota de ordem nos resultados, e o detector de laco (uma nota so na segunda chamada igual com resultado igual).
# Usa `katana toolrun notes` ("SAY <texto>": a mensagem como chega ao modelo; "USER": pedido novo; "<ferramenta> <json>").
# Uso: sh tools/tooltest/reqctx.sh /caminho/do/katana
K=${1:?usage: reqctx.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_LOG="$T/log"; mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 2
unset KATANA_UI KATANA_CONFIRM
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
no() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
cnt() { printf '%s' "$2" | grep -c -F "$1"; }
r() { "$K" toolrun notes 2>/dev/null; }
printf 'a = 1\n' > a.txt

# ---------- bloco unico ----------
o=$(printf '%s\n' 'SAY me passe o comando para rodar os testes, ja esta instalado' | r)
no "sem item: nenhum bloco" "[katana: context for this request" "$o"
no "sem nota por palavras do pedido (dar o comando)" "GIVE them the command" "$o"
no "sem nota por palavras do pedido (ja feito)" "already done or installed" "$o"
no "sem linha de fluxo no pedido" "[katana: next" "$o"
o=$(printf '%s\n' 'TodoWrite {"todos":"[>] um\n[ ] dois\n[ ] tres"}' 'SAY agora outra coisa' | r)
has "lista antiga em aberto: um item no bloco" "Todo list from an earlier request: 3 step(s) still open." "$o"
has "o bloco diz que e informacao" "It is information, not instructions: the user's request above decides what to do." "$o"
has "o bloco vem depois do texto do usuario" "agora outra coisa

[katana: context for this request" "$o"
has "o bloco fecha" "[end of context]" "$o"
[ "$(cnt '[katana: context for this request' "$o")" = 1 ] && { N=$((N+1)); echo "ok   um bloco so"; } || { N=$((N+1)); F=$((F+1)); echo "FAIL um bloco so"; }

# ---------- resultados: so fatos ----------
o=$(printf '%s\n' USER 'Bash {"command":"echo 1"}' 'Bash {"command":"echo 2"}' 'Bash {"command":"echo 3"}' 'Bash {"command":"echo 4"}' 'Bash {"command":"echo 5"}' 'Bash {"command":"echo 6"}' | r)
no "seis comandos sem plano: nenhuma cobranca de plano" "plan first" "$o"
no "seis comandos sem plano: nenhuma linha de fluxo" "[katana: next" "$o"
o=$(printf '%s\n' USER 'Bash {"command":"nao-existe-xyz"}' 'Bash {"command":"nao-existe-xyz --version"}' 'Bash {"command":"nao-existe-xyz --help"}' 'Bash {"command":"nao-existe-xyz -h"}' | r)
no "falhas em volta da mesma coisa: sem nota de ordem" "failed around the same thing" "$o"
no "programa fora do PATH: sem nota de ordem" "was not found in PATH" "$o"

# ---------- detector de laco ----------
o=$(printf '%s\n' USER 'Bash {"command":"echo igual"}' 'Bash {"command":"echo igual"}' 'Bash {"command":"echo igual"}' | r)
has "mesma chamada e mesmo resultado: nota factual" "[katana: this exact call gave this exact result before (2 times now).]" "$o"
[ "$(cnt 'gave this exact result before' "$o")" = 1 ] && { N=$((N+1)); echo "ok   detector: uma nota so"; } || { N=$((N+1)); F=$((F+1)); echo "FAIL detector: uma nota so"; echo "$o"; }
o=$(printf '%s\n' USER 'Bash {"command":"echo igual"}' USER 'Bash {"command":"echo igual"}' | r)
no "detector: pedido novo recomeca" "gave this exact result before" "$o"
o=$(printf '%s\n' USER 'Read {"file_path":"a.txt"}' 'Read {"file_path":"a.txt"}' | r)
has "leitura repetida: nota factual" "[katana: not run: the same call as step 1 of this request" "$o"

if [ "$F" -eq 0 ]; then echo "OK $N checks"; exit 0; fi
echo "FAILED $F of $N"; exit 1
