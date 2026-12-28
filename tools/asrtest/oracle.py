#!/usr/bin/env python3
"""Oracle of `katana asr` on tiny random models: every stage against float64 numpy written from the model's definition (not from the C code).
   python3 tools/asrtest/oracle.py ./katana [seeds]      (needs numpy; no real weights)"""
import json, os, struct, subprocess, sys, tempfile
import numpy as np

K = os.path.abspath(sys.argv[1]); SEEDS = int(sys.argv[2]) if len(sys.argv) > 2 else 6
fails = checks = 0
def check(name, ok, note=""):
    global fails, checks
    checks += 1; fails += not ok
    print(("ok   " if ok else "FAIL ") + name + (" " + note if note else ""), flush=True)
def close(name, got, want, lim):
    if got.shape != want.shape: return check(name, False, f"shape {got.shape} wanted {want.shape}")
    e = np.abs(got - want).max() / np.abs(want).max(); check(name, bool(e <= lim), f"{e:.1e} (limit {lim:.0e})")

# ---- tokens: 256 bytes as visible characters, then pairs
vis = [b for b in range(256) if 33 <= b <= 126 or 161 <= b <= 172 or b >= 174]
ch = {b: chr(b) for b in vis}
for i, b in enumerate(b for b in range(256) if b not in vis): ch[b] = chr(256 + i)
TOK = [bytes([b]) for b in range(256)] + [s.encode() for s in (" de", " que", "ção", " não", " o", " a", "ar", "er", " em", "os", "ã", " é")]
TOK += [b"x%d" % i for i in range(300 - len(TOK))]
EOT, SOT, LANGS, TRANSLATE, TRANSCRIBE, PREV, QUIET, NOTS = 300, 301, {"en": 302, "pt": 303, "es": 304}, 305, 306, 308, 309, 310
TB = NOTS + 1; VOC = TB + 1501; SUP = [1, 2, 7, 40, SOT, 307, PREV, QUIET]; BSUP = [32, EOT]

def model(d, seed, dim, heads, ff, ne, nd, nm, tctx, gain, actx=1500, one_file=True, dtype="F32"):
    r = np.random.default_rng(seed); w = {}
    def lin(n, o, i, bias=True, s=1.0):
        w[n + ".weight"] = r.normal(0, s / np.sqrt(i), (o, i))
        if bias: w[n + ".bias"] = r.normal(0, .1, o)
    def norm(n): w[n + ".weight"] = r.normal(1, .1, dim); w[n + ".bias"] = r.normal(0, .1, dim)
    w["model.encoder.conv1.weight"] = r.normal(0, .1, (dim, nm, 3)); w["model.encoder.conv1.bias"] = r.normal(0, .1, dim)
    w["model.encoder.conv2.weight"] = r.normal(0, .1, (dim, dim, 3)); w["model.encoder.conv2.bias"] = r.normal(0, .1, dim)
    w["model.encoder.embed_positions.weight"] = r.normal(0, .3, (actx, dim)); w["model.decoder.embed_positions.weight"] = r.normal(0, 1.0, (tctx, dim))
    w["model.decoder.embed_tokens.weight"] = r.normal(0, gain, (VOC, dim))
    for side, n in (("encoder", ne), ("decoder", nd)):
        norm(f"model.{side}.layer_norm")
        for l in range(n):
            p = f"model.{side}.layers.{l}."
            for a in ("self_attn", "encoder_attn")[:1 + (side == "decoder")]:
                for q in "qkv": lin(p + a + f".{q}_proj", dim, dim, q != "k", 2.0)
                lin(p + a + ".out_proj", dim, dim, s=2.0); norm(p + a + "_layer_norm")
            lin(p + "fc1", ff, dim, s=2.0); lin(p + "fc2", dim, ff, s=2.0); norm(p + "final_layer_norm")
    os.makedirs(d)
    names = sorted(w); parts = [names] if one_file else [names[::2], names[1::2]]
    for k, part in enumerate(parts):
        h, off, blob = {}, 0, []
        for n in part:
            b = w[n].astype("<f2" if dtype == "F16" else "<f4").tobytes(); h[n] = {"dtype": dtype, "shape": list(w[n].shape), "data_offsets": [off, off + len(b)]}; off += len(b); blob.append(b)
        j = json.dumps(h).encode(); j += b" " * (-len(j) % 8)
        open(f"{d}/model-{k}.safetensors", "wb").write(struct.pack("<Q", len(j)) + j + b"".join(blob))
    json.dump({"model_type": "whisper", "activation_function": "gelu", "num_mel_bins": nm, "d_model": dim, "encoder_attention_heads": heads, "decoder_attention_heads": heads,
               "encoder_ffn_dim": ff, "decoder_ffn_dim": ff, "encoder_layers": ne, "decoder_layers": nd, "max_source_positions": actx, "max_target_positions": tctx, "vocab_size": VOC}, open(d + "/config.json", "w"))
    json.dump({"decoder_start_token_id": SOT, "eos_token_id": EOT, "prev_sot_token_id": PREV, "no_timestamps_token_id": NOTS, "task_to_id": {"translate": TRANSLATE, "transcribe": TRANSCRIBE},
               "lang_to_id": {f"<|{k}|>": v for k, v in LANGS.items()}, "suppress_tokens": SUP, "begin_suppress_tokens": BSUP}, open(d + "/generation_config.json", "w"))
    json.dump({"".join(ch[b] for b in t): i for i, t in enumerate(TOK)}, open(d + "/vocab.json", "w"))
    # what the converter stores: matrices rounded to 16 bits (from the 32 bits of the file, two roundings), except positions; vectors in 32 bits
    f = {n: (v.astype("f2") if dtype == "F16" else v.astype("f4").astype("f2") if v.ndim > 1 and "positions" not in n else v.astype("f4")).astype("f8") for n, v in w.items()}
    return {"w": f, "heads": heads, "ne": ne, "nd": nd, "nm": nm, "tctx": tctx, "actx": actx}

# ---- the reference
def filters(nm):
    mel = lambda f: np.where(f < 1000, 3 * f / 200, 15 + 27 * np.log(np.maximum(f, 1) / 1000) / np.log(6.4))
    hz = lambda m: np.where(m < 15, 200 * m / 3, 1000 * np.exp(np.log(6.4) * (m - 15) / 27))
    e = hz(np.linspace(0, mel(np.array(8000.)), nm + 2)); f = np.linspace(0, 8000, 201)
    t = np.stack([np.maximum(0, np.minimum((f - e[i]) / (e[i + 1] - e[i]), (e[i + 2] - f) / (e[i + 2] - e[i + 1]))) * 2 / (e[i + 2] - e[i]) for i in range(nm)])
    return t.astype("f4").astype("f8")
def mel(x, nm, frames):
    n = frames * 160; x = np.pad(x[:n], (0, max(0, n - len(x)))).astype("f8"); x = np.pad(x, 200, mode="reflect")
    win = np.hanning(401)[:400]
    s = np.lib.stride_tricks.sliding_window_view(x, 400)[::160][:frames] * win
    m = np.log10(np.maximum((np.abs(np.fft.rfft(s, axis=1)) ** 2) @ filters(nm).T, 1e-10))
    return (np.maximum(m, m.max() - 8) + 4) / 4
from math import erf
def gelu(x):      # exact: x * normal cdf
    f = np.vectorize(erf, otypes=[float]); return x * .5 * (1 + f(x / np.sqrt(2)))
def soft(x): e = np.exp(x - x.max(-1, keepdims=True)); return e / e.sum(-1, keepdims=True)
class Ref:
    def __init__(s, m): s.m = m; s.w = m["w"]
    def lin(s, n, x): y = x @ s.w[n + ".weight"].T; return y + s.w[n + ".bias"] if n + ".bias" in s.w else y
    def norm(s, n, x): c = x - x.mean(-1, keepdims=True); return c / np.sqrt((c ** 2).mean(-1, keepdims=True) + 1e-5) * s.w[n + ".weight"] + s.w[n + ".bias"]
    def att(s, n, x, y, causal=False):
        h = s.m["heads"]; cut = lambda z: z.reshape(len(z), h, -1).transpose(1, 0, 2)
        q, k, v = cut(s.lin(n + ".q_proj", x)), cut(s.lin(n + ".k_proj", y)), cut(s.lin(n + ".v_proj", y))
        a = q @ k.transpose(0, 2, 1) / np.sqrt(q.shape[-1])
        if causal: a = np.where(np.tri(len(x), dtype=bool), a, -np.inf)
        return s.lin(n + ".out_proj", (soft(a) @ v).transpose(1, 0, 2).reshape(len(x), -1))
    def conv(s, n, x, step):      # x[time][channel]
        p = np.pad(x, ((1, 1), (0, 0))); W = s.w[n + ".weight"]
        return sum(p[k:len(p) - 2 + k:step] @ W[:, :, k].T for k in range(3)) + s.w[n + ".bias"]
    def ffn(s, p, x): return x + s.lin(p + "fc2", gelu(s.lin(p + "fc1", s.norm(p + "final_layer_norm", x))))
    def encode(s, m):
        x = gelu(s.conv("model.encoder.conv2", gelu(s.conv("model.encoder.conv1", m, 1)), 2)) + s.w["model.encoder.embed_positions.weight"]
        for l in range(s.m["ne"]):
            p = f"model.encoder.layers.{l}."; h = s.norm(p + "self_attn_layer_norm", x); x = s.ffn(p, x + s.att(p + "self_attn", h, h))
        return s.norm("model.encoder.layer_norm", x)
    def decode(s, t, enc):        # no cache: all the tokens again
        E = s.w["model.decoder.embed_tokens.weight"]; x = E[t] + s.w["model.decoder.embed_positions.weight"][:len(t)]
        for l in range(s.m["nd"]):
            p = f"model.decoder.layers.{l}."; h = s.norm(p + "self_attn_layer_norm", x); x = x + s.att(p + "self_attn", h, h, True)
            x = s.ffn(p, x + s.att(p + "encoder_attn", s.norm(p + "encoder_attn_layer_norm", x), enc))
        return s.norm("model.decoder.layer_norm", x) @ E.T
def logsoft(x): f = x[np.isfinite(x)]; return x - (f.max() + np.log(np.exp(f - f.max()).sum()))
def rules(lg, t):
    lg = lg.copy(); lg[SUP] = -np.inf; lg[EOT + 1:TB] = -np.inf
    if not t: lg[BSUP] = -np.inf; lg[:TB] = -np.inf; lg[TB + 51:] = -np.inf
    st = [i >= TB for i in t]
    if st and st[-1]:
        if len(st) < 2 or st[-2]: lg[TB:] = -np.inf          # a pair is complete (or the text just started): text now
        else: lg[:EOT] = -np.inf                              # one closed a stretch: open the next one, or end
    said = [i for i in t if i >= TB]
    if said: lg[TB:said[-1] + (0 if st[-1] and len(st) > 1 and not st[-2] else 1)] = -np.inf
    lp = logsoft(lg)
    with np.errstate(divide="ignore"): total = np.log(np.exp(lp[TB:]).sum())
    if total > lp[:TB].max(): lg[:TB] = -np.inf; lp = logsoft(lg)
    return lp
def text(t):
    b, o, i = b"".join(TOK[k] for k in t if k < len(TOK)), "", 0
    while i < len(b):
        for k in (1, 2, 3, 4):
            try: o += b[i:i + k].decode(); i += k; break
            except UnicodeDecodeError: pass
        else: o += "\ufffd"; i += 1
    return o.strip("".join(map(chr, range(33))))
def transcribe(R, x, lang, context=False, translate=False):
    segs, at, hist, stats = [], 0, [], {"pairs": 0, "whole": 0, "windows": 0}; tctx, full = R.m["tctx"], 2 * R.m["actx"]; dur = len(x) / 16000
    while at + 10 <= len(x) // 160:
        size = min(full, len(x) // 160 - at); part = x[at * 160:]
        if np.abs(part[:size * 160]).max() < 1e-4: at += size; continue
        stats["windows"] += 1
        enc = R.encode(mel(part, R.m["nm"], full))
        if lang is None: l = R.decode([SOT], enc)[-1]; lang = max(LANGS, key=lambda k: l[LANGS[k]])
        pre = ([PREV] + hist[-(tctx // 2 - 1):] if context and hist else []) + [SOT, LANGS[lang], TRANSLATE if translate else TRANSCRIBE]
        t, tot = [], 0.
        while len(t) < min(tctx // 2, tctx - len(pre)):
            lp = rules(R.decode(pre + t, enc)[-1], t); k = int(lp.argmax()); tot += lp[k]
            if k == EOT: break
            t.append(k)
        avg = tot / (len(t) + 1); st = [i >= TB for i in t]; tm = lambda i: (t[i] - TB) * .02
        cuts = [i for i in range(1, len(t)) if st[i] and st[i - 1]]; single = len(t) >= 2 and st[-1] and not st[-2]; base = at * .01; step = size; out = []
        if cuts:
            stats["pairs"] += 1
            if single: cuts.append(len(t))
            for a, b in zip([0] + cuts, cuts): out.append((base + tm(a), base + tm(b - 1), t[a:b]))
            if not single: step = 2 * (t[cuts[-1] - 1] - TB)
        else:
            stats["whole"] += 1
            late = [i for i in range(1, len(t)) if st[i]]; end = tm(late[-1]) if late and t[late[-1]] > TB else size * .01
            out.append((base + (tm(0) if t and st[0] else 0), base + end, t))
        for a, b, k in out:
            b = min(b, dur)
            if text(k) and b > a: segs.append((a, b, text(k), avg))
        hist += t
        at += step if 0 < step <= size else size
    return lang, segs, stats

def wav(p, x, rate=16000):
    d = np.clip(np.rint(x * 32768), -32768, 32767).astype("<i2").tobytes()
    open(p, "wb").write(b"RIFF" + struct.pack("<I", 36 + len(d)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) + b"data" + struct.pack("<I", len(d)) + d)
    return np.frombuffer(d, "<i2").astype("f8") / 32768
def sound(sec, seed):
    r = np.random.default_rng(seed); n = int(sec * 16000); t = np.arange(n) / 16000
    f = 120 + 60 * np.sin(2 * np.pi * .7 * t); ph = 2 * np.pi * np.cumsum(f) / 16000
    return (sum(np.sin(k * ph) / k for k in range(1, 12)) * .15 * (np.sin(2 * np.pi * 1.3 * t) > -.4) + r.normal(0, .01, n))
def run(*a, env=None): return subprocess.run([K, "asr", *a], capture_output=True, env=dict(os.environ, **(env or {})))

with tempfile.TemporaryDirectory(dir=os.environ.get("ASR_TMP")) as D:
    # seed 0 has the real 30 s window; the others a short one, so that many windows are compared in little time
    shapes = [dict(dim=48, heads=3, ff=96, ne=2, nd=2, nm=80), dict(dim=64, heads=4, ff=256, ne=3, nd=1, nm=128)]
    tot = {"pairs": 0, "whole": 0, "windows": 0}
    for s in range(SEEDS):
        c = shapes[s % 2]; A = 150 if s else 1500; m = model(f"{D}/m{s}", s, tctx=64, actx=A, gain=(.5, 1., 2.)[s % 3], one_file=s % 4 < 2, dtype=("F32", "F16")[s // 2 % 2], **c); R = Ref(m); g = f"{D}/m{s}.gguf"
        r = run("convert", f"{D}/m{s}", g); check(f"seed {s}: convert", r.returncode == 0, r.stderr.decode()[:300])
        sec = (3.3, 6, 11.7, 9.99)[s % 4]; x = wav(f"{D}/a.wav", sound(sec, s))
        toks = [SOT, 303, TRANSCRIBE, TB, 70, 80, 90, 256, TB + 40, TB + 40, 33, 99]
        for wide in ("1", "0"):
            os.makedirs(f"{D}/o", exist_ok=True)
            r = run("stages", g, f"{D}/a.wav", f"{D}/o", ",".join(map(str, toks)), env={"KATANA_QN_512": wide}); check(f"seed {s}: stages", r.returncode == 0, r.stderr.decode()[:300])
            rd = lambda n, *sh: np.fromfile(f"{D}/o/{n}.f32", "<f4").astype("f8").reshape(*sh)
            tag = f"seed {s} ({'512' if wide == '1' else '256'} bits): "
            M = mel(x, c["nm"], 2 * A); E = R.encode(M); L = R.decode(toks, E)
            close(tag + "samples", rd("pcm", -1), x, 1e-7); close(tag + "mel", rd("mel", 2 * A, -1), M, 1e-6)
            close(tag + "encoder", rd("enc", A, -1), E, 2e-5); G = rd("logits", -1, VOC)
            close(tag + "decoder, one token at a time", G[:len(toks)], L, 2e-5); close(tag + "decoder, all at once", G[len(toks):], L[[-1, 0]], 2e-5)
        for opt, kw in ((["--lang", "pt-BR"], dict(lang="pt")), ([], dict(lang=None)), (["--lang", "en", "--context", "--translate"], dict(lang="en", context=True, translate=True))):
            r = run("run", f"{D}/a.wav", "--model", g, "--no-fallback", "--format", "json", *opt)
            try: j = json.loads(r.stdout)
            except ValueError as e: check(f"seed {s}: json", False, f"{e}: {r.stderr[:300]}"); continue
            lang, segs, st = transcribe(R, x, **kw)
            for k in tot: tot[k] += st[k]
            got = [(q["start"], q["end"], q["text"], q["logprob"]) for q in j["segments"]]
            ok = j["language"] == lang and len(got) == len(segs) and all(abs(a[0] - b[0]) < 2e-3 and abs(a[1] - b[1]) < 2e-3 and a[2] == b[2] and abs(a[3] - b[3]) < 2e-3 for a, b in zip(got, segs))
            check(f"seed {s}: text of {sec} s {' '.join(opt) or 'auto'}", ok, f"{lang}, {len(segs)} stretches, {st['windows']} windows" + ("" if ok else f"\n  got  {j['language']} {got[:4]}\n  want {segs[:4]}"))
    check("both kinds of window were seen", tot["pairs"] > 0 and tot["whole"] > 0, str(tot))
    # whole path with resampling, retries, formats and errors
    g = f"{D}/m0.gguf"; wav(f"{D}/b.wav", np.interp(np.arange(44100 * 5) / 44100, np.arange(80000) / 16000, sound(5, 3)), 44100)
    a = run("run", f"{D}/b.wav", "--model", g, "--lang", "pt", "--format", "json"); b = run("run", f"{D}/b.wav", "--model", g, "--lang", "pt", "--format", "json")
    check("44100 Hz with retries: valid JSON, same answer twice", a.returncode == 0 and a.stdout == b.stdout and "segments" in json.loads(a.stdout))
    wav(f"{D}/z.wav", np.zeros(16000 * 40)); r = run("run", f"{D}/z.wav", "--model", g); check("silence gives no text", r.returncode == 0 and r.stdout == b"", str(r))
    for f, h in (("srt", "1\n00:00:0"), ("vtt", "WEBVTT\n\n00:00:0"), ("times", "[00:0")):
        r = run("run", f"{D}/a.wav", "--model", f"{D}/m1.gguf", "--no-fallback", "--lang", "pt", "--format", f, "--out", f"{D}/o.{f}"); t = open(f"{D}/o.{f}", encoding="utf-8").read()
        check(f"format {f}", r.returncode == 0 and t.startswith(h), t[:80])
    r = subprocess.run([K, "asr", "run", "-", "--model", g, "--no-fallback"], stdin=open(f"{D}/a.wav", "rb"), capture_output=True); check("audio from standard input", r.returncode == 0)
    for n, a, w in (("unknown language", ["run", f"{D}/a.wav", "--model", g, "--lang", "xx"], b"does not know the language"), ("not a WAV", ["run", g, "--model", g], b"not a WAV"),
                    ("no model", ["run", f"{D}/a.wav", "--model", f"{D}/none.gguf"], b"cannot open"), ("damaged folder", ["convert", D, f"{D}/x.gguf"], b"config.json")):
        r = run(*a); check("error: " + n, r.returncode == 1 and w in r.stderr, r.stderr.decode()[:200])
    b = open(g, "rb").read(); open(f"{D}/cut.gguf", "wb").write(b[:len(b) - 5000]); r = run("run", f"{D}/a.wav", "--model", f"{D}/cut.gguf"); check("error: model cut short", r.returncode == 1 and b"cut short" in r.stderr, r.stderr.decode()[:200])
print(f"{checks} checks, {fails} failed"); sys.exit(fails != 0)
