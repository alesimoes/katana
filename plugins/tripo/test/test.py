#!/usr/bin/env python3
"""Testes do plugin do Tripo contra um servidor falso em 127.0.0.1. Nunca fala com o servico de verdade."""
import os, sys, tempfile
HERE = os.path.dirname(os.path.realpath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "common")]
from fake_api import KEY, Api
from test_client import Check, Client
SERVER = os.path.join(HERE, "..", "server.py")
ok, api = Check(), Api()

with tempfile.TemporaryDirectory(dir=os.environ.get("KATANA_TEST_DIR")) as d:
    env = {k: v for k, v in os.environ.items() if not k.startswith("KATANA_TRIPO")}
    env.update(KATANA_TRIPO_URL=api.url, KATANA_TRIPO_STATE=d + "/state/tasks.jsonl", TRIPO_API_KEY=KEY, KATANA_MCP_TIMEOUT="17", no_proxy="127.0.0.1")
    c = Client(SERVER, env, d)
    ok("handshake and four tools", len(c.rpc("tools/list", {})["tools"]) == 4 and "costs credits" in c.hello["instructions"])
    e, t, _ = c.call("balance")
    ok("balance", not e and "500" in t, t)

    c.answer = False
    e, t, _ = c.call("text_to_model", prompt="a red chair", out="a.glb")
    ok("without the yes nothing is created", e and "nothing was sent" in t and not api.created, t)
    ok("the question tells the cost, the place and the text", all(x in c.asked[0] for x in ("PAID", "40 credits", "127.0.0.1", "a red chair", "500")), c.asked)
    c.answer = True
    e, t, n = c.call("text_to_model", prompt="a red chair", out="a.glb")
    ok("text: creates, waits, saves, shows the preview", not e and n == 1 and os.path.isfile(d + "/a.glb") and os.path.isfile(d + "/a_preview.jpg") and "40" in t, t)
    ok("the key does not go to the file server", not api.auth_on_cdn)
    e, t, _ = c.call("text_to_model", prompt="a red chair", out="b.glb")
    ok("the same request does not pay twice", not e and len(api.created) == 1 and os.path.isfile(d + "/b.glb") and "nothing new was charged" in t, t)
    e, t, _ = c.call("text_to_model", prompt="a red chair", out="b.glb", again=True)
    ok("again=true makes a new one", not e and len(api.created) == 2, t)

    with open(d + "/secret name.png", "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + b"\0" * 50)
    e, t, _ = c.call("image_to_model", image="secret name.png", out="c.glb", subject="vehicle", style="lowpoly", face_limit=3000)
    p, b = api.created[-1]
    ok("image: uploads and uses the token", not e and p.endswith("image-to-model") and b["input"] == "file_1" and b["model"].startswith("P2") and b["face_limit"] == 3000, (t, b))
    ok("the file name is not sent", b"secret" not in api.uploads[0])
    with open(d + "/x.png", "w") as f:
        f.write("text")
    k = len(api.created), len(api.uploads), len(c.asked)
    e, t, _ = c.call("image_to_model", image="x.png", out="c.glb", subject="object")
    ok("a file that is not an image is refused before asking", e and k == (len(api.created), len(api.uploads), len(c.asked)), t)
    for s in ({"subject": "person"}, {}):
        e, t, _ = c.call("image_to_model", image="secret name.png", out="c.glb", again=True, **s)
        ok("a photo of a person, or an unsaid subject, is refused before asking", e and k == (len(api.created), len(api.uploads), len(c.asked)), t)
    e, t, _ = c.call("text_to_model", prompt="x" * 1025, out="c.glb")
    ok("prompt too long", e and "1024" in t, t)

    api.mode = "poor"
    e, t, _ = c.call("text_to_model", prompt="poor", out="d.glb")
    ok("no credits: clear error", e and "top up" in t and "No task was created" in t, t)
    api.mode = "fail"
    e, t, _ = c.call("text_to_model", prompt="fails", out="d.glb")
    ok("failed task", e and "bad geometry" in t and "not charged" in t, t)
    api.mode = "badfile"
    e, t, _ = c.call("text_to_model", prompt="badfile", out="d.glb")
    ok("a wrong download is not saved", e and "not a GLB" in t and "paid" in t and not os.path.exists(d + "/d.glb") and not os.path.exists(d + "/d.glb.part"), t)
    api.mode = "slow"
    e, t, _ = c.call("text_to_model", prompt="slow", out="s.glb")
    ok("a slow task returns its id", not e and "running, 40%" in t, t)
    api.mode, tid = "", t.split()[1]
    e, t, _ = c.call("task", id=tid)
    ok("task downloads to the first name", not e and os.path.isfile(d + "/s.glb"), t)
    api.mode, k = "lost", len(api.created)
    e, t, _ = c.call("text_to_model", prompt="lost", out="l.glb")
    ok("lost answer: says it may be charged, does not repeat", e and "may be charged" in t and len(api.created) == k + 1, t)
    api.mode = ""
    e, t, _ = c.call("text_to_model", prompt="lost", out="l.glb")
    ok("lost answer: the same request is held", e and "again=true" in t and len(api.created) == k + 1, t)
    e, t, _ = c.call("task")
    ok("list of tasks", not e and tid in t and "answer lost" in t, t)
    api.mode = "redirect"
    e, t, _ = c.call("balance")
    ok("a redirect is not followed with the key", e and not api.auth_on_cdn, t)
    api.mode = ""
    c.close()
    ok("the key is not in the task list", KEY not in open(d + "/state/tasks.jsonl").read())

    k = len(api.created)
    c = Client(SERVER, env, d, elicit=False)
    e, t, _ = c.call("text_to_model", prompt="headless", out="h.glb")
    ok("nobody to ask: refused", e and len(api.created) == k, t)
    c.close()
    c = Client(SERVER, dict(env, KATANA_TRIPO_APPROVED="1"), d, elicit=False)
    e, t, _ = c.call("text_to_model", prompt="headless", out="h.glb")
    ok("approved beforehand by the user", not e and len(api.created) == k + 1, t)
    c.close()
    c = Client(SERVER, dict(env, TRIPO_API_KEY=""), d)
    e, t, _ = c.call("text_to_model", prompt="nokey", out="h.glb")
    ok("no key: says how to get one", e and "TRIPO_API_KEY is not set" in t and not c.asked, t)
    c.close()
    c = Client(SERVER, dict(env, TRIPO_API_KEY="tsk_wrong"), d)
    e, t, _ = c.call("text_to_model", prompt="wrong", out="h.glb")
    ok("wrong key: readable, key not shown", e and "refused" in t and "tsk_wrong" not in t and not c.asked, t)
    c.close()
    c = Client(SERVER, dict(env, KATANA_TRIPO_URL="http://example.invalid/v3"), d)
    e, t, _ = c.call("balance")
    ok("the key only goes over https", e and "https" in t, t)
    c.close()
ok.end()
