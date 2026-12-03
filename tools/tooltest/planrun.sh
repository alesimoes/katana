#!/bin/sh
# Testa, sem modelo, plano e execucao (TodoWrite, tools/tasks.c pr_build/pr_after): um passo do plano pode terminar com
# "=> Ferramenta args"; depois do TodoWrite os passos seguidos cuja chamada so le e esta completa rodam sem rodada do modelo.
# `katana toolrun notes` roda a fila como o laco e imprime cada passo como "[auto <ferramenta>]".
# Uso: sh tools/tooltest/planrun.sh /caminho/do/katana
K=${1:?usage: planrun.sh /path/to/katana}
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
T=$(cd "$T" && pwd -P)
export HOME="$T/home"; mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 2
unset KATANA_UI KATANA_CONFIRM KATANA_REUSE
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
no() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
cnt() { N=$((N+1)); c=$(printf '%s' "$3" | grep -c -F -- "$2"); if [ "$c" = "$4" ]; then echo "ok   $1"; else F=$((F+1)); echo "FAIL $1 ($c em vez de $4)"; echo "$3"; fi; }
r() { "$K" toolrun notes 2>/dev/null; }
printf 'a = 1\n' > a.txt; printf 'b = 2\n' > b.txt; printf 'c = 3\n' > c.txt

# leituras seguidas rodam e param no passo que muda coisas
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] read a => Read a.txt\n[ ] find b => Grep {\"pattern\": \"b =\", \"output_mode\": \"content\"}\n[ ] fix a => Edit {\"file_path\": \"a.txt\"}\n[ ] check"}' | r)
has "leitura: passo 1 rotulado" "[plan step 1]      1	a = 1" "$o"
has "leitura: Grep com JSON roda" "[plan step 2] b.txt:1:b = 2" "$o"
has "para no Edit e diz por que" "[katana: ran plan steps 1-2 without a turn and marked done; results above. Now step 3 of 4: fix a (Edit changes things, so you send that call).]" "$o"
cnt "Edit nao roda" "[auto Edit]" "$o" 0
cnt "uma nota so" "[katana: ran plan" "$o" 1
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] read a => Read a.txt\n[ ] find b => Grep b =\n[ ] fix a => Edit {\"file_path\": \"a.txt\"}"}' END | r)
has "passos rodados ficam feitos" "[end: open=1 autofinish=1" "$o"

# todos os passos so leem: a nota manda responder
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] a => Read a.txt\n[ ] b => Read `b.txt`\n[ ] c => Read \"c.txt\""}' | r)
has "todos lidos: responder" "[katana: ran plan steps 1-3 without a turn; all 3 steps are done, results above: answer the user.]" "$o"
has "caminho entre crases" "[plan step 2]      1	b = 2" "$o"
has "caminho entre aspas" "[plan step 3]      1	c = 3" "$o"

# falha: para ali e os seguintes nao rodam
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] a => Read a.txt\n[ ] x => Read nao_existe.txt\n[ ] c => Read c.txt"}' | r)
has "falha: nota" "[katana: plan step 2 failed, so katana stopped running the plan there (step 1 ran and marked done). Fix that step or do it another way; the later steps did not run.]" "$o"
no "falha: passo 3 nao roda" "c = 3" "$o"
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] x => Read nao_existe.txt\n[ ] c => Read c.txt"}' | r)
has "falha no primeiro passo" "[katana: plan step 1 failed, so katana stopped running the plan there. Fix" "$o"

# passo atual sem chamada, Bash, chamada incompleta: nada roda
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] think\n[ ] a => Read a.txt"}' | r)
cnt "passo atual sem chamada: nada roda" "[auto " "$o" 0
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] build => Bash {\"command\": \"echo oi > z.txt\"}\n[ ] a => Read a.txt"}' | r)
cnt "Bash nunca roda sozinho" "[auto " "$o" 0
N=$((N+1)); if [ -e z.txt ]; then F=$((F+1)); echo "FAIL Bash criou arquivo"; else echo "ok   Bash nao criou arquivo"; fi
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] a => Read a.txt\n[ ] the file => Read <file>\n[ ] c => Read c.txt"}' | r)
has "chamada incompleta: para e diz" "Now step 2 of 3: the file (its call is incomplete, so you send it).]" "$o"
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] a => Read a.txt\n[ ] b => Read {\"file_path\": \"b.txt\"\n[ ] c => Read c.txt"}' | r)
has "JSON sem fechar e incompleto" "Now step 2 of 3: b (its call is incomplete" "$o"
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] a => Read a.txt\n[ ] sym => Symbols\n[ ] c => Read c.txt"}' | r)
has "sem argumento e incompleto" "Now step 2 of 3: sym (its call is incomplete" "$o"
has "o texto do passo nao leva a chamada" "Now step 1 of 3: a." "$o"

# done=N segue com as leituras seguintes
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] fix => Edit {\"file_path\": \"a.txt\"}\n[ ] b => Read b.txt\n[ ] c => Read c.txt"}' 'TodoWrite {"done":1}' | r)
has "done=N roda os passos seguintes" "[katana: ran plan steps 2-3 without a turn; all 3 steps are done" "$o"

# a mesma leitura ja feita neste pedido: nao repete o conteudo, o passo fica feito
o=$(printf '%s\n' USER 'Read {"file_path": "a.txt"}' 'TodoWrite {"todos":"[>] a => Read a.txt\n[ ] b => Read b.txt\n[ ] end"}' | r)
has "repeticao: nao roda de novo" "[plan step 1] same call as above; its result is there" "$o"
cnt "repeticao: conteudo uma vez" "a = 1" "$o" 1
has "repeticao: segue" "[katana: ran plan steps 1-2 without a turn and marked done; results above. Now step 3 of 3: end (it has no call, so it is yours).]" "$o"
o=$(printf '%s\n' USER 'Grep {"pattern": "b =", "output_mode": "content"}' 'TodoWrite {"todos":"[>] b => Grep {\"pattern\":\"b =\",\"output_mode\":\"content\"}\n[ ] end"}' | r)
has "JSON reescrito na forma do leitor: casa com a chamada do modelo" "[plan step 1] same call as above" "$o"

# o resto do TodoWrite nao muda
o=$(printf '%s\n' USER 'TodoWrite {"todos":"[>] um\n[ ] dois\n[ ] tres"}' END | r)
has "plano sem chamadas: como antes" "[end: open=3 autofinish=0 nudge=1]" "$o"

echo "$((N-F))/$N ok"
[ "$F" = 0 ]
