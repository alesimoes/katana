# katana codebench gate sem modelo (lido por tools/traintest/run.sh com ". tools/traintest/gate_part.sh"; usa $K, $D e fail;
# sozinho: K=$PWD/katana D=$(mktemp -d) fail=0; . tools/traintest/gate_part.sh)
# Portao de tarefas da especializacao com um agente de mentira que resolve conforme o lado (KATANA_SPEC): comparacao
# pareada por tarefa (erro agrupado, intervalo t, teste do sinal), PASS por ganho significativo, FAIL por perda
# significativa (parando na primeira olhada intermediaria), INCONCLUSIVE no empate (codigo 3, com a marca .rejected),
# FAIL por chamadas ruins, PASS por custo menor sem perda alem da margem, FAIL por esquecimento (tarefas qa-*),
# orcamento que encerra, intercalacao com a ordem trocada a cada par, --base-spec, tarefas extras (replays), conjunto
# padrao do gate.txt, candidato que nunca chega ao modelo, .kspec que nao existe; a separacao das tarefas do portao
# (codebench run --sessions e katana export --bench recusam as tarefas do gate.txt e as familias delas); e o script
# da noite (tools/night/continuous-run.sh) com treino e portao de mentira: so copia o .kspec quando o portao passa.
# os codigos de saida diferentes de 0 sao esperados em alguns casos: rcN=0; comando || rcN=$? (o run.sh roda com set -e)
GX="$D/cbgate"; GT="$GX/tmp"; mkdir -p "$GX/tasks" "$GX/extra/tasks" "$GT"
for t in g-a g-b g-c g-d g-e g-f g-g g-h qa-a qa-b qa-c qa-d extra/replay-x; do
  case $t in extra/*) td="$GX/extra/tasks/${t#extra/}" ;; *) td="$GX/tasks/$t" ;; esac
  mkdir -p "$td/repo" "$td/hidden"; echo "task $t" > "$td/instruction.md"; : > "$td/repo/.keep"
  printf 'import os, unittest\nclass T(unittest.TestCase):\n    def test_done(self):\n        self.assertTrue(os.path.exists("done.txt"))\n' > "$td/hidden/test_hidden.py"
done
printf '# conjunto do teste\ng-*\n\n' > "$GX/gate.txt"
: > "$GX/old.kspec"; : > "$GX/new.kspec"
cat > "$GX/agent.sh" <<'EOS'
#!/bin/sh
# agente de mentira do gate: a tarefa vem do nome da pasta (cb_<tarefa>_XXXXXX), o lado do KATANA_SPEC
set -f
t=${PWD##*/}; t=${t#cb_}; t=${t%_*}
side=base; [ "$KATANA_SPEC" = "$GATE_NEW" ] && side=cand
echo "$t $side $KATANA_SPEC" >> "$GATE_ORDER"
[ "$side" = cand ] && [ "${GATE_BROKEN:-0}" = 1 ] && { echo "KATANA_SPEC: arquivo de especializacao invalido" >&2; exit 1; }
tok=100; [ "$side" = cand ] && tok=${GATE_TOKCAND:-100}
echo "[entrada: 100 tokens, 1.0 tok/s | resposta: $tok tokens, 1.0 tok/s | contexto 110 de 4096 (2%)]" >&2
if [ "$side" = cand ]; then list=$GATE_CAND; else list=$GATE_BASE; fi
for x in $list; do case "$t" in $x) touch done.txt ;; esac; done
# chamadas que falham no registro do lado candidato (GATE_BADCAND por execucao)
if [ "$side" = cand ] && [ -n "$KATANA_LOG" ]; then i=0; while [ "$i" -lt "${GATE_BADCAND:-0}" ]; do
  printf '2026-12-04 10:00:0%s\tBash\t{"command": "false %s"}\tExit code 1\n' "$i" "$i" >> "$KATANA_LOG"; i=$((i + 1)); done; fi
exit 0
EOS
chmod +x "$GX/agent.sh"
gate() { TMPDIR="$GT" GATE_NEW="$GX/new.kspec" $K codebench gate --dir "$GX" --katana "$GX/agent.sh" --model "$D/llama.gguf" --spec "$GX/new.kspec" --timeout 20 "$@"; }
: > "$GX/order.txt"
# g2 primeiro (FAIL grava a marca), depois g1 (PASS apaga)
rc2=0; GATE_ORDER="$GX/order2.txt" GATE_BASE="g-*" GATE_CAND="g-a" gate --out "$GX/g2.json" > "$GX/g2.out" 2>&1 || rc2=$?
rej2=no; [ -s "$GX/new.kspec.rejected" ] && rej2=yes
rc1=0; GATE_ORDER="$GX/order.txt" GATE_BASE="g-a" GATE_CAND="* replay-x" gate --base-spec "$GX/old.kspec" --extra "$GX/extra" --repeat 2 --adaptive 0 --out "$GX/g1.json" > "$GX/g1.out" 2>&1 || rc1=$?
rej1=no; [ -e "$GX/new.kspec.rejected" ] && rej1=yes
rc3=0; GATE_ORDER="$GX/order3.txt" GATE_BROKEN=1 GATE_BASE="" GATE_CAND="" gate --tasks 'g-a' --out "$GX/g3.json" > "$GX/g3.out" 2>&1 || rc3=$?
rc4=0; GATE_ORDER="$GX/order4.txt" GATE_BASE="g-a" GATE_CAND="g-a" gate --tasks 'g-a,g-b' --repeat 3 --budget 0.0001 --out "$GX/g4.json" > "$GX/g4.out" 2>&1 || rc4=$?
rej4=no; [ -s "$GX/new.kspec.rejected" ] && rej4=yes
rc6=0; GATE_ORDER="$GX/order6.txt" GATE_BASE="g-*" GATE_CAND="g-*" GATE_BADCAND=4 gate --repeat 1 --out "$GX/g6.json" > "$GX/g6.out" 2>&1 || rc6=$?
rc7=0; GATE_ORDER="$GX/order7.txt" GATE_BASE="g-*" GATE_CAND="g-*" GATE_TOKCAND=50 gate --repeat 1 --margin 20 --out "$GX/g7.json" > "$GX/g7.out" 2>&1 || rc7=$?
rc8=0; GATE_ORDER="$GX/order8.txt" GATE_BASE="g-a g-b qa-*" GATE_CAND="g-* qa-a qa-b" gate --tasks 'g-*,qa-*' --repeat 1 --out "$GX/g8.json" > "$GX/g8.out" 2>&1 || rc8=$?
rc5=0; TMPDIR="$GT" $K codebench gate --dir "$GX" --katana "$GX/agent.sh" --model "$D/llama.gguf" --spec "$GX/nao-existe.kspec" > "$GX/g5.out" 2>&1 || rc5=$?
python3 - "$GX" "$rc1" "$rc2" "$rc3" "$rc4" "$rc5" "$rc6" "$rc7" "$rc8" "$rej2" "$rej1" "$rej4" <<'EOP' || fail=1
import json, sys
gx = sys.argv[1]; rc = [int(x) for x in sys.argv[2:10]]; rej2, rej1, rej4 = sys.argv[10:13]
bad = []
def chk(cond, what):
    if not cond: bad.append(what)
try:
    g1 = json.load(open(gx + "/g1.json"))
    chk(rc[0] == 0 and g1["verdict"] == "PASS" and "significantly more" in g1["reason"], "g1 PASS e codigo 0 (%s, %s)" % (rc[0], g1["verdict"]))
    chk((g1["pairs"], g1["base_solved"], g1["candidate_solved"], g1["rounds"]) == (18, 2, 18, 2), "g1 contagens %s" % [g1["pairs"], g1["base_solved"], g1["candidate_solved"]])
    chk(g1["gained"] == ["g-b", "g-c", "g-d", "g-e", "g-f", "g-g", "g-h", "replay-x"] and g1["lost"] == [] and g1["skipped"] == [], "g1 ganhas/perdidas %s %s" % (g1["gained"], g1["lost"]))
    chk(g1["solve_rate"]["ci_low"] > 0 and abs(g1["solve_rate"]["diff"] - 8 / 9) < 1e-3 and g1["pass_all_k"] == {"k": 2, "base": 1, "candidate": 9, "tasks": 9}, "g1 estatistica %s" % g1["solve_rate"])
    want = []
    for p in range(18): want += ["b", "c"] if p % 2 == 0 else ["c", "b"]
    chk(g1["order"] == want, "g1 ordem %s" % g1["order"])
    names = ["g-a", "g-b", "g-c", "g-d", "g-e", "g-f", "g-g", "g-h", "replay-x"]
    chk([t["task"] for t in g1["tasks"]] == names and g1["tasks"][0]["base"] == [True, True] and g1["tasks"][1]["base"] == [False, False], "g1 tarefas")
    chk(g1["base_spec"] == gx + "/old.kspec" and g1["candidate_spec"] == gx + "/new.kspec", "g1 specs")
    runs = [json.loads(l) for l in open(g1["runs"])]
    chk(len(runs) == 36 and {r["label"] for r in runs} == {"base", "candidate"} and all("format_errors" in r for r in runs), "g1 execucoes")
    order = [l.split() for l in open(gx + "/order.txt")]
    wseq = []
    for k in range(2):
        for i, t in enumerate(names):
            wseq += [(t, "base"), (t, "cand")] if (k * 9 + i) % 2 == 0 else [(t, "cand"), (t, "base")]
    chk([(o[0], o[1]) for o in order] == wseq, "g1 sequencia real do agente %s" % order[:4])
    chk(all(o[2] == gx + "/old.kspec" for o in order if o[1] == "base"), "g1 base com --base-spec")
    line = [l for l in open(gx + "/g1.out") if l.startswith("gate: PASS")]
    chk(len(line) == 1 and "candidate 18/18  base 2/18" in line[0], "g1 linha do veredito")
    g2 = json.load(open(gx + "/g2.json"))
    chk(rc[1] == 1 and g2["verdict"] == "FAIL" and "significantly less" in g2["reason"] and (g2["base_solved"], g2["candidate_solved"], g2["repeat"], g2["rounds"]) == (8, 1, 2, 1)
        and g2["stopped"].startswith("verdict clear") and g2["alpha"] == 0.01, "g2 FAIL parando na primeira olhada: %s" % {k: g2[k] for k in ("verdict", "rounds", "stopped", "base_solved", "candidate_solved")})
    chk(rej2 == "yes" and rej1 == "no", "marca .rejected: gravada no FAIL (%s), apagada no PASS (%s)" % (rej2, rej1))
    chk(all(l.split()[2] == "0" for l in open(gx + "/order2.txt") if l.split()[1] == "base"), "g2 base sem spec: KATANA_SPEC=0")
    g3 = json.load(open(gx + "/g3.json"))
    chk(rc[2] == 1 and g3["verdict"] == "FAIL" and "never reached" in g3["reason"], "g3 candidato que nao carrega: %s %s" % (rc[2], g3.get("reason")))
    g4 = json.load(open(gx + "/g4.json"))
    chk(rc[3] == 3 and g4["verdict"] == "INCONCLUSIVE" and (g4["base_solved"], g4["candidate_solved"], g4["rounds"]) == (1, 1, 1) and g4["stopped"] == "budget reached" and rej4 == "yes",
        "g4 empate: INCONCLUSIVE, orcamento encerra, marca gravada: %s %s" % (rc[3], {k: g4[k] for k in ("verdict", "rounds", "stopped")}))
    g6 = json.load(open(gx + "/g6.json"))
    chk(rc[5] == 1 and g6["verdict"] == "FAIL" and "more failed" in g6["reason"]
        and (g6["base_solved"], g6["candidate_solved"], g6["base_bad_calls"], g6["candidate_bad_calls"]) == (8, 8, 0, 32), "g6 FAIL por chamadas ruins: %s %s" % (rc[5], g6))
    g7 = json.load(open(gx + "/g7.json"))
    chk(rc[6] == 0 and g7["verdict"] == "PASS" and "cheaper" in g7["reason"] and g7["tokens_per_run"]["diff"] == -50, "g7 PASS por custo: %s %s" % (rc[6], g7.get("reason")))
    g8 = json.load(open(gx + "/g8.json"))
    chk(rc[7] == 1 and "forgot" in g8["reason"] and g8["forgetting"] == {"pairs": 4, "base": 4, "candidate": 2}, "g8 FAIL por esquecimento: %s %s %s" % (rc[7], g8.get("reason"), g8.get("forgetting")))
    chk(rc[4] == 2, "g5 .kspec que nao existe: codigo %d" % rc[4])
except Exception as e:
    bad.append("excecao %r" % e)
print("codebench gate: %s" % ("ok (PASS significativo 18/18 contra 2/18 com replay extra e --base-spec, FAIL significativo parando na 1a olhada, FAIL com candidato que nao carrega, "
                              "empate INCONCLUSIVE com orcamento, .kspec ausente da codigo 2, ordem b c / c b, marca .rejected, FAIL por chamadas ruins, PASS por custo, FAIL por esquecimento)" if not bad else "FALHOU " + "; ".join(bad)))
sys.exit(1 if bad else 0)
EOP
if [ -n "$(ls "$GT" | grep '^cb_')" ]; then echo "codebench gate: FALHOU (sobrou pasta temporaria)"; fail=1; fi
# separacao: tarefas do portao (e a familia delas) nao geram sessoes de treino nem entram no export --bench
mkdir -p "$GX/tasks/g-a.m01/repo" "$GX/tasks/g-a.m01/hidden"; cp "$GX/tasks/g-a/instruction.md" "$GX/tasks/g-a.m01/"
rch=0; TMPDIR="$GT" $K codebench run --dir "$GX" --katana "$GX/agent.sh" --model "$D/llama.gguf" --tasks 'g-a.m01,qa-a' --sessions "$GX/sess" --out "$GX/r.jsonl" > "$GX/ho1.out" 2>&1 || rch=$?
mkdir -p "$GX/hs"; : > "$GX/hs/lru.0.ksess"; : > "$GX/hs/lru.m03.0.ksess"
printf '{"task": "lru", "passed": true, "session": "%s"}\n{"task": "lru.m03", "passed": true, "session": "%s"}\n{"passed": true, "session": "%s"}\n' \
  "$GX/hs/lru.0.ksess" "$GX/hs/lru.m03.0.ksess" "$GX/hs/lru.0.ksess" > "$GX/hs/runs.jsonl"
$K export "$GX/hs/out.jsonl" --bench "$GX/hs/runs.jsonl" > "$GX/ho2.out" 2>&1 || true
if [ "$rch" = 1 ] && grep -q "g-a.m01" "$GX/ho1.out" && ! grep -q "qa-a," "$GX/ho1.out" && [ ! -e "$GX/r.jsonl" ] && grep -q "export: 3 sessoes de tarefas do portao" "$GX/ho2.out"; then
  echo "separacao do portao: ok (run --sessions recusa a familia de uma tarefa do gate.txt; export --bench deixa de fora lru, lru.m03 e a sessao sem campo task)"
else echo "separacao do portao: FALHOU (codigo $rch)"; cat "$GX/ho1.out" "$GX/ho2.out" | head -10; fail=1; fi
# script da noite com treino e portao de mentira: rodada 1 passa (vira o spec ativo), rodada 2 reprova (o ativo fica,
# e o portao dela compara com o ativo), depois o STOP; nada de ~/.katana e tocado (pastas proprias do teste)
NX="$GX/night"; mkdir -p "$NX/train/cur" "$NX/specs" "$NX/st"
echo '{"text": "x"}' > "$NX/train/cur/train.jsonl"
echo "check: 10 exemplos, 0 com problema, 0 contradicoes" > "$NX/train/cur/check-train.txt"
cat > "$NX/katana.sh" <<'EOS'
#!/bin/sh
# katana de mentira do script da noite: specialize grava um .kspec por rodada; codebench gate responde $NIGHT_RCS
case "$1" in
version) echo "katana de mentira" ;;
specialize) n=$(cat "$NX/st/n" 2>/dev/null || echo 0); n=$((n + 1)); echo $n > "$NX/st/n"
  echo "spec da rodada $n" > "$NX/st/r$n.kspec"; echo "VALIDACAO: abaixo da base"; echo "{\"out\": \"$NX/st/r$n.kspec\"}"
  [ $n -ge 2 ] && touch "$NX/train/STOP"; exit 0 ;;
codebench) n=$(cat "$NX/st/n"); shift; echo "$n $*" >> "$NX/st/gate-args"
  rc=$(echo "$NIGHT_RCS" | cut -d' ' -f"$n"); [ "$rc" = 0 ] && v=PASS || v=FAIL
  echo "gate: $v  candidate 1/1  base 1/1"; exit "$rc" ;;
esac
EOS
chmod +x "$NX/katana.sh"
NX="$NX" NIGHT_RCS="0 1" KATANA_INHIBITED=1 KATANA="$NX/katana.sh" KATANA_TRAINING="$NX/train" KATANA_SPECS="$NX/specs" CUR="$NX/train/cur" \
  GATE_EXTRA="$NX/no-extra" bash tools/night/continuous-run.sh > "$NX/out.txt" 2>&1 || true      # o resultado e conferido abaixo
NL=$(ls "$NX/train"/continuous-*.log 2>/dev/null | head -1)
if [ "$(cat "$NX/specs/katana.kspec" 2>/dev/null)" = "spec da rodada 1" ] && grep -q "^1 gate .*--spec $NX/st/r1.kspec" "$NX/st/gate-args" \
   && ! grep "^1 " "$NX/st/gate-args" | grep -q -- "--base-spec" && grep -q "^2 gate .*--spec $NX/st/r2.kspec .*--base-spec $NX/specs/katana.kspec" "$NX/st/gate-args" \
   && grep -q "gate: PASS" "$NL" && grep -q "gate: FAIL" "$NL" && grep -q "rodada 2: o portao nao aprovou" "$NL" && grep -q "spec ativo no desktop: $NX/st/r1.kspec" "$NL" \
   && grep -q " fim$" "$NL" && [ -e "$NX/st/r2.kspec.rejected" ] && [ ! -e "$NX/st/r1.kspec.rejected" ]; then echo "script da noite com o portao: ok (rodada aprovada vira o spec ativo, reprovada nao e ganha a marca .rejected; veredito no registro)"
else echo "script da noite com o portao: FALHOU"; cat "$NX/out.txt" "$NL" "$NX/st/gate-args" 2>/dev/null | head -40; fail=1; fi
