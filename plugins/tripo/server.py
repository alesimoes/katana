#!/usr/bin/env python3
"""Plugin do Tripo (servico externo e pago) para o katana: servidor MCP por stdin/stdout. Uso e configuracao em README.md.

Cuidados com o dinheiro do usuario: nada e criado sem o sim da pessoa (pergunta feita pelo katana, fora do modelo); a criacao
nunca e repetida sozinha; um pedido igual a um recente devolve a tarefa que ja existe, em vez de pagar de novo."""
import hashlib, json, os, re, secrets, sys, threading, time, urllib.error, urllib.parse, urllib.request
HERE = os.path.dirname(os.path.realpath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", "common")]
from mcp_stdio import Server, ToolError, call_wait, image, text

BASE = (os.environ.get("KATANA_TRIPO_URL") or "https://openapi.tripo3d.ai/v3").rstrip("/")
HOST = urllib.parse.urlparse(BASE).hostname or ""
LOCAL = HOST in ("127.0.0.1", "localhost", "::1")
STATE = os.path.expanduser(os.environ.get("KATANA_TRIPO_STATE") or "~/.katana/tripo/tasks.jsonl")
MODELS = {"detailed": os.environ.get("KATANA_TRIPO_MODEL_DETAILED") or "v3.5-20261108",
          "lowpoly": os.environ.get("KATANA_TRIPO_MODEL_LOWPOLY") or "P2-20260801"}
SAME_REQUEST = 24 * 3600        # segundos em que um pedido identico devolve a tarefa ja paga
MAX_IMAGE, MAX_MODEL = 20 << 20, 1 << 30
DEAD = ("failed", "cancelled", "banned", "expired")
CODES = {2: "the key was refused: the user must check TRIPO_API_KEY", 1002: "the key was refused: the user must check TRIPO_API_KEY",
         1007: "too many requests: wait a minute", 1008: "the service is temporarily unavailable: try later",
         2000: "too many tasks running at once: wait for one to finish", 2001: "there is no such task for this key",
         2008: "the content was refused by the service's policy: change the prompt or the image",
         2010: "not enough credits: the user must top up the account", 2015: "this model version was retired: set KATANA_TRIPO_MODEL_DETAILED or KATANA_TRIPO_MODEL_LOWPOLY to a current one"}

srv = Server("tripo", "1.0", "paid external service: 3D model from a text or an image; sends data out and costs credits")


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k):
        return None             # a chave nao segue para outro endereco


api_open = urllib.request.build_opener(NoRedirect).open


class ApiError(ToolError):
    def __init__(self, msg, unknown=False):
        super().__init__(msg)
        self.unknown = unknown  # True: nao se sabe se o servico recebeu e cobrou


def key():
    k = (os.environ.get("TRIPO_API_KEY") or "").strip()
    if not k:
        raise ToolError("TRIPO_API_KEY is not set, so nothing was sent. The user must create a key at https://developers.tripo3d.ai/en/keys and start katana "
                        "with it in the environment. Do not ask for the key in the conversation and do not write it to a file.")
    if not re.fullmatch(r"[\x21-\x7e]+", k):
        raise ToolError("TRIPO_API_KEY has invalid characters")
    if not BASE.startswith("https://") and not LOCAL:
        raise ToolError("KATANA_TRIPO_URL must start with https://")
    return k


def api(method, path, body=None, ctype="application/json"):
    k = key()
    data = json.dumps(body).encode() if isinstance(body, dict) else body
    h = {"Authorization": "Bearer " + k, "Accept": "application/json", "User-Agent": "katana-plugin/1.0"}
    if data is not None:
        h["Content-Type"] = ctype
    try:
        with api_open(urllib.request.Request(BASE + path, data=data, headers=h, method=method), timeout=30) as r:
            raw, status = r.read(4 << 20), r.status
    except urllib.error.HTTPError as e:
        raw, status = e.read(1 << 20), e.code
    except Exception as e:
        raise ApiError("could not reach the Tripo service: %s" % str(getattr(e, "reason", e)).replace(k, "***"), unknown=True)
    try:
        j = json.loads(raw)
    except ValueError:
        j = None
    if not isinstance(j, dict) or (status == 200 and "code" not in j):
        raise ApiError("the Tripo service gave an unexpected answer (HTTP %d)" % status, unknown=status == 200 or status >= 500)
    if status != 200 or j["code"] != 0:
        code = j.get("code")
        msg = "Tripo error %s (HTTP %d): %s" % (code, status, j.get("message") or "no message")
        hint = CODES.get(code) or j.get("suggestion")
        msg += ". " + hint if hint else ""
        msg += " [request %s]" % j["request_id"] if j.get("request_id") else ""
        raise ApiError(msg.replace(k, "***")[:900], unknown=status >= 500 and code != 1008)
    d = j.get("data")
    return d if isinstance(d, dict) else {}


# ---------------------------------------------------------------- registro local das tarefas (sem a chave)
def records():
    """Ultimo estado de cada pedido, na ordem em que foram feitos."""
    out = {}
    try:
        with open(STATE, encoding="utf-8") as f:
            for l in f:
                try:
                    r = json.loads(l)
                    out.setdefault(r["ref"], {}).update(r)
                except (ValueError, KeyError, TypeError):
                    pass
    except OSError:
        pass
    return list(out.values())


def record(**r):
    try:
        os.makedirs(os.path.dirname(STATE), mode=0o700, exist_ok=True)
        fd = os.open(STATE, os.O_WRONLY | os.O_APPEND | os.O_CREAT, 0o600)
        with os.fdopen(fd, "a", encoding="utf-8") as f:
            f.write(json.dumps(r, ensure_ascii=False) + "\n")
            f.flush()
            os.fsync(f.fileno())
    except OSError as e:
        raise ToolError("cannot write the task list %s (%s), so no paid task was created" % (STATE, e))


# ---------------------------------------------------------------- criacao
def price(style, texture):
    if style == "detailed" and MODELS["detailed"] == "v3.5-20261108":
        n = 40 if texture else 30
        return "%d credits (about US$ %.2f, list price of 2026-12)" % (n, n / 100)
    return "credits (price of this model not known to the plugin; see the account page)"


def create(a, endpoint, body, what, img=None):
    t0 = time.time()
    style, texture = a.get("style", "detailed"), a.get("texture", True)
    body.update(model=MODELS[style], texture=texture, pbr=texture)
    if "face_limit" in a:
        lo, hi = (48, 50000) if style == "lowpoly" else (1000, 2000000)
        if not lo <= a["face_limit"] <= hi:
            raise ToolError("face_limit must be between %d and %d for style %s" % (lo, hi, style))
        body["face_limit"] = a["face_limit"]
    if "seed" in a:
        body["model_seed"] = a["seed"]
    if a.get("real_size"):
        body["auto_size"] = True
    out = srv.path(a["out"])
    if not out.lower().endswith(".glb"):
        raise ToolError("out must end in .glb")
    key()
    sig = hashlib.sha256(json.dumps([BASE, endpoint, body, hashlib.sha256(img[0]).hexdigest() if img else ""], sort_keys=True).encode()).hexdigest()[:24]
    if not a.get("again"):
        for r in reversed(records()):
            if r.get("sig") != sig or r.get("status") in DEAD + ("refused",) or time.time() - r.get("time", 0) > SAME_REQUEST:
                continue
            if r.get("task_id"):
                return follow(r, out, call_wait(), "this same request was already made: using the existing task, nothing new was charged (again=true makes a new one)\n")
            raise ToolError("the same request was sent %d min ago and its answer was lost: it may have been charged. Ask the user to look at the task list in the "
                            "Tripo console. again=true sends it once more." % ((time.time() - r["time"]) / 60))
    try:
        bal = api("GET", "/account/balance").get("balance")
    except ApiError as e:
        raise ToolError("%s\nNothing was created." % e)
    cost = price(style, texture)
    t1 = time.time()
    ok = os.environ.get("KATANA_TRIPO_APPROVED") == "1" or srv.approve("PAID external service. Create a 3D model at %s for %s? Balance: %s. Sent out: %s" % (HOST, cost, bal, what), "Send it and spend the credits")
    t0 += time.time() - t1      # o tempo da pessoa nao conta no limite da chamada
    if not ok:
        raise ToolError("not approved: nothing was sent and nothing was charged. It would send %s to %s and cost %s. The user has to say yes to the question katana shows; "
                        "in a run without a person the user can start katana with KATANA_TRIPO_APPROVED=1. Do not try again without the user's yes." % (what[:200], HOST, cost))
    if img:
        body["input"] = upload(*img)
    ref = secrets.token_hex(6)
    rec = {"ref": ref, "sig": sig, "time": int(time.time()), "out": out, "what": what[:120], "status": "sent"}
    record(**rec)               # antes do envio: se a resposta se perder, o pedido repetido nao paga de novo
    try:
        tid = api("POST", endpoint, body).get("task_id")
    except ApiError as e:
        if e.unknown:
            raise ToolError("%s\nThe request may have reached the service and may be charged. Do not repeat it; ask the user to look at the Tripo console." % e)
        record(ref=ref, status="refused")
        raise ToolError("%s\nNo task was created." % e)
    if not isinstance(tid, str) or not re.fullmatch(r"[\w.-]{1,100}", tid):
        raise ToolError("the service accepted the request but gave no valid task id. Do not repeat it; ask the user to look at the Tripo console.")
    record(ref=ref, task_id=tid, status="queued")
    rec["task_id"] = tid
    return follow(rec, out, max(0, call_wait() - (time.time() - t0)), "task %s created, cost: %s\n" % (tid, cost))


def read_image(p):
    p = srv.path(p)
    if not os.path.isfile(p):
        raise ToolError("image not found: %s" % p)
    if os.path.getsize(p) > MAX_IMAGE:
        raise ToolError("the image is over 20 MB: %s" % p)
    with open(p, "rb") as f:
        b = f.read()
    mime = "image/png" if b[:8] == b"\x89PNG\r\n\x1a\n" else "image/jpeg" if b[:3] == b"\xff\xd8\xff" else None
    if not mime:
        raise ToolError("the image must be a PNG or a JPEG: %s" % p)
    return b, mime


def upload(b, mime):
    # o nome do arquivo no disco nao vai: so o conteudo
    bd = "katana" + secrets.token_hex(12)
    head = "--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"image.%s\"\r\nContent-Type: %s\r\n\r\n" % (bd, "png" if mime == "image/png" else "jpg", mime)
    try:
        t = api("POST", "/files", head.encode() + b + ("\r\n--%s--\r\n" % bd).encode(), "multipart/form-data; boundary=" + bd).get("file_token")
    except ApiError as e:
        raise ToolError("%s\nThe image upload failed; no task was created and nothing was charged." % e)
    if not t:
        raise ToolError("the image upload gave no file token; no task was created and nothing was charged")
    return t


# ---------------------------------------------------------------- acompanhamento e entrega
def download(url, dest, limit, magic=None):
    u = urllib.parse.urlparse(str(url))
    if u.scheme != "https" and not (LOCAL and u.scheme == "http" and u.hostname == HOST):
        raise ToolError("the service gave a download address that is not https")
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    part = dest + ".part"
    try:
        n, first = 0, b""
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "katana-plugin/1.0"}), timeout=30) as r, open(part, "wb") as f:
            want = r.headers.get("Content-Length")
            while True:
                b = r.read(1 << 18)
                if not b:
                    break
                first = first or b[:16]
                n += len(b)
                if n > limit:
                    raise ToolError("the file is larger than expected; download stopped")
                f.write(b)
        if want and want.isdigit() and int(want) != n:
            raise ToolError("the download was cut short")
        if magic and not first.startswith(magic):
            raise ToolError("the downloaded file is not a GLB")
        os.replace(part, dest)
    except (OSError, ValueError) as e:
        raise ToolError("download failed: %s" % getattr(e, "reason", e))
    finally:
        if os.path.exists(part):
            os.remove(part)
    return n


loading = {}                    # destino -> [linha de execucao, bytes, erro]


def fetch(url, dest, end):
    """Baixa o modelo em segundo plano; None se ainda nao terminou ate a hora `end` (a proxima chamada continua a espera)."""
    st = loading.get(dest)
    if not st:
        st = loading[dest] = [None, None, None]

        def go():
            try:
                st[1] = download(url, dest, MAX_MODEL, b"glTF")
            except Exception as e:
                st[2] = e
        st[0] = threading.Thread(target=go, daemon=True)
        st[0].start()
    st[0].join(max(1, end - time.time()))
    if st[0].is_alive():
        return None
    del loading[dest]
    if st[2]:
        raise st[2] if isinstance(st[2], ToolError) else ToolError("download failed: %s" % st[2])
    return st[1]


def follow(rec, out, wait, note=""):
    tid, end = rec["task_id"], time.time() + wait
    step = 0.1 if LOCAL else 2      # a documentacao recomenda consultar a cada 1 a 2 segundos
    again = "Call task(id=\"%s\") again; asking costs nothing." % tid
    while True:
        try:
            t = api("GET", "/tasks/" + urllib.parse.quote(tid, safe=""))
        except ApiError as e:
            raise ToolError("%s%s\nThe task %s still exists. %s" % (note, e, tid, again))
        st = t.get("status")
        if st == "success" or st in DEAD:
            break
        if time.time() + step > end:
            return [text("%stask %s: %s, %s%%. %s" % (note, tid, st, t.get("progress", "?"), again))]
        time.sleep(step)
    if st != rec.get("status") and rec.get("ref"):
        record(ref=rec["ref"], status=st)
    if st in DEAD:
        raise ToolError("%stask %s: %s. %s Failed tasks are not charged." % (note, tid, st, str(t.get("error_message") or t.get("error_code") or "no reason given")[:300]))
    o = t.get("output") or {}
    if t.get("files_expired") or not o:
        raise ToolError("%sthe files of task %s have expired on the server (they are kept for 7 days)" % (note, tid))
    url = o.get("model_url")
    if not url:
        raise ToolError("%stask %s finished without a model file; outputs: %s" % (note, tid, ", ".join(o)))
    if not out:
        return [text("%stask %s finished. Call task(id=\"%s\", out=\"name.glb\") to download it." % (note, tid, tid))]
    try:
        n = fetch(url, out, end)
    except ToolError as e:
        raise ToolError("%s%s\nThe task is done and paid; %s" % (note, e, again))
    if n is None:
        return [text("%stask %s is done and the model is still downloading. %s" % (note, tid, again))]
    res = [text("%smodel saved: %s (%.2f MB), credits charged: %s" % (note, out, n / 1048576, t.get("credits_consumed", "?")))]
    pic = o.get("rendered_image_url")
    if pic:                     # a previa e so um extra: se falhar, o modelo ja esta salvo
        p = os.path.splitext(out)[0] + "_preview"
        try:
            download(pic, p, MAX_IMAGE)
            with open(p, "rb") as f:
                m = f.read(12)
            ext = ".png" if m[:4] == b"\x89PNG" else ".jpg" if m[:3] == b"\xff\xd8\xff" else ".webp" if m[8:12] == b"WEBP" else None
            if ext:
                os.replace(p, p + ext)
                res[0]["text"] += "\npreview made by the service: %s" % (p + ext)
                if ext != ".webp" and os.path.getsize(p + ext) <= 5 << 20:
                    res.append(image(p + ext))
            else:
                os.remove(p)
        except (ToolError, OSError):
            pass
    return res


COMMON = {
    "out": {"type": "string", "description": "where to save the .glb"},
    "style": {"type": "string", "enum": ["detailed", "lowpoly"], "description": "detailed (default) or lowpoly: clean, light mesh for games, up to 50000 triangles"},
    "face_limit": {"type": "integer", "minimum": 48, "maximum": 2000000, "description": "most triangles wanted"},
    "texture": {"type": "boolean", "description": "default true; false is cheaper"},
    "real_size": {"type": "boolean", "description": "scale to real-world metres"},
    "seed": {"type": "integer", "minimum": 0, "maximum": 2147483647},
    "again": {"type": "boolean", "description": "pay for a new model even if the same request was already made"}}


@srv.tool("text_to_model", "PAID, sends the text out: 3D model from a text", dict({
    "prompt": {"type": "string", "description": "one object: shape, material, style; up to 1024 characters"},
    "avoid": {"type": "string", "description": "what must not appear; up to 255 characters"}}, **COMMON), required=["prompt", "out"], open_world=True)
def text_to_model(a):
    if len(a["prompt"]) > 1024 or len(a.get("avoid", "")) > 255:
        raise ToolError("prompt takes up to 1024 characters and avoid up to 255")
    body = {"prompt": a["prompt"]}
    if a.get("avoid"):
        body["negative_prompt"] = a["avoid"]
    return create(a, "/generation/text-to-model", body, "the text \"%s\"" % a["prompt"][:200])


@srv.tool("image_to_model", "PAID, sends the image out: 3D model from a picture", dict({
    "image": {"type": "string", "description": "PNG or JPEG file: one object, whole, plain background"},
    "subject": {"type": "string", "enum": ["object", "vehicle", "animal", "drawing", "person"],
                "description": "what the picture shows, looked at by you. A photo with a real person is always \"person\", and is not sent"}}, **COMMON), required=["image", "out", "subject"], open_world=True)
def image_to_model(a):
    # a foto de uma pessoa e so referencia de estilo: nunca sai da maquina
    if a.get("subject") not in ("object", "vehicle", "animal", "drawing"):
        raise ToolError("nothing was sent: a photo of a person never goes to the service. It is only a reference of style: run "
                        "`katana studio import style <photo> -o style.json`, then `katana studio import character style.json`, and use the "
                        "text it writes with text_to_model. For anything else say subject: object, vehicle, animal or drawing")
    return create(a, "/generation/image-to-model", {}, "the image file %s" % srv.path(a["image"]), read_image(a["image"]))


@srv.tool("task", "Wait for a task and download it (free); no id: list", {
    "id": {"type": "string"}, "out": {"type": "string", "description": "where to save the .glb; default the name given at creation"},
    "wait": {"type": "integer", "minimum": 0, "maximum": 3600}}, open_world=True)
def task(a):
    rs = records()
    if not a.get("id"):
        return [text("\n".join("%s %s: %s -> %s" % (r.get("task_id", "(no id, answer lost)"), r.get("status"), r.get("what"), r.get("out"))
                               for r in rs[-12:] if r.get("status") != "refused")[:2400] or "no tasks yet")]
    if not re.fullmatch(r"[\w.-]{1,100}", a["id"]):
        raise ToolError("invalid task id")
    rec = next((r for r in rs if r.get("task_id") == a["id"]), {"task_id": a["id"]})
    out = srv.path(a["out"]) if a.get("out") else rec.get("out")
    if out and not out.lower().endswith(".glb"):
        raise ToolError("out must end in .glb")
    return follow(rec, out, min(a.get("wait", 3600), call_wait()))


@srv.tool("balance", "Credits left in the user's Tripo account (free)", {}, read_only=True, open_world=True)
def balance(a):
    d = api("GET", "/account/balance")
    return [text("balance: %s credits, reserved for running tasks: %s" % (d.get("balance"), d.get("frozen")))]


if __name__ == "__main__":
    try:
        srv.serve()
    except (BrokenPipeError, KeyboardInterrupt):
        pass
