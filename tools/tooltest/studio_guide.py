# O teste de studio_guide.sh. Uso: python3 -I studio_guide.py KATANA PASTA GUIA [--static]
import json, os, re, select, subprocess, sys, time

K, T, G, STATIC = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:] == ["--static"]
WORK = os.path.join(T, "work")
N = F = 0
LABELS = ("When:", "Not:", "Back:", "Time:", "Error:", "Limit:")
TOOLISH = re.compile(r"\b(?:Studio[A-Z][A-Za-z]*|Game[A-Z][A-Za-z]*|Render|Studio)\b")


def check(name, ok, seen=""):
    global N, F
    N += 1
    if not ok:
        F += 1
        print(f"FAIL {name}: {str(seen)[:700]}")


class Mcp:
    def __init__(self, env=None):
        self.p = subprocess.Popen([K, "mcp", "serve", "--studio", "--wait", "0"], cwd=WORK, env={**os.environ, **(env or {})}, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        self.n, self.buf = 0, b""
        self.hello = self.ask("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}})["result"]

    def ask(self, method, params=None, limit=1200):
        self.n += 1
        self.p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params or {}}).encode() + b"\n")
        self.p.stdin.flush()
        end = time.time() + limit
        while time.time() < end:
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                m = json.loads(line)
                if m.get("id") == self.n and "method" not in m:
                    return m
            if select.select([self.p.stdout], [], [], 1)[0]:
                b = os.read(self.p.stdout.fileno(), 1 << 20)
                if not b:
                    break
                self.buf += b
        return {"error": {"code": 0, "message": "no answer"}}

    def call(self, tool, args):
        r = self.ask("tools/call", {"name": tool, "arguments": args}).get("result", {"content": [{"type": "text", "text": "error: refused"}], "isError": True})
        return "\n".join(c["text"] for c in r["content"] if c["type"] == "text"), r.get("isError") is True

    def close(self):
        self.p.stdin.close()
        self.p.wait(20)


def cli(*args, env=None, cwd=WORK):
    p = subprocess.run([K, *args], cwd=cwd, env={**os.environ, **(env or {})}, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    return p.stdout, p.returncode, p.stderr


# ---- o que o binario tem ----
s = Mcp()
schema = {t["name"]: t["inputSchema"] for t in s.ask("tools/list")["result"]["tools"]}
desc = {t["name"]: t["description"] for t in s.ask("tools/list")["result"]["tools"]}
tools = set(schema) - {"StudioGuide"}
check("StudioGuide is a tool", "StudioGuide" in schema, sorted(schema))

# ---- o que o guia tem ----
pages = {}
for d, _, fs in os.walk(G):
    for f in fs:
        t = open(os.path.join(d, f), encoding="utf-8").read()
        m = re.match(r"---\n(.*?)\n---\n", t, re.S)
        head = dict(l.split(":", 1) for l in m.group(1).split("\n")) if m else {}
        pages[os.path.relpath(os.path.join(d, f), G)[:-3]] = ({k: v.strip() for k, v in head.items()}, t[m.end():] if m else t)
tpages = {k[6:]: v for k, v in pages.items() if k.startswith("tools/")}
recipes = {k[8:]: v for k, v in pages.items() if k.startswith("recipes/")}
for n in sorted(tools - set(tpages)):
    check("a page for every tool", False, f"{n} is registered and has no data/guide/tools/{n}.md (docs/studio/guide.md says how to write it)")
for n in sorted(set(tpages) - tools):
    check("a tool for every page", False, f"data/guide/tools/{n}.md: no such tool in this katana")
groups = [g.strip() for g in pages["index"][0]["groups"].split(",")]


def value_ok(v, sc, where):
    kind = {"string": str, "integer": int, "number": (int, float), "boolean": bool, "array": list, "object": dict}.get(sc.get("type"))
    if kind and (not isinstance(v, kind) or (isinstance(v, bool) and sc["type"] != "boolean")):
        return f"{where}: {v!r} is not {sc['type']}"
    if "enum" in sc and v not in sc["enum"]:
        return f"{where}: {v!r} is not one of {sc['enum']}"
    return ""


runs, ncalls = [], 0
for name, (head, body) in sorted(pages.items()):
    tool = name[6:] if name.startswith("tools/") else None
    own = set(schema.get(tool, {}).get("properties", {}))
    cited = set(TOOLISH.findall(body)) | set(TOOLISH.findall(" ".join(head.values())))
    check(f"{name}: cites tools that exist", cited <= set(schema), cited - set(schema))
    ran = set()
    for l in body.split("\n"):
        m = re.match(r"(>>?) (\w+) (\{.*\})$", l)
        if l.startswith(">"):
            check(f"{name}: a call is `> Tool {{json}}`", m, l)
        if not m or m.group(2) not in schema:
            continue
        ncalls += 1
        try:
            a = json.loads(m.group(3))
        except ValueError as e:
            check(f"{name}: valid JSON", False, f"{e}: {l}")
            continue
        sc = schema[m.group(2)]
        extra = set(a) - set(sc["properties"])
        check(f"{name}: parameters that exist", not extra or m.group(1) == ">>", (extra, l))      # os de fora do esquema so com a prova de rodar
        check(f"{name}: required parameters", set(sc.get("required", [])) <= set(a), l)
        for k in set(a) & set(sc["properties"]):
            e = value_ok(a[k], sc["properties"][k], k)
            check(f"{name}: values", not e, (e, l))
        if m.group(1) == ">>":
            runs.append((name, m.group(2), a))
            ran |= set(a)
    for l in body.split("\n"):
        if l.startswith(">"):
            continue
        near = own | {p for t in TOOLISH.findall(l if tool else body) if t in schema for p in schema[t]["properties"]}
        for w in re.findall(r"`([a-z_]+)`", l):
            check(f"{name}: `{w}` is a parameter", w in near, l)
        for w in re.findall(r"\b([a-z_]+)=(?=true|false|[\"0-9])", l):
            every = {p for x in schema.values() for p in x["properties"]} | {"skill", "args"}
            check(f"{name}: {w}= is a parameter", w in every, l)
        if l.startswith("More keys:"):
            for w in re.sub(r"\([^)]*\)", "", l[10:]).strip(" .").split(","):
                check(f"{name}: more key {w.strip()} is in an example that runs", w.strip() in ran, l)
    if tool:
        check(f"{name}: for, group", head.get("for") and head.get("group") in groups, head)
        check(f"{name}: every label", all(any(l.startswith(x) for l in body.split("\n")) for x in LABELS) and re.search(r"^>>? " + tool + " ", body, re.M), body[:200])
        check(f"{name}: short", len(body) < 3000, len(body))
    elif name.startswith("recipes/"):
        check(f"{name}: title, for, ask, needs", all(head.get(x) for x in ("title", "for", "ask", "needs")), head)
        check(f"{name}: needs exist", {x.strip() for x in head.get("needs", "").split(",")} <= set(schema), head)
        check(f"{name}: short", len(body) < 3500, len(body))

# as chamadas citadas nas descricoes e nas skills tambem existem: Ferramenta(chave=...)
texts = {f"description of {n}": d for n, d in desc.items()}
for sk in ("studio", "real-city", "game-project"):
    texts["skill " + sk] = cli("tool", "Skill", json.dumps({"skill": sk}))[0]
for where, t in texts.items():
    for m in re.finditer(r"\b(Studio\w*|Game[A-Z]\w*|Render)\(((?:[^()\"]|\"[^\"]*\"|\([^()]*\))*)\)", t):
        if m.group(1) not in schema:
            check(f"{where}: tool that exists", False, m.group(0))
            continue
        bare = re.sub(r"\"[^\"]*\"|\{[^{}]*\}|\[[^\[\]]*\]", "", m.group(2))
        keys = set(re.findall(r"(\w+)=", bare))
        check(f"{where}: parameters that exist", keys <= set(schema[m.group(1)]["properties"]), m.group(0))

# ---- as tres saidas da mesma fonte ----
about = s.hello["instructions"]
check("instructions: short and with the way in", 400 < len(about) < 2600 and "StudioGuide" in about and "StudioTaskStatus" in about, (len(about), about))
check("capabilities", {"tools", "resources", "prompts"} <= set(s.hello["capabilities"]), s.hello["capabilities"])
idx, bad = s.call("StudioGuide", {})
check("index: every recipe and tool", not bad and all(f"`{r}`" in idx for r in recipes) and all(f"- {t}: " in idx for t in tools), idx)
for n in sorted(tpages) + sorted(recipes):
    t, bad = s.call("StudioGuide", {"topic": n})
    check(f"StudioGuide {n}", not bad and t.startswith("# ") and ("\n   " in t), t)
for want, top in (("faça um taco de beisebol e exporte para o FiveM", ("object", "StudioMake", "fivem", "StudioFivem")), ("quero um jogo medieval com missões", ("game", "medieval", "GameProject")), ("um carro preto com chamas", ("car", "StudioVehicle")), ("transforme minha foto em 3D", ("StudioMake", "object"))):
    t, bad = s.call("StudioGuide", {"topic": want})
    got = re.findall(r"^- `(\w+)`", t, re.M)
    check(f"StudioGuide in words: {want}", not bad and got and got[0] in top, t)
t, bad = s.call("StudioGuide", {"topic": "zzz qqq"})
check("StudioGuide: unknown topic", bad and "`object`" in t, t)
res = s.ask("resources/list")["result"]["resources"]
check("resources: index and every topic", {r["uri"] for r in res} == {"katana://guide"} | {f"katana://guide/{n}" for n in {**tpages, **recipes}}, res)
r = s.ask("resources/read", {"uri": "katana://guide/car"})
check("resources: read", r["result"]["contents"][0]["text"] == s.call("StudioGuide", {"topic": "car"})[0], r)
check("resources: read the index", s.ask("resources/read", {"uri": "katana://guide"})["result"]["contents"][0]["text"] == idx)
check("resources: not found", s.ask("resources/read", {"uri": "katana://guide/nope"}).get("error", {}).get("code") == -32002)
check("resources: templates", s.ask("resources/templates/list")["result"] == {"resourceTemplates": []})
pr = s.ask("prompts/list")["result"]["prompts"]
check("prompts: the recipes", {p["name"] for p in pr} == set(recipes), pr)
r = s.ask("prompts/get", {"name": "object", "arguments": {"request": "um taco azul"}})
check("prompts: get", "um taco azul" in r["result"]["messages"][0]["content"]["text"] and "StudioMake" in r["result"]["messages"][0]["content"]["text"], r)
check("prompts: unknown", s.ask("prompts/get", {"name": "StudioMake"}).get("error", {}).get("code") == -32602)
META = {"_meta": {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientInfo": {"name": "t", "version": "1"}, "io.modelcontextprotocol/clientCapabilities": {}}}
r = s.ask("resources/list", META)["result"]
check("2026-07-28: resources", r["resultType"] == "complete" and "ttlMs" in r and r["cacheScope"] == "private", list(r))
check("2026-07-28: not found", s.ask("resources/read", {"uri": "katana://x", **META}).get("error", {}).get("code") == -32602)

sk = cli("tool", "Skill", json.dumps({"skill": "studio-guide"}))[0]
check("skill: short index", 500 < len(sk) < 4500 and "`object`" in sk and "StudioTask" not in sk and "StudioGuide" not in sk, (len(sk), sk))
sk = cli("tool", "Skill", json.dumps({"skill": "studio-guide", "args": "StudioMake"}))[0]
check("skill: a topic, in the way the local model writes", 'StudioMake(request="taco de beisebol")' in sk and "\n   StudioMake {" not in sk, sk)
t, rc, _ = cli("studio", "guide", "StudioMake")
check("terminal: a topic", rc == 0 and "katana tool StudioMake '{\"request\"" in t, t)
check("terminal: unknown", cli("studio", "guide", "zzz")[1] == 1)
A = os.path.join(WORK, "a")
os.makedirs(A)
open(os.path.join(A, "AGENTS.md"), "w").write("# Mine\nkeep this\n")
for _ in range(2):
    cli("studio", "guide", "--write", "a")
t = open(os.path.join(A, "AGENTS.md")).read()
check("AGENTS.md: once, and the user's text stays", t.startswith("# Mine\nkeep this\n") and t.count("katana studio guide: begin") == 1 and "StudioMake" in t, t[:300])
open(os.path.join(A, "AGENTS.md"), "a").write("after\n")
cli("studio", "guide", "--write", "a")
check("AGENTS.md: text after the block stays", open(os.path.join(A, "AGENTS.md")).read() == t + "after\n")

# ---- modulo desligado some do guia inteiro ----
mods = [l.split()[0] for l in cli("module", "list")[0].split("\n") if re.match(r"\s*(studio_\w+|render|trellis|body)\s", l)]
check("modules", len(mods) > 15, mods)
for m in mods:
    env = {"KATANA_MODULES": "-" + m}
    have = {t for t in tools if f"- {t}: " in cli("studio", "guide", env=env)[0]}
    allt = cli("studio", "guide", "all", env=env)[0]
    left = {n for n in tpages if n not in have} & set(TOOLISH.findall(allt))
    show = cli("module", "show", m)[0]
    gone = {t for t in tools if re.search(rf"\b{t}\b", show)}
    check(f"{m} off: its tools are out of the index", not gone & have, gone & have)
    check(f"{m} off: nothing cites them", not left, left)

# ---- os exemplos marcados com >>: um pode depender de outro; repete enquanto algum passa ----
if not STATIC:
    print(f"running {len(runs)} examples", flush=True)
    s.call("GameProject", {"op": "new", "title": "Teste", "language": "pt"})
    last = {}
    while runs:
        rest = []
        for name, tool, a in runs:
            t0 = time.time()
            t, bad = s.call(tool, a)
            o = a.get("out")
            if bad or "not available:" in t or (o and not os.path.exists(os.path.join(WORK, o))):
                rest.append((name, tool, a))
                last[json.dumps(a)] = t
            else:
                N += 1
                print(f"ok   {time.time() - t0:6.1f} s  {tool} {json.dumps(a, ensure_ascii=False)[:110]}", flush=True)
        if len(rest) == len(runs):
            break
        runs = rest
    else:
        rest = []
    for name, tool, a in rest:
        check(f"{name}: the example runs", False, (tool, a, last[json.dumps(a)]))
s.close()
print(f"studio_guide: {N - F} of {N} ({ncalls} calls in the guide)")
sys.exit(F != 0)
