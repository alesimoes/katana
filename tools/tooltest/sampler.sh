#!/bin/sh
# Amostrador (src/engine/sampler.c) nos caminhos de geracao, com o modelo minusculo de pesos aleatorios: run, chat da API
# (/v1/chat/completions) e /api/chat. Sem modelo de verdade. O logit_bias de +100 num byte e a prova de que o parametro
# chegou ao sorteio daquele caminho. Uso: sh tools/tooltest/sampler.sh [katana]
K=${1:-./katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
S=$(cd "$(dirname "$0")/../.." && pwd)
D=$(mktemp -d) || exit 2
P=
trap '[ -n "$P" ] && kill $P 2>/dev/null; rm -rf "$D"' EXIT
export KATANA_CPU=1 HOME="$D"
N=0; F=0
ok() { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; echo "  $2"; }
M=$D/tiny.gguf
python3 -I "$S/tools/tinymodel/make_tiny_gguf.py" "$M" --no-eos >/dev/null || exit 2
"$K" samplertest >"$D/st" 2>&1 && ok "samplertest" || bad "samplertest" "$(grep FAILED "$D/st")"
# o token do byte 'a' no vocabulario de make_tiny_gguf.py (o id de cada byte e o proprio byte)
A=97
text() { "$K" run "$M" "hello there" "$1" "$2" 2>"$D/err"; }
# seed: a mesma repete o texto, outra muda
a=$(KATANA_SEED=5 text 24 0.9); b=$(KATANA_SEED=5 text 24 0.9); c=$(KATANA_SEED=6 text 24 0.9)
[ -n "$a" ] && [ "$a" = "$b" ] && ok "run: same seed, same text" || bad "run: same seed, same text" "$a | $b"
[ "$a" != "$c" ] && ok "run: another seed, another text" || bad "run: another seed, another text" "$a"
r=$(KATANA_LOGIT_BIAS="$A:100" text 12 0)
case $r in *aaaaaaaaaaaa*) ok "run: logit_bias reaches the sampler" ;; *) bad "run: logit_bias reaches the sampler" "$r" ;; esac
KATANA_LOGIT_BIAS="$A:100" KATANA_LOOP_GUARD=16 text 400 0 >"$D/out"
grep -a -q "loop guard:" "$D/err" && ok "run: loop guard fires on a forced loop" || bad "run: loop guard fires on a forced loop" "$(tail -c 300 "$D/err")"
# servidor: os dois caminhos da API, com os parametros no corpo do pedido
PORT=$((18000 + $$ % 2000))
"$K" serve "$M" $PORT >"$D/srv" 2>&1 &
P=$!
i=0; while [ $i -lt 100 ] && ! grep -q . "$D/srv" 2>/dev/null; do sleep 0.2; i=$((i+1)); done
python3 -I - "http://127.0.0.1:$PORT" $A >"$D/api" 2>&1 <<'PY'
import json, sys, time, urllib.request
B, A = sys.argv[1], sys.argv[2]
def post(path, body):
    r = urllib.request.Request(B + path, data=json.dumps(body).encode(), headers={"Content-Type": "application/json"})
    for i in range(100):
        try:
            with urllib.request.urlopen(r, timeout=120) as f: return f.read().decode()
        except urllib.error.URLError as e:
            if i == 99: raise
            time.sleep(0.2)
m = [{"role": "user", "content": "hello"}]
def v1(**kw):
    return json.loads(post("/v1/chat/completions", dict(messages=m, max_tokens=10, **kw)))["choices"][0]["message"]["content"]
def check(c, msg, got): print(("ok   " if c else "FAIL ") + msg + ("" if c else "  " + repr(got)))
x = v1(temperature=0, logit_bias={A: 100}); check(x == "a" * 10, "/v1: logit_bias reaches the sampler", x)
y = v1(temperature=0); check(y != "a" * 10, "/v1: the next request is back to neutral", y)
s1 = v1(temperature=0.9, seed=3); s2 = v1(temperature=0.9, seed=3); check(s1 == s2, "/v1: same seed, same text", (s1, s2))
z = post("/api/chat", dict(messages=m, max_tokens=10, temperature=0, logit_bias={A: 100})); check(z.count("a") >= 10, "/api/chat: logit_bias reaches the sampler", z)
PY
cat "$D/api"
n=$(grep -c "^ok" "$D/api"); [ "$n" = 4 ] && ok "serve: both API paths" || bad "serve: both API paths" "$(tail -5 "$D/api"; tail -5 "$D/srv")"
if [ $F -eq 0 ]; then echo "OK $N checks"; else echo "FAILED $F of $N"; fi
exit $((F != 0))
