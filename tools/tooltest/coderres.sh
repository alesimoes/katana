#!/bin/sh
# Testa sem modelo a resolucao de callers/callees/impact por escopo e import, as chaves de texto (coder flow) e a base de
# padroes (coder kb): sh tools/tooltest/coderres.sh /caminho/do/katana
# Pasta temporaria (em $TMPDIR) que cria e apaga. Uma linha por checagem; FAILED n ou OK n checks no fim.
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
HERE=$(cd "$(dirname "$0")" && pwd)
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
T=$(mktemp -d) || exit 2
HOME=$T/home; export HOME; mkdir -p "$HOME"
export KATANA_LOG="$T/log"
export KATANA_KB_DIR="$HERE/../../data/coder/kb"
trap 'rm -rf "$T"' EXIT
N=0; BAD=0
out=
ok()   { N=$((N+1)); echo "ok   $1"; }
fail() { N=$((N+1)); BAD=$((BAD+1)); echo "FAIL $1"; echo "     got: $(printf '%s' "$out" | head -c 900 | tr '\n' '|')"; }
has()  { case "$out" in *"$2"*) ok "$1";; *) fail "$1 (missing: $2)";; esac; }
hasnt(){ case "$out" in *"$2"*) fail "$1 (unexpected: $2)";; *) ok "$1";; esac; }
run()  { out=$("$K" coder "$@" 2>/dev/null); }

P=$T/proj; mkdir -p "$P/pkg" "$P/c" "$P/web"; cd "$P" || exit 2
: > pkg/__init__.py
cat > pkg/alpha.py <<'XX'
def load(path):
    return path

class Reader:
    def parse(self, x):
        return self.check(x)

    def check(self, x):
        return x
XX
cat > pkg/beta.py <<'XX'
def load(path):
    return None

class Writer:
    def check(self, x):
        return x
XX
cat > pkg/use_a.py <<'XX'
from pkg.alpha import load

def run_a():
    return load("a")
XX
cat > pkg/use_b.py <<'XX'
import pkg.beta as beta

def run_b():
    return beta.load("b")

def outer():
    def helper():
        return 1
    return helper()
XX
cat > pkg/other.py <<'XX'
import json

def helper():
    return 2

def run_json(s):
    return json.load(s)
XX
cat > c/one.c <<'XX'
#include "one.h"
static int step(int v) { return v + 1; }
int one_run(int v) { return step(v); }
XX
cat > c/one.h <<'XX'
int one_run(int v);
XX
cat > c/two.c <<'XX'
#include "one.h"
static int step(int v) { return v + 2; }
int two_run(int v) { return step(v) + one_run(v); }
XX
cat > web/bus.js <<'XX'
export function send(ws) {
  ws.send(JSON.stringify({ type: "register_peer" }));
  emitter.emit("session_opened", 1);
  const k = process.env.KATANA_TEST_KEY;
  fetch("/api/peers");
}
XX
cat > web/srv.js <<'XX'
export function handle(msg) {
  switch (msg.type) {
    case "register_peer": return 1;
  }
}
emitter.on("session_opened", function onOpen() {});
app.get("/api/peers", handle);
XX

run index "$P"; has "index runs" ""

run callers load --in pkg/alpha.py
has "py: importer of alpha calls alpha.load" "use_a.py:4"
hasnt "py: beta.load() is not a caller of alpha.load" "use_b.py"
hasnt "py: json.load() is not a caller" "other.py"
run callers load --in pkg/beta.py
has "py: module alias qualifier resolves to beta" "use_b.py:4"
hasnt "py: from alpha import is not beta" "use_a.py"
run callers load
has "py: unfiltered lists the target" "-> pkg/alpha.py:1"
has "py: external qualifier explained" "imported from outside the indexed set"
run callers check --in pkg/alpha.py
has "py: self.check stays in the caller's class" "alpha.py:6"
has "py: own class rule" "method of the caller's own class"
run callers check --in pkg/beta.py
hasnt "py: self.check of Reader is not Writer.check" "alpha.py:6"
run callers helper
has "py: nested function wins over other file" "-> pkg/use_b.py"

run callers step --in c/one.c
has "c: static call stays in its file" "c/one.c:3"
hasnt "c: static of one.c not called by two.c" "two.c"
run callers one_run
has "c: include links the header to the definition" "c/two.c:3"
has "c: target is the definition" "-> c/one.c:3"
run callees two_run
has "c: callees picks the file-local static" "c/two.c:2"
hasnt "c: callees does not pick the other static" "-> c/one.c:2"
run impact step --in c/one.c
has "impact follows the resolved definition" "one_run"
has "impact reaches the next level" "two_run"
run impact step --in c/two.c
has "impact of the other static" "two_run"
hasnt "impact of the other static does not reach one_run" "c/one.c"

out=$("$K" tool Symbols '{"action":"callers","name":"load","file":"pkg/beta.py"}' 2>/dev/null)
has "Symbols: file restricts to that definition" "use_b.py:4"
hasnt "Symbols: file drops other callers" "use_a.py"

run flow register_peer
has "flow: message type producer" "web/bus.js"
has "flow: message type consumer" "web/srv.js"
run flow session_opened
has "flow: event link" "web/srv.js"
run flow /api/peers
has "flow: route link" "web/srv.js"
run flow KATANA_TEST_KEY
has "flow: env read found" "web/bus.js"
run flow --links
has "flow: file pair summary" "web/bus.js"
has "flow: file pair summary names the key" "register_peer"
run flow no_such_key_zz
has "flow: unknown key is NOT FOUND" "NOT FOUND"

run kb check
has "kb: check passes" "result: 0 error(s)"
run kb stats
has "kb: stats" "files:"
run kb lookup inventory
has "kb: lookup finds a concept" "lookup 'inventory'"
hasnt "kb: lookup has a match" "(no match)"
run kb lookup zzqqxx
has "kb: unknown term" "(no match)"
run kb expand "refund the order"
has "kb: expand names the operation" "REFUND"

if [ "$BAD" -gt 0 ]; then echo "FAILED $BAD of $N"; exit 1; fi
echo "OK $N checks"
