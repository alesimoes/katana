#!/usr/bin/env python3
"""Scripted teacher program for tools/tooltest/e2e.sh (docs/teacher-protocol.md): no model, the agent loop is real.
The last user text picks the scenario; every request's user text and tool results go to $MOCK_LOG."""
import json, os, sys

req = json.loads(sys.stdin.readline())
ms = req["messages"]
last = max(i for i, m in enumerate(ms) if m["role"] == "user" and any(x["type"] == "text" for x in m["content"]))
text = " ".join(x.get("text", "") for x in ms[last]["content"] if x["type"] == "text")
text = text.split("\n\n[katana:")[0]      # o bloco de contexto que o motor anexa cita pedidos anteriores
step = sum(1 for m in ms[last + 1:] if m["role"] == "assistant")
res = []
for m in ms[last + 1:]:
    for x in m["content"]:
        if x["type"] == "tool_result":
            c = x.get("content")
            res.append(c if isinstance(c, str) else json.dumps(c))
open(os.environ["MOCK_LOG"], "a").write(json.dumps({"user": text, "step": step, "results": res}) + "\n")


def call(name, **args):
    return {"name": name, "arguments": args}


say, calls = "ok", []
if text.startswith("[scheduled task") or text.startswith("[message from another"):
    say = "entregue"
elif "CENARIO agenda" in text:
    if step == 0:
        say, calls = "", [call("ScheduleWakeup", delaySeconds=60, prompt="WAKE-PROMPT-1", reason="teste"),
                          call("CronCreate", cron="* * * * *", prompt="CRON-PROMPT-1", recurring=False)]
    else:
        say = "agendado"
elif "CENARIO subagente" in text:
    if step == 0:
        say, calls = "", [call("Agent", description="find the report", prompt="Find the report file and tell what it says")]
    elif step == 1:
        say, calls = "", [call("SendMessage", to="agent-1", message="say it again", summary="again")]
    else:
        say = "subagente conferido"
elif "CENARIO lsp" in text:
    if step == 0:
        say, calls = "", [call("LSP", operation="diagnostics", filePath="a.py")]
    else:
        say = "lsp conferido"
elif "CENARIO encerrar" in text:
    if step == 0:
        say, calls = "Encerrando.", [call("EndConversation", reason="pedido do usuario"), call("Bash", command="touch nao-deve.txt")]
    else:
        say = "nao devia ter sido chamado"
for i, c in enumerate(calls):
    c["id"] = "e%d_%d" % (len(ms), i)
print(json.dumps({"event": "done", "text": say, "tool_calls": calls, "stop": "end_turn", "usage": {"input": 1, "output": 1, "cached": 0}}))
