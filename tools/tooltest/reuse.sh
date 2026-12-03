#!/bin/sh
# Testa, sem modelo, a ficha do pedido (agent/reqcard.c) e o reaproveitamento da chamada de leitura repetida na conversa (agent/reuse.c):
# `katana toolrun notes` le "SAY <texto>" (mensagem do usuario: imprime a nota da ficha), "CARD" (a ficha inteira), "FORGET <caminho>",
# "COMPACT" e linhas "<ferramenta> <json>".
# Uso: sh tools/tooltest/reuse.sh /caminho/do/katana
K=${1:?usage: reuse.sh /path/to/katana}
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
r() { "$K" toolrun notes 2>/dev/null; }
M1='Uso Venvanse 70 mg, testosterona enantato 250 mg e Lipoland 2,5mg por semana. Quero um plano de dieta para perder gordura.'

# ---------- ficha do pedido ----------
o=$(printf '%s\n' "SAY $M1" | r)
no "ficha: primeira mensagem sem nota" "earlier messages of this conversation" "$o"
o=$(printf '%s\n' "SAY $M1" 'SAY e esse produto https://exemplo.com/p.html serve?' | r)
has "ficha: mensagem seguinte lembra os fatos" "[katana: earlier messages of this conversation already gave: Venvanse 70 mg; enantato 250 mg; Lipoland 2,5mg por semana; asked \"Quero um plano de dieta para perder gordura\". Use these; do not ask the user for them again.]" "$o"
o=$(printf '%s\n' "SAY $M1" 'SAY troquei para Lipoland 2.5 mg, refaz' | r)
has "ficha: fato repetido na mensagem nova nao volta" "already gave: Venvanse 70 mg; enantato 250 mg; asked" "$o"
o=$(printf '%s\n' "SAY $M1" 'SAY e esse produto https://exemplo.com/p.html serve?' 'SAY ok' | r)
has "ficha: o endereco entra nas seguintes" "250 mg; Lipoland 2,5mg por semana; https://exemplo.com/p.html" "$o"
o=$(printf '%s\n' "SAY $M1" 'SAY ok' CARD | r)
has "ficha: a ficha inteira (capsula)" "[card: Venvanse 70 mg;" "$o"
o=$(printf '%s\n' 'SAY oi, tudo bem?' 'SAY e ai' | r)
no "ficha: sem fatos, sem nota" "[katana: earlier messages" "$o"

# ---------- chamada repetida em outro pedido ----------
printf 'a = 1\nb = 2\n' > a.txt
REUSE="this exact call was already made earlier in this conversation and its full result is above, unchanged"
o=$(printf '%s\n' 'SAY le a.txt' 'Read {"file_path":"a.txt"}' 'SAY de novo' 'Read {"file_path":"a.txt"}' | r)
has "reuse: Read repetido em outro pedido vira nota" "$REUSE" "$o"
N=$((N+1)); if [ "$(printf '%s' "$o" | grep -c 'a = 1')" = 1 ]; then echo "ok   reuse: conteudo nao repete"; else F=$((F+1)); echo "FAIL reuse: conteudo nao repete"; echo "$o"; fi
o=$(printf '%s\n' 'SAY le a.txt' 'Read {"file_path":"a.txt"}' 'SAY de novo' 'Bash {"command":"echo c = 3 >> a.txt"}' 'Read {"file_path":"a.txt"}' | r)
no "reuse: arquivo mudou, o Read roda" "$REUSE" "$o"
has "reuse: arquivo mudou, conteudo novo" "c = 3" "$o"
printf 'a = 1\nb = 2\n' > a.txt
o=$(printf '%s\n' 'SAY le' 'Read {"file_path":"a.txt"}' 'FORGET a.txt' 'SAY de novo' 'Read {"file_path":"a.txt"}' | r)
no "reuse: resultado tirado do contexto, o Read roda" "$REUSE" "$o"
o=$(printf '%s\n' 'SAY le' 'Read {"file_path":"a.txt"}' 'COMPACT' 'SAY de novo' 'Read {"file_path":"a.txt"}' | r)
no "reuse: depois da compactacao, o Read roda" "$REUSE" "$o"
o=$(printf '%s\n' 'SAY le' 'Grep {"pattern":"b =","output_mode":"content"}' 'SAY de novo' 'Grep {"pattern":"b =","output_mode":"content"}' | r)
has "reuse: Grep repetido em outro pedido" "$REUSE" "$o"
o=$(printf '%s\n' 'SAY le' 'Grep {"pattern":"b =","output_mode":"content"}' 'Write {"file_path":"n.txt","content":"b = 9\n"}' 'SAY de novo' 'Grep {"pattern":"b =","output_mode":"content"}' | r)
no "reuse: Grep depois de uma escrita roda" "$REUSE" "$o"
o=$(printf '%s\n' 'SAY le' 'Read {"file_path":"a.txt"}' 'SAY de novo' 'Read {"file_path":"a.txt"}' | KATANA_REUSE=0 r)
no "reuse: KATANA_REUSE=0 desliga" "$REUSE" "$o"
# WebFetch: sem rede (KATANA_WEBFETCH_DRY devolve a linha da busca sem buscar)
U="https://example.com/a?b=1"
o=$(printf '%s\n' 'SAY abre' "WebFetch {\"url\":\"$U\",\"prompt\":\"resuma\"}" 'SAY de novo' "WebFetch {\"url\":\"$U\",\"prompt\":\"resuma\"}" "WebFetch {\"url\":\"$U\",\"prompt\":\"outra coisa\"}" | KATANA_WEB=1 KATANA_WEBFETCH_DRY=1 r)
has "reuse: WebFetch roda a primeira vez" "(dry run)" "$o"
has "reuse: WebFetch repetido em outro pedido" "$REUSE" "$o"
N=$((N+1)); if [ "$(printf '%s' "$o" | grep -c '(dry run)')" = 2 ]; then echo "ok   reuse: WebFetch com outro prompt roda"; else F=$((F+1)); echo "FAIL reuse: WebFetch com outro prompt roda"; echo "$o"; fi

echo "$N testes, $F falhas"
[ "$F" = 0 ]
