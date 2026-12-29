#!/usr/bin/env python3
"""Scripted teacher for tools/tooltest/studio_files.sh: a car, a picture of it, then a call that only fails."""
import json, sys

req = json.loads(sys.stdin.readline())
ms = req["messages"]
last = max(i for i, m in enumerate(ms) if m["role"] == "user" and any(x["type"] == "text" for x in m["content"]))
step = sum(1 for m in ms[last + 1:] if m["role"] == "assistant")
calls = [("StudioVehicle", {"body": "sedan", "color": "red", "pictures": [], "out": "meu jogo/car", "description": "car"}),
         ("StudioRender", {"file": "meu jogo/car/sedan.glb", "out": "foto.png", "description": "picture"}),
         ("StudioRender", {"file": "nada.glb", "out": "foto.png", "description": "fails"})]
now = [{"id": "s%d" % step, "name": calls[step][0], "arguments": calls[step][1]}] if step < len(calls) else []
print(json.dumps({"event": "done", "text": "" if now else "feito", "tool_calls": now, "stop": "end_turn", "usage": {"input": 1, "output": 1, "cached": 0}}))
