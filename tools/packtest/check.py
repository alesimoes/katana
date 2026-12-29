# Confere um katana instalado ou empacotado, de uma pasta vazia, com HOME falso e sem modelo: as ferramentas acham os dados ao lado do
# programa, um objeto do estudio sai pronto, o setup prepara a pasta e registra o MCP nos clientes, e a remocao devolve os arquivos.
# Uso: python3 -I check.py [--pull] PROGRAMA [ARGS...]      (AppImage: check.py X.AppImage cli). --pull baixa o menor item do catalogo (300 MB)
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading

args = sys.argv[1:]
pull = "--pull" in args
K = [a for a in args if a != "--pull"]
K[0] = os.path.abspath(K[0])
WIN = os.name == "nt"
T = tempfile.mkdtemp(prefix="katana pack ")
H = os.path.join(T, "home ção")
E = {k: v for k, v in os.environ.items() if not k.upper().startswith("KATANA_") and k.upper() not in ("CLAUDE_CONFIG_DIR", "CODEX_HOME", "XDG_CONFIG_HOME")}
E.update(HOME=H, USERPROFILE=H, APPDATA=os.path.join(H, "AppData", "Roaming"), LOCALAPPDATA=os.path.join(H, "AppData", "Local"), KATANA_LOG=os.path.join(T, "log"), PYTHONUTF8="1")
desk = os.path.join(H, "AppData", "Roaming", "Claude") if WIN else os.path.join(H, ".config", "Claude")
empty = os.path.join(T, "empty")
os.makedirs(empty)
n = bad = 0


def ok(name, cond, seen=""):
    global n, bad
    n += 1
    bad += not cond
    print(("ok      " if cond else "FAILED  ") + name + ("" if cond else "\n" + "\n".join("        " + x for x in str(seen)[-3000:].splitlines())), flush=True)


def run(*a, limit=300, cwd=None, env=None):
    try:
        p = subprocess.run([*K, *a], cwd=cwd or empty, env=env or E, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=limit)
        return p.returncode, p.stdout.decode("utf-8", "replace")
    except subprocess.TimeoutExpired as e:
        return -1, "timeout\n" + (e.stdout or b"").decode("utf-8", "replace")


def tool(name, js, want):
    rc, o = run("tool", name, json.dumps(js))
    ok(f"{name} finds its data", want in o, f"exit {rc}\n{o}")


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(text.encode())


def get(path):
    return open(path, "rb").read().decode()


# ---- o programa fora do repositorio
rc, o = run("--help")
ok("--help", rc == 0 and "katana setup" in o, o)
rc, o = run("version")
ok("version", rc == 0 and "katana" in o, o)
rc, o = run("setup-selftest")
ok("setup-selftest", rc == 0, o)
tool("AlgorithmRef", {"query": "binary search", "language": "python"}, "def ")
tool("LanguageGuide", {"language": "rust"}, "Rust guide")
tool("AuthRef", {}, "jwt")
tool("NetDefense", {"op": "attack", "query": "syn-flood"}, "SYN flood")
rc, o = run("game", "engines")
ok("the engine plugins came along", "godot" in o and "unreal" in o, o)
rc, o = run("studio", "make-object", "taco de beisebol azul", limit=900)
glb = os.path.join(empty, "objects", "taco_de_beisebol", "taco_de_beisebol.glb")
ok("studio make-object, without a model", rc == 0 and "studio make-object: ok" in o and os.path.isfile(glb) and open(glb, "rb").read(4) == b"glTF", o)

# ---- setup: clientes de mentira, com configuracao que nao pode mudar
C = os.path.join(H, ".claude.json")
D = os.path.join(desk, "claude_desktop_config.json")
X = os.path.join(H, ".codex", "config.toml")
R = os.path.join(H, ".grok", "config.toml")
G = os.path.join(H, ".gemini", "settings.json")
was = {
    C: '{"numStartups": 12345678901234567890, "x": 0.1000, "mcpServers": {"mine": {"type": "stdio", "command": "a", "args": ["}"]}}, "projects": {"/p": {"mcpServers": {}}}}',
    D: '{\n  "globalShortcut": "ção"\n}\n',
    X: 'model = "m"\n\n[mcp_servers.other]\ncommand = "b"\n\n[tui]\nnotifications = true\n',
    G: "{\n  // note of mine\n  \"theme\": \"x\"\n}\n",
}
for p, t in was.items():
    put(p, t)
os.makedirs(os.path.dirname(R))
if not WIN:
    os.chmod(C, 0o600)
work = os.path.join(H, "katana-studio")
S = ("setup", "--studio", "--mcp", "--no-models", "--yes")
rc, o = run(*S)
print(o)
ok("setup: a file with comments is refused, and said so", rc == 1 and get(G) == was[G] and "NOT changed" in o, o)
put(G, '{"theme": "x"}')
was[G] = '{"theme": "x"}'
rc, o = run(*S)
ok("setup --studio --mcp", rc == 0 and o.count("already registered") == 4 and "registered: " + G.replace("\\", "/") in o, o)
ok("studio folder and guide", os.path.isfile(os.path.join(work, "AGENTS.md")) and "StudioMake" in get(os.path.join(work, "AGENTS.md")) or "make-object" in get(os.path.join(work, "AGENTS.md")), os.listdir(H))
ok("diagnosis says what is missing", "Diagnosis" in o and "picture model" in o and "missing" in o, o)
ent = {p: json.loads(get(p))["mcpServers"]["katana-studio"] for p in (C, D, G)}
try:
    import tomllib
    for p in (X, R):
        ent[p] = tomllib.loads(get(p))["mcp_servers"]["katana-studio"]
    ok("codex keeps the rest", tomllib.loads(get(X))["tui"] == {"notifications": True} and get(X).startswith(was[X]), get(X))
except ImportError:
    ok("codex keeps the rest", get(X).startswith(was[X]) and "[mcp_servers.katana-studio]" in get(R), get(X))
ok("claude code keeps the rest", get(C).startswith('{"numStartups": 12345678901234567890, "x": 0.1000, "mcpServers": {') and '"mine": {"type": "stdio", "command": "a", "args": ["}"]}}, "projects"' in get(C), get(C))
bk = [f for f in os.listdir(H) if f.startswith(".claude.json.katana-")]
ok("backup of the old file", len(bk) == 1 and get(os.path.join(H, bk[0])) == was[C], bk)
if not WIN:
    ok("the mode of the file stays 0600", all(os.stat(os.path.join(H, f)).st_mode & 0o777 == 0o600 for f in (bk[0], ".claude.json")))


def talk(e):      # abre o servidor como o cliente abriria e pergunta as ferramentas e uma pagina do guia
    p = subprocess.Popen([e["command"], *e["args"]], cwd=T, env=E, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    t = threading.Timer(90, p.kill)
    t.start()
    for i, (m, a) in enumerate([("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}}), ("notifications/initialized", None), ("tools/list", {}), ("tools/call", {"name": "StudioGuide", "arguments": {}})]):
        p.stdin.write(json.dumps({"jsonrpc": "2.0", "method": m, **({"id": i, "params": a} if a is not None else {})}).encode() + b"\n")
    p.stdin.flush()
    got = {}
    for line in p.stdout:
        m = json.loads(line)
        if "id" in m and "method" not in m:
            got[m["id"]] = m
        if 3 in got and 2 in got:
            break
    p.stdin.close()
    p.wait(60)
    t.cancel()
    return got


for p, e in ent.items():
    g = talk(e)
    names = [t["name"] for t in g.get(2, {}).get("result", {}).get("tools", [])]
    ok(f"the entry of {os.path.relpath(p, H)} starts the server", "StudioMake" in names and "Bash" not in names and "Studio" in json.dumps(g.get(3, {}).get("result", {})), [e, names, str(g)[:500]])
rc, o = run("setup", "--check")
ok("setup --check", "MCP server" in o and "Codex" in o and "Claude Code" in o, o)

# ---- um item pequeno do catalogo, numa pasta escolhida; interrompido e continuado
if pull:
    M = os.path.join(T, "models here")
    dst = os.path.join(M, "embeddinggemma-2", "embeddinggemma-2-q8_0.gguf")
    rc, o = run("setup", M, "--studio", "--yes", "--only", "embeddinggemma-2", limit=1800)
    ok("setup downloads the item and checks it", rc == 0 and os.path.isfile(dst) and "ok: embeddinggemma-2" in o, o)
    if os.path.isfile(dst):
        os.rename(dst, dst + ".part")
        with open(dst + ".part", "r+b") as f:
            f.truncate(290000000)
        rc, o = run("setup", M, "--studio", "--yes", "--only", "embeddinggemma-2", limit=1800)
        ok("setup resumes a download that stopped", rc == 0 and os.path.isfile(dst) and "partial (resumes)" in o, o)
    ok("the chosen folder is remembered", "models=" in get(os.path.join(H, ".katana", "katana.cfg")) and "installed" in "".join(x for x in run("catalog")[1].splitlines() if x.startswith("embeddinggemma")), get(os.path.join(H, ".katana", "katana.cfg")))

# ---- remocao
other = '{"mcpServers": {"katana-studio": {"command": "/another/katana"}}}'
put(G, other)
rc, o = run("setup", "--remove-mcp")
ok("remove: exit code", rc == 0, o)
ok("remove: claude code back to the original, byte for byte", get(C) == was[C], get(C))
ok("remove: codex back to the original", get(X).rstrip() == was[X].rstrip(), get(X))
ok("remove: claude desktop without the entry", json.loads(get(D)) == {"globalShortcut": "ção", "mcpServers": {}}, get(D))
ok("remove: an entry of another katana stays", get(G) == other, get(G))
shutil.rmtree(T, ignore_errors=True)
print(f"{n - bad} of {n} passed")
sys.exit(bad != 0)
