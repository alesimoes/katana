# Cliente MCP do teste mcp_studio.sh: fala com `katana mcp serve --studio` por stdio e por HTTP. Uso: python3 -I mcp_studio.py KATANA PASTA
import base64, http.client, json, os, re, select, stat, subprocess, sys, time

K, T = sys.argv[1], sys.argv[2]
WORK = os.path.join(T, "work")
N = F = 0


def check(name, ok, seen=""):
    global N, F
    N += 1
    if not ok:
        F += 1
        print(f"FAIL {name}: {str(seen)[:600]}")


def text(r):
    return "\n".join(c["text"] for c in r.get("result", {}).get("content", []) if c["type"] == "text")


def error(r):
    return r.get("result", {}).get("isError") is True


META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientInfo": {"name": "t", "version": "1"}, "io.modelcontextprotocol/clientCapabilities": {}}


class Stdio:
    def __init__(self, *args, cwd=WORK, hello=True):
        self.p = subprocess.Popen([K, "mcp", "serve", *args], cwd=cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        self.n, self.buf, self.notes = 0, b"", []
        if hello:
            self.hello = self.ask("initialize", {"protocolVersion": "2025-11-25", "capabilities": {"roots": {}}, "clientInfo": {"name": "t", "version": "1"}})
            self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})

    def send(self, m):
        self.p.stdin.write(json.dumps(m).encode() + b"\n")
        self.p.stdin.flush()

    def post(self, method, params=None):
        self.n += 1
        self.send({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params or {}})
        return self.n

    def wait(self, i, limit=300):
        end = time.time() + limit
        while time.time() < end:
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                m = json.loads(line)
                if m.get("id") == i and "method" not in m:
                    return m
                self.notes.append(m)
            if select.select([self.p.stdout], [], [], 1)[0]:
                b = os.read(self.p.stdout.fileno(), 1 << 20)
                if not b:
                    return {"closed": True}
                self.buf += b
        return {"timeout": True}

    def ask(self, method, params=None, limit=300):
        return self.wait(self.post(method, params), limit)

    def call(self, tool, args, **more):
        return self.ask("tools/call", {"name": tool, "arguments": args, **more})

    def close(self):
        self.p.stdin.close()
        try:
            return self.p.wait(15)
        except subprocess.TimeoutExpired:
            self.p.kill()
            return None


def workers():      # processos deste teste que ainda rodam uma chamada; o vigia (__reap) vive enquanto o servidor vive
    n = 0
    for p in os.listdir("/proc"):
        try:
            if p.isdigit() and os.readlink(f"/proc/{p}/cwd").startswith(WORK):
                c = open(f"/proc/{p}/cmdline", "rb").read()
                n += b"serve" not in c and b"__reap" not in c
        except OSError:
            pass
    return n


def arrays_ok(s):      # clientes recusam um array sem items
    if isinstance(s, dict):
        return not (s.get("type") == "array" and "items" not in s) and all(arrays_ok(v) for v in s.values())
    return all(arrays_ok(v) for v in s) if isinstance(s, list) else True


def picture_ok(r):
    pics = [c for c in r["result"]["content"] if c["type"] == "image"]
    raw = base64.b64decode(pics[0]["data"], validate=True) if pics else b""
    if raw:
        open(os.path.join(T, "seen.jpg"), "wb").write(raw)
    return bool(pics) and pics[0]["mimeType"] == "image/jpeg" and raw[:3] == b"\xff\xd8\xff" and raw[-2:] == b"\xff\xd9"


# ---- stdio ----
s = Stdio("--studio")
check("initialize", s.hello["result"]["protocolVersion"] == "2025-11-25" and s.hello["result"]["serverInfo"]["name"] == "katana-studio", s.hello)
check("instructions", "StudioTaskStatus" in s.hello["result"]["instructions"], s.hello)
tools = {t["name"]: t for t in s.ask("tools/list")["result"]["tools"]}
want = "Studio StudioMake StudioVehicle StudioHorse StudioCity StudioWorld StudioCharacter StudioRender StudioFinish StudioFivem StudioSound StudioMotion GameProject GameThing GameChapter GameMission StudioTaskStart StudioTaskStatus StudioTaskCancel"
check("every studio tool", all(t in tools for t in want.split()), sorted(tools))
check("only the studio", not {"Read", "Write", "Bash", "Grep"} & set(tools), sorted(tools))
bad = [n for n, t in tools.items() if len(t["description"]) < 60 or t["inputSchema"]["type"] != "object" or not arrays_ok(t["inputSchema"]) or not set(t["inputSchema"].get("required", [])) <= set(t["inputSchema"]["properties"])]
check("schemas", not bad, bad)
check("no roots asked", not any(m.get("method") == "roots/list" for m in s.notes), s.notes)
check("files are not served", "error" in s.call("Read", {"file_path": "a"}))

r = s.call("StudioMake", {"request": "taco de beisebol"}, _meta={"progressToken": "p1"})
check("bat", not error(r) and "studio make-object: ok" in text(r), r if "error" in r else text(r))
check("bat: file", os.path.exists(os.path.join(WORK, "objects/taco_de_beisebol/taco_de_beisebol.glb")))
check("bat: picture", picture_ok(r), text(r))
pr = [m["params"] for m in s.notes if m.get("method") == "notifications/progress"]
check("bat: progress", pr and all(p["progressToken"] == "p1" and p["message"] for p in pr) and all(a["progress"] < b["progress"] for a, b in zip(pr, pr[1:])), pr)
r = s.call("StudioMake", {"request": "taco de beisebol"})
check("bat again: old picture", not error(r) and picture_ok(r), text(r))

os.symlink(os.path.join(T, "outside"), os.path.join(WORK, "link"))
GLB = "objects/taco_de_beisebol/taco_de_beisebol.glb"
for name, tool, args in [
    ("absolute", "StudioRender", {"file": GLB, "out": "/tmp/x.png"}),
    ("up", "StudioRender", {"file": GLB, "out": "../outside/x.png"}),
    ("link", "StudioRender", {"file": GLB, "out": "link/x.png"}),
    ("home", "StudioRender", {"file": "~/x.glb", "out": "x.png"}),
    ("read", "StudioModel", {"op": "check", "file": "/etc/passwd"}),
    ("nested", "StudioWorld", {"kind": "farm", "out": "w.glb", "models": {"tree": ["../outside/t.glb"]}}),
    ("list in text", "StudioCity", {"map": "a.osm", "relief": "a.hgt, /etc/hosts", "out": "c.glb"}),
    ("object as text", "StudioMechanics", {"kind": "level", "game": json.dumps({"file": "/etc/passwd"}), "out": "l.json"}),
    ("@file", "StudioMechanics", {"kind": "project", "game": "@/etc/passwd", "out": "g"}),
    ("name", "StudioMake", {"request": "taco", "name": "../../outside/x"}),
    ("key out of the schema", "StudioWorld", {"kind": "farm", "out": "w.glb", "extra": "/etc/passwd"}),
    ("through a task", "StudioTaskStart", {"tool": "StudioRender", "arguments": {"file": "/etc/passwd", "out": "x.png"}}),
]:
    r = s.call(tool, args)
    check("outside: " + name, error(r) and "outside the folder" in text(r), r)
check("outside: nothing written", not os.listdir(os.path.join(T, "outside")))
r = s.call("StudioRender", {"file": GLB, "out": os.path.join(WORK, "abs.png")})
check("absolute path inside", not error(r) and picture_ok(r), text(r))

r = s.call("StudioTaskStart", {"tool": "StudioMake", "arguments": {"request": "taco de beisebol azul"}})
m = re.search(r"task (t\d+)", text(r))
check("task: start", m and not error(r) and "not finished" in text(r), r)
t = m.group(1) if m else "t0"
check("task: listed", t in text(s.call("StudioTaskStatus", {})))
r = s.call("StudioTaskStatus", {"task": t, "wait": 0})
check("task: running", "running" in text(r) or "waiting" in text(r), text(r))
for _ in range(20):
    r = s.call("StudioTaskStatus", {"task": t})
    if "not finished" not in text(r):
        break
check("task: result", "studio make-object: ok" in text(r) and picture_ok(r), text(r))
check("task: result again", "studio make-object: ok" in text(s.call("StudioTaskStatus", {"task": t})))
t = re.search(r"task (t\d+)", text(s.call("StudioTaskStart", {"tool": "StudioMake", "arguments": {"request": "taco de beisebol verde"}}))).group(1)
time.sleep(1)
check("task: cancel", "cancelled" in text(s.call("StudioTaskCancel", {"task": t})))
r = s.call("StudioTaskStatus", {"task": t})
check("task: cancelled", error(r) and "cancelled" in text(r), r)
time.sleep(1)
check("task: no process left", workers() == 0, workers())
check("task: unknown", error(s.call("StudioTaskStatus", {"task": "t999"})))
i = s.post("tools/call", {"name": "StudioMake", "arguments": {"request": "taco de beisebol preto"}})
time.sleep(1)
s.send({"jsonrpc": "2.0", "method": "notifications/cancelled", "params": {"requestId": i}})
time.sleep(1)
check("cancelled request", "cancelled" in text(s.call("StudioTaskStatus", {})).splitlines()[-1] and workers() == 0, text(s.call("StudioTaskStatus", {})))
s.call("StudioTaskStart", {"tool": "StudioMake", "arguments": {"request": "taco de beisebol roxo"}})
time.sleep(0.5)
check("closing the client ends the server", s.close() == 0)
check("... and its work", workers() == 0, workers())

s = Stdio("--studio", "--wait", "1")
r = s.call("StudioMake", {"request": "taco de beisebol amarelo"})
check("short wait gives a task", "not finished" in text(r) and "StudioTaskStatus" in text(r) and not error(r), text(r))
s.close()

s = Stdio("--studio", hello=False)
r = s.ask("server/discover", {"_meta": META})
check("2026-07-28: discover", "2026-07-28" in r["result"]["supportedVersions"] and r["result"]["resultType"] == "complete", r)
r = s.ask("tools/list", {"_meta": META})
check("2026-07-28: list", r["result"]["resultType"] == "complete" and "ttlMs" in r["result"] and len(r["result"]["tools"]) > 20)
r = s.ask("tools/list", {"_meta": {**META, "io.modelcontextprotocol/protocolVersion": "1900-01-01"}})
check("unknown version", r["error"]["code"] == -32022 and "2025-11-25" in r["error"]["data"]["supported"], r)
check("not initialized", "error" in s.ask("tools/list"))
s.close()
s = Stdio()
names = {t["name"] for t in s.ask("tools/list")["result"]["tools"]}
check("without --studio: files and studio", {"Read", "StudioMake"} <= names and "Bash" not in names, names)
s.close()
for d in ("/", os.environ["HOME"]):
    p = subprocess.run([K, "mcp", "serve", "--studio", "--cwd", d], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    check("too wide: " + d, p.returncode == 1 and "too wide" in p.stderr, p.stderr)
p = subprocess.run([K, "mcp", "serve", "--http", "0", "--allow-shell"], cwd=WORK, stdin=subprocess.DEVNULL, capture_output=True, text=True)
check("no shell over HTTP", p.returncode == 2, p.stderr)

# ---- HTTP ----
srv = subprocess.Popen([K, "mcp", "serve", "--studio", "--http", "0"], cwd=WORK, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
port = 0
for line in srv.stderr:
    m = re.search(r"127\.0\.0\.1:(\d+)/mcp", line)
    if m:
        port = int(m.group(1))
        break
keyfile = os.path.join(os.environ["HOME"], ".katana/mcp-token")
KEY = open(keyfile).read().strip()
check("token file", len(KEY) == 64 and stat.S_IMODE(os.stat(keyfile).st_mode) == 0o600)
listen = [l.split()[1] for l in open("/proc/net/tcp").readlines()[1:] if l.split()[3] == "0A" and l.split()[1].endswith(":%04X" % port)]
check("only this machine", listen == ["0100007F:%04X" % port], listen)


def http_open(body, headers=None, key=KEY, method="POST", path="/mcp", sse=True):
    h = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream" if sse else "application/json"}
    if key:
        h["Authorization"] = "Bearer " + key
    h.update(headers or {})
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=300)
    c.request(method, path, json.dumps(body) if body is not None else None, h)
    return c, c.getresponse()


def http_ask(body, headers=None, **kw):
    c, r = http_open(body, headers, **kw)
    raw = r.read().decode()
    kind = r.getheader("Content-Type") or ""
    msgs = [json.loads(l[6:]) for l in raw.splitlines() if l.startswith("data: ")] if "event-stream" in kind else [json.loads(raw)] if raw else []
    c.close()
    return r, msgs


def rpc(method, params=None, i=1):
    return {"jsonrpc": "2.0", "id": i, "method": method, "params": params or {}}


INIT = rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}})
for name, key in (("without", None), ("wrong", "x" * 64), ("cut", KEY[:-1]), ("longer", KEY + KEY)):
    r, m = http_ask(INIT, key=key)
    check("token: " + name, r.status == 401 and r.getheader("WWW-Authenticate") and "result" not in m[0], (r.status, m))
check("foreign origin", http_ask(INIT, {"Origin": "https://evil.example"})[0].status == 403)
check("look-alike origin", http_ask(INIT, {"Origin": "http://localhost.evil.example"})[0].status == 403)
check("local origin", http_ask(INIT, {"Origin": "http://localhost:3000"})[0].status == 200)
check("GET", http_ask(None, method="GET")[0].status == 405)
check("other path", http_ask(INIT, path="/x")[0].status == 404)
check("not JSON", http_ask([1])[0].status == 400)
r, m = http_ask(INIT)
sess = r.getheader("Mcp-Session-Id")
check("http: initialize", r.status == 200 and sess and m[0]["result"]["protocolVersion"] == "2025-06-18", m)
S = {"Mcp-Session-Id": sess or "", "MCP-Protocol-Version": "2025-06-18"}
check("http: notification", http_ask({"jsonrpc": "2.0", "method": "notifications/initialized"}, S)[0].status == 202)
r, m = http_ask(rpc("tools/list"), S)
check("http: tools", "StudioMake" in {t["name"] for t in m[0]["result"]["tools"]})
r, m = http_ask(rpc("tools/call", {"name": "StudioMake", "arguments": {"request": "a black baseball bat"}, "_meta": {"progressToken": 7}}), S)
check("http: bat", "event-stream" in r.getheader("Content-Type") and "studio make-object: ok" in text(m[-1]) and picture_ok(m[-1]), text(m[-1]))
check("http: progress", len(m) > 1 and m[0]["method"] == "notifications/progress" and m[0]["params"]["progressToken"] == 7, m[0])
r, m = http_ask(rpc("tools/call", {"name": "StudioRender", "arguments": {"file": GLB, "out": "h.png"}}), S, sse=False)
check("http: plain JSON", r.getheader("Content-Type") == "application/json" and picture_ok(m[0]), m[0].get("error"))
r, m = http_ask(rpc("tools/call", {"name": "StudioRender", "arguments": {"file": "/etc/passwd", "out": "h.png"}}), S)
check("http: outside", error(m[-1]) and "outside the folder" in text(m[-1]), m)
NEW = {"MCP-Protocol-Version": "2026-07-28", "Mcp-Method": "tools/call", "Mcp-Name": "StudioTaskStatus"}
r, m = http_ask(rpc("tools/call", {"name": "StudioTaskStatus", "arguments": {}, "_meta": META}), NEW)
check("http 2026-07-28: call", r.status == 200 and m[0]["result"]["resultType"] == "complete", m)
r, m = http_ask(rpc("tools/call", {"name": "StudioTaskStatus", "arguments": {}, "_meta": META}), {**NEW, "Mcp-Name": "StudioMake"})
check("http 2026-07-28: header mismatch", r.status == 400 and m[0]["error"]["code"] == -32020, m)
r, m = http_ask(rpc("nope", {"_meta": META}), {**NEW, "Mcp-Method": "nope"})
check("http 2026-07-28: unknown method", r.status == 404 and m[0]["error"]["code"] == -32601, m)
c, r = http_open(rpc("tools/call", {"name": "StudioMake", "arguments": {"request": "taco de beisebol cinza"}, "_meta": META}), {**NEW, "Mcp-Name": "StudioMake"})
time.sleep(1)
r.close()
c.close()
time.sleep(1.5)
r, m = http_ask(rpc("tools/call", {"name": "StudioTaskStatus", "arguments": {}}), S)
check("http 2026-07-28: closing cancels", "cancelled" in text(m[-1]).splitlines()[-1] and workers() == 0, text(m[-1]))
http_ask(rpc("tools/call", {"name": "StudioTaskStart", "arguments": {"tool": "StudioMake", "arguments": {"request": "taco de beisebol rosa"}}}), S)
time.sleep(0.5)
srv.terminate()
check("http: SIGTERM ends it", srv.wait(15) == 0)
check("... and its work", workers() == 0, workers())

print(f"mcp_studio: {N - F} of {N}")
sys.exit(F != 0)
