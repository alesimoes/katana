#!/bin/sh
# AdvancedMath sem modelo: chamada pela ferramenta (katana tool), lista de operacoes, erros que dizem o que mudar,
# argumentos da operacao fora do esquema sem aviso de "ignorado", chave de desligar, e o autoteste inteiro (katana mathtest).
# Uso: sh tools/tooltest/advancedmath.sh /caminho/do/katana
K=${1:?usage: advancedmath.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
export KATANA_LOG=$(mktemp)
trap 'rm -f "$KATANA_LOG"' EXIT
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  sobrou: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
t() { "$K" tool AdvancedMath "$1" 2>/dev/null </dev/null; }

R=$(t '{}')
has "sem op: lista por area" "number theory" "$R"
has "sem op: traz integrate" "integrate" "$R"
R=$(t '{"op":"factor","n":"2^67-1"}')
has "fatora (argumento no primeiro nivel)" "193707721 * 761838257287" "$R"
hasnt "argumento da operacao nao e 'ignorado'" "was ignored" "$R"
R=$(t '{"op":"integrate","input":{"expr":"x*exp(x)"}}')
has "argumentos dentro de input" "checked" "$R"
R=$(t '{"op":"integrate","input":"{\"expr\":\"1/(x^2+1)\"}"}')
has "input como texto com JSON" "atan(x)" "$R"
R=$(t '{"op":"factr","n":"91"}')
has "op errada sugere a certa" "did you mean factor" "$R"
R=$(t '{"op":"ec_order","a":0,"b":0,"p":23}')
has "erro diz o que mudar" "error: the curve is singular mod p" "$R"
R=$(t '{"op":"sat","pigeonhole":7}')
has "SAT insatisfazivel" "UNSATISFIABLE" "$R"
R=$(t '{"op":"factor","n":"2^512+1","time_ms":300}')
has "prazo curto: resposta parcial ou aviso, sem travar" "time" "$R"
R=$(KATANA_MODULES=-math "$K" tool AdvancedMath '{"op":"gcd","a":4,"b":6}' 2>/dev/null </dev/null)
has "KATANA_MODULES=-math desliga" "turned off" "$R"
R=$("$K" mathtest 2>&1)
has "autoteste completo" ", 0 failures" "$R"

echo "advancedmath: $N checks, $F failures"
[ "$F" -eq 0 ]
