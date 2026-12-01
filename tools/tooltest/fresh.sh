#!/bin/sh
# Testes do eixo de atualidade do UIOE (docs/uioe.md, secao "Freshness"): so as invariantes que valem qualquer que seja a qualidade dos detectores.
# Nada aqui roda modelo nem rede: `katana uioe plan` so interpreta, classifica e roteiriza.
# Uso: sh tools/tooltest/fresh.sh /caminho/do/katana
K=$1
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
K=$(cd "$(dirname "$K")" && pwd)/$(basename "$K")
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT INT TERM
N=0; F=0
ok()   { N=$((N+1)); echo "ok   $1"; }
bad()  { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; echo "---- saida:"; printf '%s\n' "$2" | head -20; echo "----"; }
has()  { case $2 in *"$3"*) ok "$1";; *) bad "$1 (faltou: $3)" "$2";; esac; }
hasnt(){ case $2 in *"$3"*) bad "$1 (nao devia ter: $3)" "$2";; *) ok "$1";; esac; }

export HOME="$T/home"; mkdir -p "$HOME" "$T/work"
export KATANA_UIOE_LOG=0
cd "$T/work" || exit 2
plan() { "$K" uioe plan "$1" --no-trace 2>&1; }

# 1. a linha fresh existe, com a classe e a confianca, e a classe e uma das tres
for q in "bom dia" "obrigado" "hello" "thanks" "ls -la"; do
  o=$(plan "$q")
  has "fresh line for \"$q\"" "$o" "fresh     "
  case $o in *"fresh     stable"*|*"fresh     slow"*|*"fresh     live"*) ok "known class for \"$q\"";; *) bad "known class for \"$q\"" "$o";; esac
  has "confidence shown for \"$q\"" "$o" "(conf "
done

# 2. saudacao e comando de shell: nada a consultar, nunca um passo web, e ficam stable
for q in "bom dia" "obrigado" "hello" "thanks" "ok, continue" "ls -la"; do
  o=$(plan "$q")
  hasnt "no web step for \"$q\"" "$o" "web.search"
  has "stable for \"$q\"" "$o" "fresh     stable"
done

# 3. o pedido de saude (mecanismos, riscos) nunca ganha passo web nem busca em codigo
for q in "quais os mecanismos de acao e os riscos dos medicamentos para pressao alta" \
         "how do statins lower cholesterol and what are the side effects" \
         "explique o mecanismo da insulina e os riscos de usar remedios para diabetes" \
         "what is the mechanism of action of ibuprofen and its main risks"; do
  o=$(plan "$q")
  hasnt "no web step for health request: $q" "$o" "web.search"
  hasnt "no web.fetch for health request: $q" "$o" "web.fetch"
  has "chat domain for health request: $q" "$o" "domain chat"
  has "fresh line for health request: $q" "$o" "fresh     "
done

# 4. um pedido com URL mantem o passo web (a liberdade de ler o endereco que o usuario deu nao depende da atualidade)
for q in "resuma https://example.com/noticia.html" "read https://example.com/docs/page and summarize it"; do
  o=$(plan "$q")
  has "web step kept for URL: $q" "$o" "web.fetch"
done

# 5. pedidos de codigo continuam locais: nunca viram busca na web por atualidade
for q in "onde fica a funcao main" "who calls parse_args" "what changed in the last commit of this repo"; do
  o=$(plan "$q")
  hasnt "no web.search for local request: $q" "$o" "web.search"
done

# 6. frases variadas (pt e en): so conferem a forma da linha (classe conhecida), qualquer que seja o veredito
for q in "qual a cotacao do dolar hoje" "what is the price of bitcoin right now" "quem ganhou o jogo ontem" \
         "the capital of France" "a capital da Franca" "is it legal to record a phone call in Brazil" \
         "qual a aliquota atual do imposto de renda" "how does photosynthesis work" "o que e uma funcao recursiva" \
         "what is the latest version of python" "quanto e 12 vezes 7" "who is the current president of Argentina" \
         "como funciona a vacina de RNA mensageiro" "what time is it in Tokyo" "translate this to english: bom dia, tudo bem"; do
  o=$(plan "$q")
  case $o in *"fresh     stable"*|*"fresh     slow"*|*"fresh     live"*) ok "known class: $q";; *) bad "known class: $q" "$o";; esac
done

# 7. o json leva o objeto fresh
o=$("$K" uioe plan "como funciona a vacina de RNA mensageiro" --json --no-trace 2>&1)
has "json has the fresh object" "$o" "\"fresh\":{\"class\":\""

# 8. KATANA_UIOE_FRESH=off: o comportamento de antes, sem linha fresh e sem objeto fresh
for q in "bom dia" "qual a cotacao do dolar hoje" "where is the function main" "resuma https://example.com/a.html"; do
  o=$(KATANA_UIOE_FRESH=off "$K" uioe plan "$q" --no-trace 2>&1)
  hasnt "no fresh line with KATANA_UIOE_FRESH=off: $q" "$o" "fresh     "
  hasnt "no fresh note with KATANA_UIOE_FRESH=off: $q" "$o" "fresh note"
done
o=$(KATANA_UIOE_FRESH=off "$K" uioe plan "bom dia" --json --no-trace 2>&1)
hasnt "no fresh object with KATANA_UIOE_FRESH=off" "$o" "\"fresh\""

# 9. a ajuda e o subcomando de treino estao ligados
o=$("$K" uioe help 2>&1)
has "usage mentions fresh-train" "$o" "fresh-train"
has "usage mentions KATANA_UIOE_FRESH" "$o" "KATANA_UIOE_FRESH"

echo "---- $N checks, $F failed"
[ "$F" = 0 ]
