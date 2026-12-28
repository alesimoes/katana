"""Cliente MCP pequeno para os testes dos plugins: inicia o servidor, chama ferramentas e responde a roots e elicitation."""
import json, subprocess, sys


class Client:
    def __init__(self, server, env, cwd, elicit=True):
        self.p = subprocess.Popen([sys.executable, server], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env, cwd="/", text=True)
        self.cwd, self.n, self.asked, self.answer = cwd, 0, [], True
        caps = {"roots": {}}
        if elicit:
            caps["elicitation"] = {"form": {}}
        self.hello = self.rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": caps, "clientInfo": {"name": "t", "version": "0"}})
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})

    def send(self, m):
        self.p.stdin.write(json.dumps(m) + "\n")
        self.p.stdin.flush()

    def rpc(self, method, params):
        self.n += 1
        self.send({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params})
        while True:
            line = self.p.stdout.readline()
            assert line, "server died"
            m = json.loads(line)
            if m.get("method") == "roots/list":
                self.send({"jsonrpc": "2.0", "id": m["id"], "result": {"roots": [{"uri": "file://" + self.cwd}]}})
            elif m.get("method") == "elicitation/create":
                self.asked.append(m["params"]["message"])
                self.send({"jsonrpc": "2.0", "id": m["id"], "result": {"action": "accept", "content": {"approve": True}} if self.answer else {"action": "decline"}})
            elif m.get("id") == self.n:
                return m.get("result") or m

    def call(self, tool, **args):
        """(erro?, texto, numero de imagens)"""
        r = self.rpc("tools/call", {"name": tool, "arguments": args})
        c = r["content"]
        return bool(r.get("isError")), "\n".join(x["text"] for x in c if x["type"] == "text"), sum(x["type"] == "image" for x in c)

    def close(self):
        self.p.stdin.close()
        return self.p.wait(10)


class Check:
    n = bad = 0

    def __call__(self, name, cond, seen=""):
        self.n += 1
        self.bad += not cond
        print(("ok   " if cond else "FAIL ") + name + ("" if cond else "\n     " + str(seen)[:1500]))

    def end(self):
        print("%d checks, %d failed" % (self.n, self.bad))
        sys.exit(self.bad > 0)
