"""Servidor MCP minimo por stdin/stdout para os plugins do katana. So biblioteca padrao do Python 3.

Uma chamada por vez, na ordem em que chega. O que a ferramenta devolve e uma lista de blocos de conteudo (text()/image()).
ToolError vira um resultado com isError; qualquer outra excecao tambem, porque o servidor nao pode morrer no meio de uma
chamada: o cliente o reiniciaria e repetiria a mesma chamada."""
import base64, json, os, re, sys, urllib.parse


class ToolError(Exception):
    """Erro esperado, com um texto que o modelo entende e sabe o que fazer."""


def text(s):
    return {"type": "text", "text": s}


def image(path):
    with open(path, "rb") as f:
        b = f.read()
    mime = "image/png" if b[:4] == b"\x89PNG" else "image/jpeg"
    return {"type": "image", "mimeType": mime, "data": base64.b64encode(b).decode()}


def call_wait(default=45):
    """Segundos que uma chamada pode esperar sem passar do limite do cliente (KATANA_MCP_TIMEOUT, padrao 60)."""
    try:
        t = int(os.environ.get("KATANA_MCP_TIMEOUT") or 60)
    except ValueError:
        t = 60
    if t <= 0 or t > 3600:
        t = 60
    return max(1, min(default, t - 15)) if t > 16 else 1


class Server:
    def __init__(self, name, version, instructions):
        self.info = {"name": name, "version": version}
        self.instructions = instructions
        self.tools = {}
        self.client_caps = {}
        self.pending = []           # mensagens que chegaram enquanto se esperava uma resposta do cliente
        self.next_id = 0
        self.out = os.fdopen(os.dup(1), "w", encoding="utf-8", newline="\n")
        os.dup2(2, 1)               # um print perdido vai para o stderr e nao estraga o protocolo
        self.inp = sys.stdin.buffer

    def tool(self, name, description, properties, required=(), read_only=False, open_world=False):
        def deco(fn):
            self.tools[name] = (fn, {
                "name": name, "description": description,
                "inputSchema": {"type": "object", "properties": properties, "required": list(required), "additionalProperties": False},
                "annotations": {"readOnlyHint": read_only, "openWorldHint": open_world}})
            return fn
        return deco

    def send(self, obj):
        self.out.write(json.dumps(obj, ensure_ascii=False) + "\n")
        self.out.flush()

    def read(self):
        while True:
            line = self.inp.readline()
            if not line:
                return None
            try:
                m = json.loads(line)
            except ValueError:
                continue
            if isinstance(m, dict):
                return m

    def ask_client(self, method, params):
        """Pedido do servidor ao cliente no meio de uma chamada. Devolve o result, ou None se o cliente recusou."""
        self.next_id += 1
        rid = "s%d" % self.next_id
        self.send({"jsonrpc": "2.0", "id": rid, "method": method, "params": params})
        while True:
            m = self.read()
            if m is None:
                raise SystemExit(0)
            if m.get("id") == rid and "method" not in m:
                return m.get("result")
            self.pending.append(m)

    def cwd(self):
        """A pasta de trabalho do agente (roots); sem isso, a pasta em que o servidor foi iniciado."""
        if "roots" in self.client_caps:
            r = self.ask_client("roots/list", {}) or {}
            for root in r.get("roots", []):
                u = urllib.parse.urlparse(root.get("uri", ""))
                p = urllib.parse.unquote(u.path)
                if u.scheme == "file" and os.path.isdir(p):
                    return p
        return os.getcwd()

    def path(self, p):
        p = os.path.expanduser(str(p))
        return os.path.normpath(p if os.path.isabs(p) else os.path.join(self.cwd(), p))

    def approve(self, message, title):
        """Pergunta sim/nao a pessoa, nao ao modelo. True, False (recusou) ou None (nao ha como perguntar)."""
        if "elicitation" not in self.client_caps:
            return None
        r = self.ask_client("elicitation/create", {"message": message, "requestedSchema": {
            "type": "object", "properties": {"approve": {"type": "boolean", "title": title}}, "required": ["approve"]}})
        return bool(r and r.get("action") == "accept" and (r.get("content") or {}).get("approve") is True)

    def call(self, params):
        name, args = params.get("name"), params.get("arguments") or {}
        if name not in self.tools:
            return {"content": [text("unknown tool %s" % name)], "isError": True}
        fn, decl = self.tools[name]
        try:
            self.check(args, decl["inputSchema"])
            return {"content": fn(args)}
        except ToolError as e:
            return {"content": [text(str(e))], "isError": True}
        except Exception as e:
            return {"content": [text("internal error in the %s plugin: %s: %s" % (self.info["name"], type(e).__name__, e))], "isError": True}

    @staticmethod
    def check(args, schema):
        kinds = {"string": str, "boolean": bool, "integer": int, "number": (int, float), "array": list}
        props = schema["properties"]
        for k in schema["required"]:
            if args.get(k) in (None, ""):
                raise ToolError("missing argument '%s'" % k)
        for k, v in list(args.items()):
            if k not in props:
                raise ToolError("unknown argument '%s'. Arguments: %s" % (k, ", ".join(props)))
            if v is None:
                del args[k]
                continue
            p = props[k]
            t = p.get("type")
            if t in ("integer", "number") and isinstance(v, str) and re.fullmatch(r"-?\d+(\.\d+)?", v):
                v = args[k] = float(v)
            if t == "integer" and isinstance(v, float) and v == int(v):
                v = args[k] = int(v)
            if t == "boolean" and v in ("true", "false"):
                v = args[k] = v == "true"
            if t == "array" and isinstance(v, str):
                v = args[k] = [x.strip() for x in v.split(",") if x.strip()]
            if not isinstance(v, kinds[t]) or (isinstance(v, bool) and t != "boolean"):
                raise ToolError("argument '%s' must be of type %s" % (k, t))
            allowed = p.get("enum") or (p.get("items") or {}).get("enum")
            if allowed:
                for x in v if t == "array" else [v]:
                    if x not in allowed:
                        raise ToolError("argument '%s' must be one of: %s" % (k, ", ".join(map(str, allowed))))
            if ("minimum" in p and v < p["minimum"]) or ("maximum" in p and v > p["maximum"]):
                raise ToolError("argument '%s' must be between %s and %s" % (k, p.get("minimum"), p.get("maximum")))

    def serve(self):
        while True:
            m = self.pending.pop(0) if self.pending else self.read()
            if m is None:
                return
            method, rid = m.get("method"), m.get("id")
            if rid is None or method is None:
                continue                            # aviso, ou resposta atrasada
            if method == "initialize":
                p = m.get("params") or {}
                self.client_caps = p.get("capabilities") or {}
                want = p.get("protocolVersion")
                res = {"protocolVersion": want if want in ("2025-03-26", "2025-06-18", "2025-11-25") else "2025-11-25",
                       "capabilities": {"tools": {}}, "serverInfo": self.info, "instructions": self.instructions}
            elif method == "ping":
                res = {}
            elif method == "tools/list":
                res = {"tools": [d for _, d in self.tools.values()]}
            elif method == "tools/call":
                res = self.call(m.get("params") or {})
            else:
                self.send({"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "method not found"}})
                continue
            self.send({"jsonrpc": "2.0", "id": rid, "result": res})
