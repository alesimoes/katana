# katana codebench forge sem modelo (lido por tools/traintest/run.sh com ". tools/traintest/forge_part.sh"; usa $K, $D e fail;
# sozinho: K=$PWD/katana D=$(mktemp -d) fail=0; . tools/traintest/forge_part.sh)
# A fabrica de tarefas numa pasta de codebench de mentira: uma tarefa de origem (funcao com testes escondidos) vira
# mutantes e uma reescrita; toda tarefa forjada tem que passar no verify (falha intacta, passa com a solucao, nada
# escondido a vista), o pedido nao pode mostrar o conserto, a mesma semente da as mesmas tarefas, a origem com setup.py
# fica de fora, e --rate grava a taxa de acerto e a dificuldade no forge.json.
FX="$D/cbforge"; FT="$FX/tmp"; mkdir -p "$FX/src/tasks/clamp/repo" "$FX/src/tasks/clamp/hidden" "$FX/src/tasks/clamp/solution" "$FX/src/tasks/net/repo" "$FX/src/tasks/net/solution" "$FX/src/tasks/net/hidden" "$FT"
echo "clamp(x, lo, hi) in clamp.py must keep x inside [lo, hi]; window(xs, n) returns the last n items. Fix it." > "$FX/src/tasks/clamp/instruction.md"
printf 'def clamp(x, lo, hi):\n    return x\n' > "$FX/src/tasks/clamp/repo/clamp.py"
cat > "$FX/src/tasks/clamp/solution/clamp.py" <<'EOF'
def clamp(x, lo, hi):
    if x < lo:
        return lo
    if x > hi:
        return hi
    return x


def window(xs, n):
    if n <= 0:
        return []
    return xs[len(xs) - n:]


def mid(a, b):
    return a + (b - a) // 2


def pad(s, width):
    return s.rjust(width, "0")


def join(xs):
    return ",".join(xs)
EOF
cat > "$FX/src/tasks/clamp/hidden/test_hidden_clamp.py" <<'EOF'
import unittest
from clamp import clamp, window, mid, pad, join
class T(unittest.TestCase):
    def test_inside(self):
        self.assertEqual(clamp(5, 0, 10), 5)
    def test_below(self):
        self.assertEqual(clamp(-3, 0, 10), 0)
    def test_above(self):
        self.assertEqual(clamp(30, 0, 10), 10)
    def test_edges(self):
        self.assertEqual((clamp(0, 0, 10), clamp(10, 0, 10)), (0, 10))
    def test_window(self):
        self.assertEqual(window([1, 2, 3, 4], 2), [3, 4])
        self.assertEqual(window([1, 2], 0), [])
    def test_mid(self):
        self.assertEqual((mid(2, 10), mid(0, 7)), (6, 3))
    def test_pad(self):
        self.assertEqual(pad("7", 3), "007")
    def test_join(self):
        self.assertEqual(join(["a", "b"]), "a,b")
EOF
echo "task net" > "$FX/src/tasks/net/instruction.md"; : > "$FX/src/tasks/net/repo/.keep"; echo "x = 1" > "$FX/src/tasks/net/solution/n.py"
echo "def setup(work): return {}" > "$FX/src/tasks/net/setup.py"; echo "import unittest" > "$FX/src/tasks/net/hidden/test_hidden_net.py"
printf 'clamp\n' > "$FX/src/gate.txt"
rf1=0; TMPDIR="$FT" $K codebench forge --dir "$FX/src" --out "$FX/o1" --per-task 5 --combined 1 > "$FX/f1.out" 2>&1 || rf1=$?
TMPDIR="$FT" $K codebench forge --dir "$FX/src" --out "$FX/o2" --per-task 5 --combined 1 > "$FX/f2.out" 2>&1 || true
rv=0; TMPDIR="$FT" $K codebench verify --dir "$FX/o1" > "$FX/v.out" 2>&1 || rv=$?
printf '{"task": "clamp.m01", "passed": true}\n{"task": "clamp.m01", "passed": false}\n{"task": "clamp.s01", "passed": false}\n' > "$FX/runs.jsonl"
rr=0; $K codebench forge --rate "$FX/runs.jsonl" --out "$FX/o1" > "$FX/r.out" 2>&1 || rr=$?
python3 - "$FX" "$rf1" "$rv" "$rr" <<'EOP' || fail=1
import json, os, sys, filecmp
fx = sys.argv[1]; rf1, rv, rr = map(int, sys.argv[2:5])
bad = []
def chk(c, w):
    if not c: bad.append(w)
try:
    names = sorted(os.listdir(fx + "/o1/tasks"))
    muts = [n for n in names if ".m" in n]; specs = [n for n in names if ".s" in n]
    chk(rf1 == 0 and len(muts) == 6 and specs == ["clamp.s01"] and all(n.startswith("clamp.") for n in names), "tarefas forjadas %s" % names)
    chk(rv == 0 and "%d tasks, 0 broken" % len(names) in open(fx + "/v.out").read(), "verify das forjadas: %s" % open(fx + "/v.out").read()[-300:])
    ops = set()
    for n in names:
        m = json.load(open("%s/o1/tasks/%s/forge.json" % (fx, n)))
        ops.add(m["kind"] + ":" + m["ops"])
        chk(m["source"] == "clamp" and m["fails"].startswith("test_"), "%s forge.json %s" % (n, m))
        ins = open("%s/o1/tasks/%s/instruction.md" % (fx, n)).read()
        chk(len(ins) > 40 and "return lo" not in ins and "<=" not in ins, "%s pedido mostra o conserto: %s" % (n, ins))
        chk(sorted(os.listdir("%s/o1/tasks/%s/hidden" % (fx, n))) == ["test_hidden_clamp.py"], "%s hidden" % n)
    chk(len({o.split(":")[1] for o in ops if o.startswith("mutant") and "+" not in o}) >= 4 and any("+" in o for o in ops), "operadores variados e um combinado: %s" % sorted(ops))
    s = open(fx + "/o1/tasks/clamp.s01/repo/clamp.py").read()
    chk(s.count("raise NotImplementedError") == 2 and "return s.rjust" in s and "def window(xs, n):" in s and "Fix it" not in open(fx + "/o1/tasks/clamp.s01/instruction.md").read(), "reescrita: %s" % s)
    d = filecmp.dircmp(fx + "/o1/tasks", fx + "/o2/tasks")
    same = sorted(os.listdir(fx + "/o2/tasks")) == sorted(n for n in names)
    for n in names:
        for sub in ("repo/clamp.py", "instruction.md"):
            same = same and open("%s/o1/tasks/%s/%s" % (fx, n, sub)).read() == open("%s/o2/tasks/%s/%s" % (fx, n, sub)).read()
    chk(same, "a mesma semente deu tarefas diferentes")
    out = open(fx + "/f1.out").read()
    chk("(gate family" in out and "net" not in out.split("forge:")[0], "familia do portao avisada, origem com setup.py de fora: %s" % out[-400:])
    m1 = json.load(open(fx + "/o1/tasks/clamp.m01/forge.json")); s1 = json.load(open(fx + "/o1/tasks/clamp.s01/forge.json"))
    chk(rr == 0 and (m1["runs"], m1["solve_rate"], m1["difficulty"]) == (2, 0.5, "medium") and s1["difficulty"] == "unsolved", "--rate: %s %s" % (m1, s1))
except Exception as e:
    bad.append("excecao %r" % e)
print("codebench forge: %s" % ("ok (6 mutantes com 4 operadores ou mais e um combinado, 1 reescrita, verify passa em todas, pedido sem o conserto, mesma semente = mesmas tarefas, --rate)" if not bad else "FALHOU " + "; ".join(bad)))
sys.exit(1 if bad else 0)
EOP
if [ -n "$(ls "$FT" | grep '^cbf_')" ]; then echo "codebench forge: FALHOU (sobrou pasta temporaria)"; fail=1; fi
