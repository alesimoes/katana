#!/bin/sh
# Poker sem modelo: chamada pela ferramenta (katana tool), limites (tela, partida em andamento, nomes), revisao do historico de
# exemplo, mesa de treino, modulo desligado e o autoteste (katana poker selftest).
# Uso: sh tools/tooltest/poker.sh /caminho/do/katana
K=${1:?usage: poker.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
FX=$(cd "$(dirname "$0")/../pokertest/fixtures" && pwd)/session.txt
D=$(mktemp -d); export KATANA_LOG=$D/log KATANA_POKER_DIR=$D
trap 'rm -rf "$D"' EXIT
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  sobrou: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
t() { "$K" tool Poker "$1" 2>/dev/null </dev/null; }

R=$(t '{}')
has "sem op: lista" "push_fold(" "$R"
R=$(t '{"op":"equity","hands":["AhKh","QsQd"]}')
has "equidade exata" "46.21%" "$R"
hasnt "argumento da operacao nao e 'ignorado'" "was ignored" "$R"
R=$(t '{"op":"icm","input":{"stacks":[5000,3000,2000],"payouts":[50,30,20]}}')
has "argumentos dentro de input" "38.3929" "$R"
R=$(t '{"op":"equity","hands":["AA","KK"],"screenshot":"/tmp/x.png"}')
has "imagem de mesa e recusada" "reads no screen or picture" "$R"
R=$(t '{"op":"train","live":true,"action":"hint"}')
has "partida ao vivo e recusada" "follows no game in progress" "$R"
# revisao
R=$(t "{\"op\":\"review\",\"file\":\"$FX\"}")
has "revisao: maos do usuario" "5 hands of yours" "$R"
has "revisao: mao observada fica de fora" "1 observed" "$R"
has "revisao: erro com custo" "called 30 bb into 65" "$R"
has "revisao: pilha curta" "all-in is worth about" "$R"
has "revisao: sorte nos all-ins" "expected +62.5 bb" "$R"
has "revisao: rotulo por mesa" "T1-P1" "$R"
hasnt "revisao: nome de adversario nao sai" "Ana" "$R"
hasnt "revisao: nome de adversario nao sai (2)" "fishy" "$R"
sed "s#2026/11/02 [0-9:]* ET#$(date -u '+%Y/%m/%d %H:%M:%S') UTC#" "$FX" > "$D/now.txt"
R=$(t "{\"op\":\"review\",\"file\":\"$D/now.txt\"}")
has "sessao em andamento e recusada" "too recent" "$R"
sed 's# - 2026/11/02 [0-9:]* ET##' "$FX" > "$D/nodate.txt"
R=$(t "{\"op\":\"review\",\"file\":\"$D/nodate.txt\"}")
has "historico sem data e recusado" "have no date" "$R"
sed '/^Dealt to/d' "$FX" > "$D/obs.txt"
R=$(t "{\"op\":\"review\",\"file\":\"$D/obs.txt\"}")
has "maos que o usuario nao jogou sao recusadas" "no usable hand" "$R"
R=$(t "{\"op\":\"review\",\"file\":\"$D\"}")
has "pasta inteira e recusada" "is not a file" "$R"
# treino
R=$(t '{"op":"train","action":"start","bots":["station"],"seed":3,"hints":true}')
has "treino: conselho contra bots" "advice (bots only)" "$R"
R=$(t '{"op":"train","move":"allin"}')
has "treino: a mao segue" "you: " "$R"
R=$(t '{"op":"train","action":"hint","board":"2c 7d Kh"}')
has "treino nao aceita cartas de fora" "train takes no board" "$R"
R=$(t '{"op":"train","action":"end"}')
has "treino: fecha" "closed" "$R"
R=$(KATANA_MODULES=-poker "$K" tool Poker '{"op":"odds","hand":"AhKh"}' 2>/dev/null </dev/null)
has "modulo desligado recusa" "turned off the module poker" "$R"
R=$("$K" poker selftest 2>&1)
has "autoteste: contas" "tests, 0 failures" "$R"
has "autoteste: mesa de treino" "hands, 0 failures" "$R"

echo "poker: $N checks, $F failures"
[ "$F" -eq 0 ]
