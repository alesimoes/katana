#!/usr/bin/env python3
"""Teste do katana serve de ponta a ponta (rode com o modelo minusculo de tools/tinymodel).

Um servidor ja de pe (testes basicos: texto, stop, stream, JSON, fila):
  python3 tools/tinymodel/make_tiny_gguf.py /tmp/tiny.gguf --no-eos
  ./katana serve /tmp/tiny.gguf 8091 &
  python3 tools/servertest/test_server.py http://127.0.0.1:8091 [CHAVE]

Tudo (sobe e derruba os servidores sozinho: basicos, ferramentas em cada formato, raciocinio do Gemma 4, agente):
  python3 tools/servertest/test_server.py --all ./katana
So as protecoes do servidor (chave errada, conexoes lentas, proxy, cookie da pagina, aviso de rede):
  python3 tools/servertest/test_server.py --security ./katana

O formato qwen4 (turno <|im_start|>tool por resultado, o do modelo de referencia) usa o modelo minusculo com o arch
qwen35moe, o pre-tokenizador qwen4 e o template de mesma forma.

Um modelo aleatorio nao chama ferramentas: os testes de ferramentas usam KATANA_TEST_RAW_OUTPUT (o texto cru que o
"modelo" escreve; o prompt e montado igual). O agente pela rede usa o professor de mentira (tools/traintest/mock_teacher_prog.py).
"""
import json, os, secrets, http.client, urllib.request, threading, time, socket, subprocess, sys, tempfile, shutil

ok = 0; bad = 0
def check(c, msg):
    global ok, bad
    if c: ok += 1
    else: bad += 1; print("FAIL", msg)

def post(B, path, body, key=None, method="POST", timeout=120):
    h = {"Content-Type": "application/json"}
    if key: h["Authorization"] = "Bearer " + key
    data = json.dumps(body).encode() if body is not None else (b"" if method == "POST" else None)
    r = urllib.request.Request(B + path, data=data, headers=h, method=method)
    try:
        with urllib.request.urlopen(r, timeout=timeout) as f: return f.status, f.read().decode()
    except urllib.error.HTTPError as e: return e.code, e.read().decode()

def sse(B, path, body, key=None, timeout=300):
    """eventos de um stream: lista de (evento, dados)"""
    h = {"Content-Type": "application/json"}
    if key: h["Authorization"] = "Bearer " + key
    r = urllib.request.Request(B + path, data=json.dumps(body).encode(), headers=h)
    out = []; ev = "message"
    with urllib.request.urlopen(r, timeout=timeout) as f:
        for line in f:
            line = line.decode().rstrip("\n")
            if line.startswith("event: "): ev = line[7:]
            elif line.startswith("data: "):
                d = line[6:]
                out.append((ev, d if d == "[DONE]" else json.loads(d))); ev = "message"
    return out

def basic(B, KEY):
    m = [{"role": "user", "content": "hello"}]
    st, b = post(B, "/v1/chat/completions", {"messages": m, "max_tokens": 20, "temperature": 0}, KEY)
    full = json.loads(b)["choices"][0]["message"]["content"]
    check(st == 200 and json.loads(b)["choices"][0]["finish_reason"] == "length", "base")
    # stop: pick a substring from the middle of the deterministic answer
    stop = next(ch for i, ch in enumerate(full) if i > 2 and 33 <= ord(ch) < 127)
    st, b = post(B, "/v1/chat/completions", {"messages": m, "max_tokens": 20, "temperature": 0, "stop": [stop]}, KEY)
    r = json.loads(b)["choices"][0]
    check(r["finish_reason"] == "stop" and r["message"]["content"] == full[:full.index(stop)], "stop %r -> %r (full %r)" % (stop, r["message"]["content"], full))
    # streaming gives the same text as non-streaming
    ev = sse(B, "/v1/chat/completions", {"messages": m, "max_tokens": 20, "temperature": 0, "stream": True}, KEY)
    txt = "".join(c["delta"].get("content", "") for e, d in ev if d != "[DONE]" for c in d["choices"])
    check(ev[-1][1] == "[DONE]" and txt == full, "stream text %r vs %r" % (txt, full))
    # errors
    st, b = post(B, "/v1/chat/completions", {"messages": [{"role": "user", "content": "a"}], "tools": [{"type": "function"}]}, KEY)
    check(st == 400 and "tools" in json.loads(b)["error"]["message"], "malformed tools err %s %s" % (st, b))
    st, b = post(B, "/v1/chat/completions", {"nope": 1}, KEY)
    check(st == 400, "missing messages %s" % st)
    st, b = post(B, "/v1/chat/completions", {"messages": m, "response_format": {"type": "json_object"}, "max_tokens": 40, "temperature": 0}, KEY)
    try: content = json.loads(b)["choices"][0]["message"]["content"]; js_ok = True
    except Exception: js_ok = False
    check(st == 200 and js_ok, "json mode %s %s" % (st, b[:200]))
    # legacy /api/chat still works
    st, b = post(B, "/api/chat", {"messages": m, "max_tokens": 5, "temperature": 0}, KEY)
    check(st == 200 and '"done":true' in b, "/api/chat %s %s" % (st, b[:200]))
    # tools on a real (random) model: declared, rendered and answered (no call expected from random weights)
    st, b = post(B, "/v1/chat/completions", {"messages": m, "max_tokens": 10, "temperature": 0, "tools": [TOOL]}, KEY)
    check(st == 200 and json.loads(b)["choices"][0]["finish_reason"] in ("length", "stop", "tool_calls"), "tools on random model %s %s" % (st, b[:200]))
    # concurrency: 4 parallel requests all succeed; a client that disconnects mid-stream does not block the queue
    res = []
    def one(i):
        st, b = post(B, "/v1/chat/completions", {"messages": [{"role": "user", "content": "q%d" % i}], "max_tokens": 200, "temperature": 0.8}, KEY)
        res.append(st)
    s = socket.create_connection(("127.0.0.1", int(B.rsplit(":", 1)[1])))
    body = json.dumps({"messages": m, "max_tokens": 400, "stream": True}).encode()
    hdr = "POST /v1/chat/completions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: %d\r\n" % len(body)
    if KEY: hdr += "Authorization: Bearer %s\r\n" % KEY
    s.sendall(hdr.encode() + b"\r\n" + body); s.recv(100); s.close()
    ts = [threading.Thread(target=one, args=(i,)) for i in range(4)]
    t0 = time.time(); [t.start() for t in ts]; [t.join() for t in ts]
    check(res == [200] * 4, "parallel %s" % res)
    print("basic: parallel took %.1fs" % (time.time() - t0))

TOOL = {"type": "function", "function": {"name": "get_weather", "description": "Weather now", "parameters": {"type": "object",
        "properties": {"city": {"type": "string"}, "days": {"type": "integer"}}, "required": ["city"]}}}
HIST = [{"role": "user", "content": "weather in Rio?"},
        {"role": "assistant", "content": None, "tool_calls": [{"id": "call_1", "type": "function", "function": {"name": "get_weather", "arguments": "{\"city\": \"Rio\"}"}}]},
        {"role": "tool", "tool_call_id": "call_1", "content": "sunny, 30 C"},
        {"role": "user", "content": "and in 3 days?"}]
RAW = {   # texto cru do "modelo" em cada formato: texto antes, uma chamada com um inteiro que o XML/GLM escrevem como texto
    "chatml-xml": "I'll check.\n\n<tool_call>\n<function=get_weather>\n<parameter=city>\nRio\n</parameter>\n<parameter=days>\n3\n</parameter>\n</function>\n</tool_call>",
    "chatml": "I'll check.\n\n<tool_call>\n{\"name\": \"get_weather\", \"arguments\": {\"city\": \"Rio\", \"days\": \"3\"}}\n</tool_call>",
    "gemma4": "<|channel>thought\nneed the weather<channel|>I'll check.<|tool_call>call:get_weather{city:<|\"|>Rio<|\"|>,days:3}<tool_call|>",
    "qwen4": "need the weather</think>I'll check.<tool_call>\n<function=get_weather>\n<parameter=city>\nRio\n</parameter>\n<parameter=days>\n3\n</parameter>\n</function>\n</tool_call>",
    "glm": "need the weather</think>I'll check.\n<tool_call>get_weather<arg_key>city</arg_key><arg_value>Rio</arg_value><arg_key>days</arg_key><arg_value>3</arg_value></tool_call>",
}

def tools_fmt(B, fmt):
    req = {"messages": HIST, "tools": [TOOL], "temperature": 0, "max_tokens": 50}
    st, b = post(B, "/v1/chat/completions", req)
    try:
        ch = json.loads(b)["choices"][0]; msg = ch["message"]; tc = msg["tool_calls"]
        good = (ch["finish_reason"] == "tool_calls" and msg["content"] == "I'll check." and len(tc) == 1 and tc[0]["type"] == "function"
                and tc[0]["id"].startswith("call_") and tc[0]["function"]["name"] == "get_weather"
                and json.loads(tc[0]["function"]["arguments"]) == {"city": "Rio", "days": 3})
        if fmt in ("qwen4", "gemma4", "glm"): good = good and msg.get("reasoning_content") == "need the weather"
    except Exception as e: good = False; b += " (%r)" % e
    check(st == 200 and good, "%s non-stream tool call: %s %s" % (fmt, st, b[:600]))
    # streaming: content deltas, then tool_calls deltas (index, id, name, argument fragments), finish tool_calls
    ev = sse(B, "/v1/chat/completions", dict(req, stream=True))
    content = ""; reason = ""; calls = {}; finish = None; leaked = False
    for e, d in ev:
        if d == "[DONE]": continue
        for c in d["choices"]:
            dl = c["delta"]
            content += dl.get("content") or ""; reason += dl.get("reasoning_content") or ""
            if "tool_call" in (dl.get("content") or ""): leaked = True
            for t in dl.get("tool_calls", []):
                x = calls.setdefault(t["index"], {"id": None, "name": "", "args": ""})
                if t.get("id"): x["id"] = t["id"]
                f = t.get("function", {})
                x["name"] += f.get("name") or ""; x["args"] += f.get("arguments") or ""
            if c.get("finish_reason"): finish = c["finish_reason"]
    good = (ev[-1][1] == "[DONE]" and finish == "tool_calls" and content.strip() == "I'll check." and not leaked and list(calls) == [0]
            and calls[0]["id"] and calls[0]["name"] == "get_weather" and json.loads(calls[0]["args"]) == {"city": "Rio", "days": 3})
    if fmt in ("qwen4", "gemma4", "glm"): good = good and reason == "need the weather"
    check(good, "%s stream tool call: content=%r reason=%r calls=%r finish=%r" % (fmt, content, reason, calls, finish))
    # tool_choice required and a named function are accepted; none: no tool_calls come back
    for tc_ in ("required", {"type": "function", "function": {"name": "get_weather"}}):
        st, b = post(B, "/v1/chat/completions", dict(req, tool_choice=tc_))
        check(st == 200, "%s tool_choice %r: %s %s" % (fmt, tc_, st, b[:300]))
    st, b = post(B, "/v1/chat/completions", dict(req, tool_choice="none"))
    check(st == 200 and "tool_calls" not in json.loads(b)["choices"][0]["message"], "%s tool_choice none: %s" % (fmt, b[:300]))
    # validation errors
    for bad_req, what in ((dict(req, messages=HIST + [{"role": "tool", "tool_call_id": "nope", "content": "x"}]), "tool_call_id"),
                          (dict(req, messages=[{"role": "wizard", "content": "x"}]), "role"),
                          (dict(req, tools=[{"type": "function", "function": {"description": "no name"}}]), "tools")):
        st, b = post(B, "/v1/chat/completions", bad_req)
        check(st == 400 and what in json.loads(b)["error"]["message"], "%s 400 %s: %s %s" % (fmt, what, st, b[:200]))
    if fmt == "gemma4":   # raciocinio do Gemma 4 sem ferramentas: o canal vai para reasoning_content
        st, b = post(B, "/v1/chat/completions", {"messages": [{"role": "user", "content": "hi"}], "max_tokens": 50})
        msg = json.loads(b)["choices"][0]["message"]
        check(msg.get("reasoning_content") == "need the weather" and msg["content"].startswith("I'll check.") and "<|channel>" not in msg["content"], "gemma4 reasoning split: %s" % b[:300])
        ev = sse(B, "/v1/chat/completions", {"messages": [{"role": "user", "content": "hi"}], "max_tokens": 50, "stream": True})
        r = "".join(c["delta"].get("reasoning_content") or "" for e, d in ev if d != "[DONE]" for c in d["choices"])
        t = "".join(c["delta"].get("content") or "" for e, d in ev if d != "[DONE]" for c in d["choices"])
        check(r == "need the weather" and t.startswith("I'll check."), "gemma4 stream reasoning split: %r %r" % (r, t))

def many_calls(B):
    """duas chamadas no streaming: cada uma sai com nome e argumentos, na ordem, antes do finish_reason"""
    ev = sse(B, "/v1/chat/completions", {"messages": HIST, "tools": [TOOL], "temperature": 0, "max_tokens": 200, "stream": True})
    seq = []
    for e, d in ev:
        if d == "[DONE]": continue
        for c in d["choices"]:
            for t in c["delta"].get("tool_calls", []):
                f = t["function"]
                seq.append((t["index"], "name" if f.get("name") else "args", f.get("name") or json.loads(f["arguments"])))
    check(seq == [(0, "name", "get_weather"), (0, "args", {"city": "Rio"}), (1, "name", "get_weather"), (1, "args", {"city": "Lima", "days": 2})],
          "two streamed calls: %r" % seq)
    st, b = post(B, "/v1/chat/completions", {"messages": HIST, "tools": [TOOL], "temperature": 0, "max_tokens": 200, "parallel_tool_calls": False, "stream": True})
    check(st == 200 and '"index":1' not in b, "parallel_tool_calls false (stream): %s" % b[-400:])

TWO = ("need it</think><tool_call>\n<function=get_weather>\n<parameter=city>\nRio\n</parameter>\n</function>\n</tool_call>"
       "<tool_call>\n<function=get_weather>\n<parameter=city>\nLima\n</parameter>\n<parameter=days>\n2\n</parameter>\n</function>\n</tool_call>")

def native_prompt(log):
    """o historico com ferramentas vai como o template do qwen4 escreve"""
    t = open(log, errors="replace").read()
    check("<|im_start|>tool\n[resultado da ferramenta get_weather" in t and "<tool_response>" not in t
          and "<|im_start|>assistant\n<think></think><tool_call>\n<function=get_weather>\n<parameter=city>\nRio\n" in t,
          "qwen4 native history: %s" % t[-1500:])

def start(cmd, env, port, log=None):
    err = open(log, "ab") if log else subprocess.PIPE
    p = subprocess.Popen(cmd, env=env, stdout=subprocess.DEVNULL, stderr=err)
    for _ in range(600):
        try: socket.create_connection(("127.0.0.1", port), timeout=1).close(); return p
        except OSError: time.sleep(0.1)
        if p.poll() is not None: break
    raise SystemExit("server did not start: %s" % (open(log, errors="replace").read() if log else p.stderr.read().decode())[-2000:])

def stop(p):
    p.terminate()
    try: p.wait(10)
    except subprocess.TimeoutExpired: p.kill()

def agent(K, D, port):
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    model = os.path.join(D, "agent.gguf")
    subprocess.check_call([sys.executable, os.path.join(root, "tools/tinymodel/make_tiny_gguf.py"), model, "--arch", "qwen35moe", "--pre", "qwen4", "--template", "qwen4"], stdout=subprocess.DEVNULL)
    home = os.path.join(D, "home"); work = os.path.join(D, "work"); os.makedirs(home, exist_ok=True); os.makedirs(work, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("KATANA_") and not k.endswith("_API_KEY")}   # professor so pelo programa de mentira
    env.update(HOME=home, KATANA_CPU="1", KATANA_TEACHER="1", MOCK_TOOLS="2", MOCK_TEACHER_LOG=os.path.join(D, "teacher.log"),
               KATANA_TEACHER_CMD="python3 " + os.path.join(root, "tools/traintest/mock_teacher_prog.py"))
    # fora do loopback sem chave: recusa subir
    r = subprocess.run([K, "serve", model, str(port), "--agent"], env=dict(env, KATANA_HOST="0.0.0.0"), capture_output=True, timeout=30)
    check(r.returncode != 0 and b"KATANA_API_KEY" in r.stderr, "agent mode on the network without a key must refuse: %r" % r.stderr[-300:])
    slog = os.path.join(D, "agent-server.log")
    p = start([K, "serve", model, str(port), "--agent"], env, port, slog)
    B = "http://127.0.0.1:%d" % port
    try:
        st, b = post(B, "/v1/chat/completions", {"messages": [{"role": "user", "content": "x"}]})
        check(st == 503 and "agent mode" in b, "chat completions in agent mode: %s %s" % (st, b[:200]))
        st, b = post(B, "/v1/agent/sessions", {"cwd": work, "session_id": "t1"}, timeout=600)
        s = json.loads(b) if st == 200 else {}
        check(st == 200 and s.get("id") == "t1" and s.get("state") == "ready" and s.get("cwd") == os.path.realpath(work), "create: %s %s" % (st, b[:300]))
        st, b = post(B, "/v1/agent/sessions", {"session_id": "t1"})
        check(st == 200 and json.loads(b)["state"] == "ready", "attach to the live session: %s %s" % (st, b[:300]))
        st, b = post(B, "/v1/agent/sessions/t1/interrupt", None)
        check(st == 409, "interrupt while idle: %s" % st)
        st, b = post(B, "/v1/agent/sessions/t1/answer", {"answer": "x"})
        check(st == 409, "answer with no question: %s" % st)
        st, b = post(B, "/v1/agent/sessions/t1/messages", {"content": "/exit"})
        check(st == 400, "slash command refused: %s" % st)
        ev = sse(B, "/v1/agent/sessions/t1/messages", {"content": "grave e confira\nnota2.txt"}, timeout=600)
        kinds = [e for e, d in ev]
        names = [d["name"] for e, d in ev if e == "tool_call"]
        text = "".join(d["text"] for e, d in ev if e == "text")
        results = [d for e, d in ev if e == "tool_result"]
        good = (kinds and kinds[-1] == "done" and names[:2] == ["Write", "Edit"] and "Bash" in names and len(results) >= 3
                and kinds.index("tool_call") < kinds.index("tool_result") and "Pronto: ferramentas novas conferidas." in text and "\x1b" not in text)
        check(good, "agent events: kinds=%s names=%s text=%r" % (kinds, names, text[-300:]))
        try: content = open(os.path.join(work, "nota2.txt")).read()
        except OSError: content = None
        check(content == "linha 1\nlinha dois\n", "file written through the API: %r" % content)
        st, b = post(B, "/v1/agent/sessions/t1", None, method="GET")
        check(st == 200 and json.loads(b)["state"] == "ready" and json.loads(b)["session_file"].endswith("t1.ksess"), "state: %s %s" % (st, b[:300]))
        st, b = post(B, "/v1/agent/sessions/zz", None, method="GET")
        check(st == 404, "unknown session: %s" % st)
        def seen():    # tamanhos da conversa que o professor de mentira recebeu, na ordem: mostra de que sessao e o historico
            return [x["messages"] for x in (json.loads(l) for l in open(env["MOCK_TEACHER_LOG"])) if x.get("ok")]
        t1_first = max(seen())
        def events(sid, after=0):
            st, b = post(B, "/v1/agent/sessions/%s/events?after=%d" % (sid, after), None, method="GET")
            return json.loads(b) if st == 200 else {"data": [], "last_seq": -1, "status": st}
        def listing():
            st, b = post(B, "/v1/agent/sessions", None, method="GET")
            return {x["id"]: x["state"] for x in json.loads(b)["data"]}
        # o registro da sessao, para quem chega depois
        ev1 = events("t1")
        kinds = [x["event"] for x in ev1["data"]]
        check(kinds[:1] == ["user"] and kinds[-1:] == ["done"] and "tool_call" in kinds and "text" in kinds
              and [x["seq"] for x in ev1["data"]] == list(range(1, len(kinds) + 1)) and ev1["last_seq"] == len(kinds), "event log: %s" % kinds)
        check(events("t1", ev1["last_seq"])["data"] == [], "events after the last one")
        # outra sessao: a viva troca no mesmo processo e a primeira fica gravada
        work2 = os.path.join(D, "work2"); os.makedirs(work2, exist_ok=True)
        st, b = post(B, "/v1/agent/sessions", {"cwd": work2, "session_id": "t2"}, timeout=600)
        check(st == 200 and json.loads(b)["state"] == "ready" and json.loads(b)["cwd"] == os.path.realpath(work2), "second session: %s %s" % (st, b[:300]))
        ev = sse(B, "/v1/agent/sessions/t2/messages", {"content": "grave e confira outra.txt"}, timeout=600)
        check(ev and ev[-1][0] == "done", "message in the second session: %s" % [e for e, d in ev])
        check(listing() == {"t2": "ready", "t1": "saved"}, "list: %s" % listing())
        check(min(seen()[-4:]) < t1_first and seen().count(1) == 2, "the second session starts with an empty history: %s" % seen())
        n_before = len(seen())
        # mensagem para a gravada: volta a ela sozinho
        ev = sse(B, "/v1/agent/sessions/t1/messages", {"content": "e agora confira de novo"}, timeout=600)
        check(ev and ev[-1][0] == "done", "switch back by message: %s" % [e for e, d in ev])
        st, b = post(B, "/v1/agent/sessions/t1", None, method="GET")
        s1 = json.loads(b)
        check(s1["state"] == "ready" and s1["resumed"] and s1["cwd"] == os.path.realpath(work), "resumed: %s" % b[:300])
        check(listing() == {"t1": "ready", "t2": "saved"}, "list after switching back: %s" % listing())
        check(seen()[n_before] > t1_first, "the first session comes back with its history: %s" % seen())
        n_before = len(seen())
        ksess = s1["session_file"]
        check(os.path.getsize(ksess) > 0, "session file")
        n1 = events("t1")["last_seq"]
        check(n1 > ev1["last_seq"], "events kept across the switch: %s" % n1)
        # reinicio do servidor: as sessoes continuam
        stop(p); time.sleep(1.0)
        p = start([K, "serve", model, str(port), "--agent"], env, port, slog)
        check(listing() == {"t1": "saved", "t2": "saved"}, "list after restart: %s" % listing())
        check(events("t1")["last_seq"] == n1, "events after restart")
        st, b = post(B, "/v1/agent/sessions/t1/interrupt", None)
        check(st == 409, "interrupt on a saved session: %s" % st)
        ev = sse(B, "/v1/agent/sessions/t1/messages", {"content": "continue de onde parou"}, timeout=600)
        check(ev and ev[-1][0] == "done", "message after restart: %s" % [e for e, d in ev])
        check(seen()[n_before] > t1_first, "history after restart: %s" % seen())
        st, b = post(B, "/v1/agent/sessions/t1", None, method="GET")
        check(json.loads(b)["resumed"] and events("t1")["last_seq"] > n1, "resumed after restart: %s" % b[:300])
        st, b = post(B, "/v1/agent/sessions/t1", None, method="DELETE")
        check(st == 200, "delete: %s %s" % (st, b))
        check(listing() == {"t1": "saved", "t2": "saved"}, "delete keeps the files: %s" % listing())
        for sid in ("t1", "t2"): post(B, "/v1/agent/sessions/%s?purge=1" % sid, None, method="DELETE")
        check(listing() == {} and not os.path.exists(ksess), "purge: %s" % listing())
    finally:
        stop(p)

def raw(port, path, headers=None, method="GET", body=None, host="127.0.0.1"):
    """um pedido sem seguir redirecionamento: (status, cabecalhos, corpo)"""
    c = http.client.HTTPConnection(host, port, timeout=30)
    try:
        c.request(method, path, body=body, headers=headers or {})
        r = c.getresponse()
        return r.status, dict(r.getheaders()), r.read().decode(errors="replace")
    finally: c.close()

def lan_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try: s.connect(("192.0.2.1", 9)); return s.getsockname()[0]      # UDP: nada e enviado
    except OSError: return None
    finally: s.close()

def security(K, D, port):
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    model = os.path.join(D, "sec.gguf"); home = os.path.join(D, "sechome"); os.makedirs(home, exist_ok=True)
    subprocess.check_call([sys.executable, os.path.join(root, "tools/tinymodel/make_tiny_gguf.py"), model, "--no-eos"], stdout=subprocess.DEVNULL)
    env = {k: v for k, v in os.environ.items() if not k.startswith("KATANA_")}
    env.update(KATANA_CPU="1", KATANA_CTX="512", HOME=home)
    key = secrets.token_hex(16); good = {"Authorization": "Bearer " + key}; wrong = {"Authorization": "Bearer wrong-" + "x" * 27}
    XF = {"X-Forwarded-For": "203.0.113.9"}
    # sem chave, na propria maquina: continua entrando; repassado por proxy: recusado, com o motivo
    log = os.path.join(D, "sec1.log")
    p = start([K, "serve", model, str(port), "--agent"], dict(env, KATANA_WEB_IDLE="4", KATANA_WEB_MAX="14"), port, log)
    try:
        check(raw(port, "/v1/models")[0] == 200, "local without a key still works")
        for h in (XF, {"Forwarded": "for=203.0.113.9"}, {"cf-connecting-ip": "203.0.113.9"}, {"Via": "1.1 x"}):
            for path in ("/v1/agent/sessions", "/", "/web/state"):
                st, _, b = raw(port, path, h)
                check(st == 403 and "KATANA_API_KEY" in b, "forwarded %s %s without a key: %s %s" % (h, path, st, b[:200]))
        check(raw(port, "/health", XF)[0] == 200, "health through a proxy")
        check("AVISO" not in open(log).read(), "no network warning on loopback")
        # cookie da pagina: valor proprio, vence parado, vive em uso, vence pela idade
        tok = open(log).read().split("/?token=")[1].split()[0]
        def login():
            st, h, _ = raw(port, "/?token=" + tok)
            c = h.get("Set-Cookie", "")
            check(st == 302 and c.startswith("katana_web_%d=" % port) and tok not in c and "HttpOnly" in c and "SameSite=Strict" in c, "login: %s %s" % (st, c))
            return {"Cookie": "other=1; " + c.split(";")[0]}
        a = login(); b = login()
        check(a != b, "each opening has its own cookie")
        check(raw(port, "/web/state", {"Cookie": "katana_web_%d=%s" % (port, tok)})[0] == 401, "the key is not a cookie")
        t0 = time.time(); alive = []
        while time.time() - t0 < 9: alive.append(raw(port, "/web/state", a)[0]); time.sleep(1)
        check(alive == [200] * len(alive), "cookie in use past the idle limit: %s" % alive)
        check(raw(port, "/web/state", b)[0] == 401, "idle cookie expires")
        # um fluxo aberto nao e derrubado quando as vagas enchem de conexoes paradas, e um pedido normal entra
        c = login()
        ev = socket.create_connection(("127.0.0.1", port)); ev.settimeout(5)
        ev.sendall(("GET /web/events?from=0 HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nCookie: %s\r\n\r\n" % (port, c["Cookie"])).encode())
        check(b"200 OK" in ev.recv(100), "event stream")
        idle = [socket.create_connection(("127.0.0.1", port)) for _ in range(63)]
        for s in idle: s.sendall(b"GET / HTTP/1.1\r\n")
        time.sleep(1.5); t0 = time.time()
        got = [raw(port, "/v1/models")[0] for _ in range(5)]
        check(got == [200] * 5 and time.time() - t0 < 3, "requests while slow clients hold every slot: %s in %.1fs" % (got, time.time() - t0))
        ev.setblocking(False)
        try: open_ = ev.recv(4096) != b""
        except BlockingIOError: open_ = True
        check(open_, "the open stream was dropped to make room")
        check("derrubando" in open(log).read(), "eviction logged")
        for s in idle: s.close()
        ev.close()
        # um byte por segundo: o prazo e do pedido inteiro
        s = socket.create_connection(("127.0.0.1", port)); s.settimeout(0.5); t0 = time.time(); r = b""
        while time.time() - t0 < 25 and not r:
            try: s.sendall(b"G")
            except OSError: break
            try: r = s.recv(200)
            except socket.timeout: pass
        check(b" 408 " in r and 9 < time.time() - t0 < 16, "slow headers: %r after %.1fs" % (r[:60], time.time() - t0)); s.close()
        check(raw(port, "/web/state", a)[0] == 401, "cookie past the age limit")
        # chave da pagina: limite curto
        sts = [raw(port, "/?token=" + "0" * 32)[0] for _ in range(11)]
        check(sts == [403] * 10 + [429], "wrong page keys: %s" % sts)
        time.sleep(5.5); login()
    finally: stop(p)
    # com chave: limite por origem, registro sem a chave, proxy com a chave
    log = os.path.join(D, "sec2.log"); port += 1
    p = start([K, "serve", model, str(port)], dict(env, KATANA_API_KEY=key), port, log)
    try:
        sts = [raw(port, "/v1/models")[0] for _ in range(15)]
        check(sts == [401] * 15 and raw(port, "/v1/models", good)[0] == 200, "a missing key is not an attempt: %s" % sts)
        check(raw(port, "/", dict(XF, **good))[0] == 200 and raw(port, "/", XF)[0] == 401, "forwarded request needs the key")
        sts = [raw(port, "/v1/models", wrong)[0] for _ in range(12)]
        check(sts == [401] * 10 + [429] * 2, "wrong keys: %s" % sts)
        st, h, _ = raw(port, "/v1/models", good)
        check(st == 429 and 1 <= int(h.get("Retry-After", 0)) <= 6, "the right key waits too: %s %s" % (st, h))
        check(raw(port, "/v1/models", dict(XF, **good))[0] == 200, "another origin is not blocked")
        time.sleep(5.5)
        check(raw(port, "/v1/models", good)[0] == 200, "back after the wait")
        t = open(log).read()
        check(t.count("chave errada de 127.0.0.1") == 10 and "recusando" in t and "wrong-" not in t and key not in t, "log: %s" % t[-800:])
    finally: stop(p)
    # aberto para a rede: aviso, e a chave
    log = os.path.join(D, "sec3.log"); port += 1
    p = start([K, "serve", model, str(port)], dict(env, KATANA_API_KEY=key, KATANA_HOST="0.0.0.0"), port, log)
    try:
        t = open(log).read()
        check("AVISO" in t and "sem TLS" in t and key not in t, "network warning: %s" % t[-600:])
        ip = lan_ip()
        if ip and not ip.startswith("127."):
            check(raw(port, "/v1/models", host=ip)[0] == 401 and raw(port, "/v1/models", good, host=ip)[0] == 200, "remote address with and without the key")
            sts = [raw(port, "/v1/models", wrong, host=ip)[0] for _ in range(11)]
            check(sts == [401] * 10 + [429] and raw(port, "/v1/models", good)[0] == 200, "remote limit does not touch the machine itself: %s" % sts)
        else: print("security: no network address, remote part skipped")
    finally: stop(p)

def run_security(K):
    D = tempfile.mkdtemp(prefix="katana-servertest-")
    try: security(os.path.abspath(K), D, 18391)
    finally: shutil.rmtree(D, ignore_errors=True)

def run_all(K):
    K = os.path.abspath(K)
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    D = tempfile.mkdtemp(prefix="katana-servertest-")
    port = 18291
    try:
        base = os.path.join(D, "tiny.gguf")
        subprocess.check_call([sys.executable, os.path.join(root, "tools/tinymodel/make_tiny_gguf.py"), base, "--no-eos"], stdout=subprocess.DEVNULL)
        env = {k: v for k, v in os.environ.items() if not k.startswith("KATANA_")}
        env["KATANA_CPU"] = "1"; env["KATANA_CTX"] = "4096"   # o bloco de ferramentas nao cabe nos 512 do modelo minusculo
        p = start([K, "serve", base, str(port)], env, port)
        try: basic("http://127.0.0.1:%d" % port, None)
        finally: stop(p)
        print("basic: ok=%d fail=%d" % (ok, bad))
        for fmt in ("qwen4", "chatml-xml", "chatml", "gemma4", "glm"):
            port += 1
            mp = os.path.join(D, fmt + ".gguf")
            extra = ["--arch", "qwen35moe", "--pre", "qwen4"] if fmt == "qwen4" else []
            subprocess.check_call([sys.executable, os.path.join(root, "tools/tinymodel/make_tiny_gguf.py"), mp, "--template", fmt] + extra, stdout=subprocess.DEVNULL)
            e = dict(env, KATANA_TEST_RAW_OUTPUT=RAW[fmt])
            if fmt == "gemma4": e["KATANA_THINK"] = "1"
            log = None
            if fmt == "qwen4": e["KATANA_TEST_PROMPT_LOG"] = "1"; log = os.path.join(D, "qwen4-server.log")
            p = start([K, "serve", mp, str(port)], e, port, log)
            try: tools_fmt("http://127.0.0.1:%d" % port, fmt)
            finally: stop(p)
            if log:
                native_prompt(log)
                port += 1
                p = start([K, "serve", mp, str(port)], dict(e, KATANA_TEST_RAW_OUTPUT=TWO), port, log)
                try: many_calls("http://127.0.0.1:%d" % port)
                finally: stop(p)
            print("tools %s: ok=%d fail=%d" % (fmt, ok, bad))
        security(K, D, port + 10)
        print("security: ok=%d fail=%d" % (ok, bad))
        agent(K, D, port + 1)
        print("agent: ok=%d fail=%d" % (ok, bad))
    finally:
        shutil.rmtree(D, ignore_errors=True)

if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "--all":
        run_all(sys.argv[2])
    elif len(sys.argv) > 2 and sys.argv[1] == "--security":
        run_security(sys.argv[2])
    else:
        basic(sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8091", sys.argv[2] if len(sys.argv) > 2 else None)
    print("ok=%d fail=%d" % (ok, bad))
    sys.exit(1 if bad else 0)
