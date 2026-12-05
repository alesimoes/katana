# katana codebench gate sem modelo (lido por tools/traintest/run.sh com ". tools/traintest/gate_part.sh"; usa $K, $D e fail;
# sozinho: K=$PWD/katana D=$(mktemp -d) fail=0; . tools/traintest/gate_part.sh)
# Portao de tarefas da especializacao com um agente de mentira que resolve conforme o lado (KATANA_SPEC): veredito,
# contagens, ganhas e perdidas, intercalacao com a ordem trocada a cada par, --base-spec, tarefas extras (replays),
# conjunto padrao do gate.txt, candidato que nunca chega ao modelo, empate, .kspec que nao existe, e o script da noite
# (tools/night/continuous-run.sh) com treino e portao de mentira: so copia o .kspec quando o portao passa. Tambem: 3 tentativas
# por padrao, a marca <spec>.rejected (gravada no FAIL, apagada no PASS) e o FAIL por subida clara de chamadas ruins.
# os codigos de saida diferentes de 0 sao esperados em alguns casos: rcN=0; comando || rcN=$? (o run.sh roda com set -e)
GX="$D/cbgate"; GT="$GX/tmp"; mkdir -p "$GX/tasks" "$GX/extra/tasks" "$GT"
for t in g-a g-b g-c g-d extra/replay-x; do
  case $t in extra/*) td="$GX/extra/tasks/${t#extra/}" ;; *) td="$GX/tasks/$t" ;; esac
  mkdir -p "$td/repo" "$td/hidden"; echo "task $t" > "$td/instruction.md"; : > "$td/repo/.keep"
  printf 'import os, unittest\nclass T(unittest.TestCase):\n    def test_done(self):\n        self.assertTrue(os.path.exists("done.txt"))\n' > "$td/hidden/test_hidden.py"
done
printf '# conjunto do teste\ng-*\n\n' > "$GX/gate.txt"
: > "$GX/old.kspec"; : > "$GX/new.kspec"
cat > "$GX/agent.sh" <<'EOS'
#!/bin/sh
# agente de mentira do gate: a tarefa vem do nome da pasta (cb_<tarefa>_XXXXXX), o lado do KATANA_SPEC
t=${PWD##*/}; t=${t#cb_}; t=${t%_*}
side=base; [ "$KATANA_SPEC" = "$GATE_NEW" ] && side=cand
echo "$t $side $KATANA_SPEC" >> "$GATE_ORDER"
[ "$side" = cand ] && [ "${GATE_BROKEN:-0}" = 1 ] && { echo "KATANA_SPEC: arquivo de especializacao invalido" >&2; exit 1; }
echo "[entrada: 100 tokens, 1.0 tok/s | resposta: 10 tokens, 1.0 tok/s | contexto 110 de 4096 (2%)]" >&2
if [ "$side" = cand ]; then list=$GATE_CAND; else list=$GATE_BASE; fi
for x in $list; do [ "$x" = "$t" ] && touch done.txt; done
# chamadas que falham no registro do lado candidato (GATE_BADCAND por execucao)
if [ "$side" = cand ] && [ -n "$KATANA_LOG" ]; then i=0; while [ "$i" -lt "${GATE_BADCAND:-0}" ]; do
  printf '2026-12-04 10:00:0%s\tBash\t{"command": "false %s"}\tExit code 1\n' "$i" "$i" >> "$KATANA_LOG"; i=$((i + 1)); done; fi
exit 0
EOS
chmod +x "$GX/agent.sh"
gate() { TMPDIR="$GT" GATE_NEW="$GX/new.kspec" $K codebench gate --dir "$GX" --katana "$GX/agent.sh" --model "$D/llama.gguf" --spec "$GX/new.kspec" --timeout 20 "$@"; }
: > "$GX/order.txt"; : > "$GX/order2.txt"
rc1=0; GATE_ORDER="$GX/order.txt" GATE_BASE="g-a g-b" GATE_CAND="g-a g-c g-d replay-x" gate --base-spec "$GX/old.kspec" --extra "$GX/extra" --repeat 2 --out "$GX/g1.json" > "$GX/g1.out" 2>&1 || rc1=$?
rc2=0; GATE_ORDER="$GX/order2.txt" GATE_BASE="g-a g-b" GATE_CAND="g-a" gate --tasks 'g-a,g-b' --out "$GX/g2.json" > "$GX/g2.out" 2>&1 || rc2=$?
rej2=no; [ -s "$GX/new.kspec.rejected" ] && rej2=yes
rc3=0; GATE_ORDER="$GX/order3.txt" GATE_BROKEN=1 GATE_BASE="" GATE_CAND="" gate --tasks 'g-a' --out "$GX/g3.json" > "$GX/g3.out" 2>&1 || rc3=$?
rc4=0; GATE_ORDER="$GX/order4.txt" GATE_BASE="g-a" GATE_CAND="g-a" gate --tasks 'g-a,g-b' --out "$GX/g4.json" > "$GX/g4.out" 2>&1 || rc4=$?
rej4=no; [ -e "$GX/new.kspec.rejected" ] && rej4=yes
rc6=0; GATE_ORDER="$GX/order6.txt" GATE_BASE="g-a" GATE_CAND="g-a" GATE_BADCAND=4 gate --tasks 'g-a' --out "$GX/g6.json" > "$GX/g6.out" 2>&1 || rc6=$?
rc5=0; TMPDIR="$GT" $K codebench gate --dir "$GX" --katana "$GX/agent.sh" --model "$D/llama.gguf" --spec "$GX/nao-existe.kspec" > "$GX/g5.out" 2>&1 || rc5=$?
python3 - "$GX" "$rc1" "$rc2" "$rc3" "$rc4" "$rc5" "$rc6" "$rej2" "$rej4" <<'EOP' || fail=1
import json, sys
gx = sys.argv[1]; rc = [int(x) for x in sys.argv[2:8]]; rej2, rej4 = sys.argv[8], sys.argv[9]
bad = []
def chk(cond, what):
    if not cond: bad.append(what)
try:
    g1 = json.load(open(gx + "/g1.json"))
    chk(rc[0] == 0 and g1["verdict"] == "PASS", "g1 PASS e codigo 0 (%s, %s)" % (rc[0], g1["verdict"]))
    chk((g1["pairs"], g1["base_solved"], g1["candidate_solved"]) == (10, 4, 8), "g1 contagens %s" % [g1["pairs"], g1["base_solved"], g1["candidate_solved"]])
    chk(g1["gained"] == ["g-c", "g-d", "replay-x"] and g1["lost"] == ["g-b"] and g1["skipped"] == [], "g1 ganhas/perdidas %s %s" % (g1["gained"], g1["lost"]))
    want = []
    for p in range(10): want += ["b", "c"] if p % 2 == 0 else ["c", "b"]
    chk(g1["order"] == want, "g1 ordem %s" % g1["order"])
    chk([t["task"] for t in g1["tasks"]] == ["g-a", "g-b", "g-c", "g-d", "replay-x"] and g1["tasks"][1]["base"] == [True, True]
        and g1["tasks"][1]["candidate"] == [False, False], "g1 tarefas")
    chk(g1["base_spec"] == gx + "/old.kspec" and g1["candidate_spec"] == gx + "/new.kspec", "g1 specs")
    runs = [json.loads(l) for l in open(g1["runs"])]
    chk(len(runs) == 20 and {r["label"] for r in runs} == {"base", "candidate"}, "g1 execucoes")
    order = [l.split() for l in open(gx + "/order.txt")]
    wseq = []
    for k in range(2):
        for i, t in enumerate(["g-a", "g-b", "g-c", "g-d", "replay-x"]):
            wseq += [(t, "base"), (t, "cand")] if (k * 5 + i) % 2 == 0 else [(t, "cand"), (t, "base")]
    chk([(o[0], o[1]) for o in order] == wseq, "g1 sequencia real do agente %s" % order[:4])
    chk(all(o[2] == gx + "/old.kspec" for o in order if o[1] == "base"), "g1 base com --base-spec")
    line = [l for l in open(gx + "/g1.out") if l.startswith("gate: PASS")]
    chk(len(line) == 1 and "candidate 8/10  base 4/10" in line[0], "g1 linha do veredito")
    g2 = json.load(open(gx + "/g2.json"))
    chk(rc[1] == 1 and g2["verdict"] == "FAIL" and g2["lost"] == ["g-b"] and (g2["base_solved"], g2["candidate_solved"], g2["repeat"]) == (6, 3, 3), "g2 FAIL com 3 tentativas por padrao")
    chk(rej2 == "yes" and rej4 == "no", "marca .rejected: gravada no FAIL (%s), apagada no PASS (%s)" % (rej2, rej4))
    chk(all(l.split()[2] == "0" for l in open(gx + "/order2.txt") if l.split()[1] == "base"), "g2 base sem spec: KATANA_SPEC=0")
    g3 = json.load(open(gx + "/g3.json"))
    chk(rc[2] == 1 and g3["verdict"] == "FAIL" and "never reached" in g3["reason"], "g3 candidato que nao carrega: %s %s" % (rc[2], g3.get("reason")))
    g4 = json.load(open(gx + "/g4.json"))
    chk(rc[3] == 0 and g4["verdict"] == "PASS" and (g4["base_solved"], g4["candidate_solved"]) == (3, 3), "g4 empate passa")
    g6 = json.load(open(gx + "/g6.json"))
    chk(rc[5] == 1 and g6["verdict"] == "FAIL" and "bad" not in g6["reason"][:3] and "more failed" in g6["reason"]
        and (g6["base_solved"], g6["candidate_solved"], g6["base_bad_calls"], g6["candidate_bad_calls"]) == (3, 3, 0, 12), "g6 FAIL por chamadas ruins: %s %s" % (rc[5], g6))
    chk(rc[4] == 2, "g5 .kspec que nao existe: codigo %d" % rc[4])
except Exception as e:
    bad.append("excecao %r" % e)
print("codebench gate: %s" % ("ok (PASS 8/10 contra 4/10 com replay extra e --base-spec, FAIL ao perder, FAIL com candidato que nao carrega, "
                              "empate passa, .kspec ausente da codigo 2, ordem b c / c b, 3 tentativas por padrao, marca .rejected, FAIL por chamadas ruins)" if not bad else "FALHOU " + "; ".join(bad)))
sys.exit(1 if bad else 0)
EOP
if [ -n "$(ls "$GT" | grep '^cb_')" ]; then echo "codebench gate: FALHOU (sobrou pasta temporaria)"; fail=1; fi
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
