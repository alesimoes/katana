#!/bin/sh
# Teste da lixeira do Bash (F4 do teste de stress): um `rm` simples, como o UNICO comando do Bash, move os alvos
# para ~/.katana/trash/<hora>/ em vez de apagar de verdade; qualquer coisa fora desse caso comum (encadeamento,
# pipe, flag desconhecida, -i, alvo fora da pasta de trabalho, alvo inexistente sem -f) roda do jeito de sempre,
# sem rede de seguranca. Sem modelo: sh tools/tooltest/trash.sh /caminho/do/katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
T=$(mktemp -d) || exit 2
HOME_SAVE=$HOME
HOME=$T/home; export HOME; mkdir -p "$HOME"          # lixeira isolada deste teste, nunca ~/.katana/trash do dono
trap 'HOME=$HOME_SAVE; rm -rf "$T"' EXIT
WORK=$T/work; mkdir -p "$WORK"; cd "$WORK" || exit 2
N=0; BAD=0
has()  { N=$((N+1)); case "$3" in *"$2"*) echo "ok   $1";; *) BAD=$((BAD+1)); echo "FAIL $1"; echo "     esperado (contem): $2"; echo "     obtido: $3";; esac; }
hasnt(){ N=$((N+1)); case "$3" in *"$2"*) BAD=$((BAD+1)); echo "FAIL $1"; echo "     nao devia ter: $2"; echo "     obtido: $3";; *) echo "ok   $1";; esac; }
exists()  { N=$((N+1)); [ -e "$2" ] && echo "ok   $1" || { BAD=$((BAD+1)); echo "FAIL $1 ($2 deveria existir)"; }; }
gone()    { N=$((N+1)); [ -e "$2" ] && { BAD=$((BAD+1)); echo "FAIL $1 ($2 nao deveria mais existir aqui)"; } || echo "ok   $1"; }
bash_()   { "$K" tool Bash "{\"command\":\"$1\"}" 2>/dev/null </dev/null; }

echo keep > important.txt
o=$(bash_ 'rm important.txt')
has   "rm simples: diz que moveu" "moved to" "$o"
gone  "rm simples: apagou da pasta de trabalho" "$WORK/important.txt"
TRASH1=$(find "$HOME/.katana/trash" -mindepth 1 -maxdepth 1 -type d | head -1)
[ -n "$TRASH1" ] && exists "rm simples: foi para a lixeira (nao apagado de verdade)" "$TRASH1/important.txt" \
                  || { N=$((N+1)); BAD=$((BAD+1)); echo "FAIL rm simples: nao criou pasta de lixeira"; }

mkdir -p d1/sub; echo a > d1/a.txt; echo b > d1/sub/b.txt
o=$(bash_ 'rm -rf d1')
has  "rm -rf pasta: diz que moveu" "moved to" "$o"
gone "rm -rf pasta: apagou da pasta de trabalho" "$WORK/d1"
TRASH2=$(find "$HOME/.katana/trash" -mindepth 1 -maxdepth 1 -type d | grep -v "^$TRASH1$" | head -1)
[ -n "$TRASH2" ] && exists "rm -rf pasta: a subpasta foi com o conteudo" "$TRASH2/d1/sub/b.txt" \
                  || { N=$((N+1)); BAD=$((BAD+1)); echo "FAIL rm -rf pasta: nao criou segunda pasta de lixeira"; }

hasnt "rm -f alvo inexistente: roda o rm de verdade, sem inventar resposta" "nothing to remove" "$(bash_ 'rm -f nope.txt')"
o=$(bash_ 'rm')
has  "rm sem operando: o rm de verdade reclama" "missing operand" "$o"
mkdir -p dircheck && echo x > dircheck/f.txt
o=$(bash_ 'rm dircheck')
has  "rm de pasta sem -r: o rm de verdade diz que e pasta" "directory" "$o"
exists "rm de pasta sem -r: a pasta continua" "$WORK/dircheck/f.txt"
o=$(bash_ 'rm -rf .')
has  "rm -rf . : o rm de verdade recusa" "refusing" "$o"
exists "rm -rf . : a pasta de trabalho continua" "$WORK/dircheck/f.txt"
rm -rf dircheck

echo x > nope2.txt
o=$(bash_ 'rm nope2.txt nope3.txt')
has  "rm sem -f com um alvo inexistente: desiste (roda rm de verdade)" "No such file" "$o"
gone "rm sem -f, desistiu: o rm de verdade ainda apaga o alvo que existia (sem rede)" "$WORK/nope2.txt"
rm -f nope2.txt

echo x > i1.txt
has  "rm -i: desiste (nao e o caso simples)" "remove" "$(printf '' | bash_ 'rm -i i1.txt')"
rm -f i1.txt

echo x > e1.txt; echo y > e2.txt
bash_ 'rm e1.txt; rm e2.txt' >/dev/null
gone "encadeado com ; roda de verdade (sem rede, por decisao documentada)" "$WORK/e1.txt"

OUT=$T/outside; mkdir -p "$OUT"; echo x > "$OUT/h1.txt"
bash_ "rm $OUT/h1.txt" >/dev/null
gone "alvo fora da pasta de trabalho: roda de verdade (sem rede)" "$OUT/h1.txt"

mkdir -p old; echo x > old/a.txt
bash_ 'rm old/a.txt' >/dev/null
OLD=$(find "$HOME/.katana/trash" -mindepth 1 -maxdepth 1 -type d | tail -1)
if [ -n "$OLD" ]; then
    touch -d '10 days ago' "$OLD" 2>/dev/null || touch -t 202001010000 "$OLD"
    bash_ 'rm -f nope4.txt' >/dev/null   # qualquer rm reconhecido chama trash_cleanup() uma vez por processo
    gone "limpeza: pasta de lixeira com mais de 7 dias foi apagada de verdade" "$OLD"
else
    N=$((N+1)); BAD=$((BAD+1)); echo "FAIL limpeza: nao achou a pasta de lixeira para envelhecer"
fi

echo "$N testes, $BAD falhas"
exit $BAD
