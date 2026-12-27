"""Referencia em numpy do Krea 2 inteiro (texto, transformador, amostrador, VAE), em modelos minusculos de pesos aleatorios.

Escreve em <pasta>:
  model/            a mesma arvore do modelo de verdade (model_index.json, text_encoder/, tokenizer/, vae/), com os mesmos nomes de
                    tensores e formas de 5 dimensoes no VAE, para passar pelos conversores do katana
  tiny.gguf         o transformador minusculo de tiny_ref.py
  prompt.txt, noise.bin, meta_*.bin, vae_z.bin e as saidas esperadas (ref_*.bin)
Tudo aqui esta escrito de novo a partir da arquitetura, sem codigo do katana: RoPE de tres eixos intercalados no texto (mesmo com as tres
posicoes iguais), convolucoes 3D causais de verdade no VAE. O teste pega erro de codigo; nao prova que a leitura da arquitetura esta certa.

uso: python3 tools/krea/tiny_pipe_ref.py <pasta>
     python3 tools/krea/tiny_pipe_ref.py --vae <pasta vae/ real ou nao> <pasta> <h> <w>     so a referencia do VAE, com os pesos dessa pasta
     python3 tools/krea/tiny_pipe_ref.py --ids <tokenizer.json> "<prompt>"                  os ids do modelo de conversa
"""
import json, os, re, struct, sys
import numpy as np
f32, f64 = np.float32, np.float64

# ---------- safetensors ----------
def st_write(path, T, dtype):
    """T: nome -> float32. BF16: os valores ja tem de caber nele (bf16_exact)"""
    head, off, blobs = {}, 0, []
    for n, a in T.items():
        raw = a.astype(f32).tobytes() if dtype == "F32" else (a.astype(f32).reshape(-1).view(np.uint32) >> 16).astype(np.uint16).tobytes()
        head[n] = {"dtype": dtype, "shape": list(a.shape), "data_offsets": [off, off + len(raw)]}
        blobs.append(raw); off += len(raw)
    h = json.dumps(head).encode(); h += b" " * (-len(h) % 8)
    with open(path, "wb") as f:
        f.write(struct.pack("<Q", len(h)) + h)
        for b in blobs: f.write(b)
def st_read(path, keep):
    with open(path, "rb") as f:
        n = struct.unpack("<Q", f.read(8))[0]; head = json.loads(f.read(n)); out = {}
        for k, e in head.items():
            if k == "__metadata__" or not keep(k): continue
            assert e["dtype"] == "F32", k
            f.seek(8 + n + e["data_offsets"][0]); a, b = e["data_offsets"]
            out[k] = np.frombuffer(f.read(b - a), dtype=f32).reshape(e["shape"])
    return out
def bf16_exact(a):
    """trunca em bf16 e zera o que e pequeno demais: assim bf16 -> f16 e exato e a referencia usa os mesmos pesos do katana"""
    a = (a.astype(f32).reshape(-1).view(np.uint32) & 0xFFFF0000).view(f32).reshape(a.shape).copy()
    a[np.abs(a) < 2.0 ** -10] = 0
    return a

# ---------- tokenizador (BPE de bytes; o regex so cobre texto ASCII) ----------
def byte_map():
    bs = list(range(33, 127)) + list(range(161, 173)) + list(range(174, 256)); cs = bs[:]; n = 0
    for b in range(256):
        if b not in bs: bs.append(b); cs.append(256 + n); n += 1
    return {b: chr(c) for b, c in zip(bs, cs)}
PRE = re.compile(r"(?i:'s|'t|'re|'ve|'m|'ll|'d)|[^\r\nA-Za-z0-9]?[A-Za-z]+|[0-9]| ?[^\sA-Za-z0-9]+[\r\n]*|\s*[\r\n]+|\s+(?!\S)|\s+")
def bpe_ids(tj, text):
    vocab = tj["model"]["vocab"]; bm = byte_map()
    rank = {tuple(m.split(" ") if isinstance(m, str) else m): i for i, m in enumerate(tj["model"]["merges"])}
    special = {t["content"]: t["id"] for t in tj["added_tokens"]}
    out = []
    for part in re.split("(" + "|".join(re.escape(t) for t in sorted(special, key=len, reverse=True)) + ")", text):
        if part in special: out.append(special[part]); continue
        for w in PRE.findall(part):
            s = [bm[b] for b in w.encode()]
            while len(s) > 1:
                r, i = min((rank.get((s[i], s[i + 1]), 1 << 60), i) for i in range(len(s) - 1))
                if r == 1 << 60: break
                s[i:i + 2] = [s[i] + s[i + 1]]
            out += [vocab[x] for x in s]
    return out
SYS = ("<|im_start|>system\nDescribe the image by detailing the color, shape, size, texture, quantity, text, spatial relationships of the objects "
       "and background:<|im_end|>\n<|im_start|>user\n")
END = "<|im_end|>\n<|im_start|>assistant\n"

# ---------- texto: Qwen3-VL so com texto ----------
def text_states(W, c, ids, taps):
    D, H, KV, hd, eps = c["hidden_size"], c["num_attention_heads"], c["num_key_value_heads"], c["head_dim"], c["rms_norm_eps"]
    rp = c["rope_parameters"]; n = len(ids)
    def rms(x, w): return x / np.sqrt(np.mean(x * x, axis=-1, keepdims=True) + eps) * w
    inv = 1.0 / rp["rope_theta"] ** (np.arange(0, hd, 2, dtype=f64) / hd)
    fr = np.stack([np.arange(n, dtype=f64)[:, None] * inv[None, :]] * 3)           # [eixo t, h, w][n][hd/2]: so texto, a mesma posicao nos tres
    ang = fr[0].copy()
    for ax, off in ((1, 1), (2, 2)):                                               # secoes intercaladas: t h w t h w ... t t
        idx = np.arange(off, rp["mrope_section"][ax] * 3, 3); ang[:, idx] = fr[ax][:, idx]
    cs, sn = np.cos(np.concatenate([ang, ang], 1))[:, None], np.sin(np.concatenate([ang, ang], 1))[:, None]
    def rot(x): return x * cs + np.concatenate([-x[..., hd // 2:], x[..., :hd // 2]], -1) * sn
    x = W["language_model.embed_tokens.weight"].astype(f64)[ids]; hs = [x]
    for l in range(max(taps)):
        w = lambda k: W["language_model.layers.%d.%s.weight" % (l, k)].astype(f64)
        h = rms(x, w("input_layernorm"))
        q = rot(rms((h @ w("self_attn.q_proj").T).reshape(n, H, hd), w("self_attn.q_norm")))
        k = rot(rms((h @ w("self_attn.k_proj").T).reshape(n, KV, hd), w("self_attn.k_norm")))
        v = (h @ w("self_attn.v_proj").T).reshape(n, KV, hd)
        k, v = np.repeat(k, H // KV, 1), np.repeat(v, H // KV, 1)
        sc = np.einsum("qhd,khd->hqk", q, k) / np.sqrt(hd)
        sc[:, np.triu(np.ones((n, n), bool), 1)] = -np.inf                          # causal
        sc = np.exp(sc - sc.max(-1, keepdims=True)); sc /= sc.sum(-1, keepdims=True)
        x = x + np.einsum("hqk,khd->qhd", sc, v).reshape(n, H * hd) @ w("self_attn.o_proj").T
        h = rms(x, w("post_attention_layernorm")); g = h @ w("mlp.gate_proj").T
        x = x + (g / (1 + np.exp(-g)) * (h @ w("mlp.up_proj").T)) @ w("mlp.down_proj").T
        hs.append(x)
    return np.stack([hs[t] for t in taps], 1)                                       # [n][camadas][D]

# ---------- VAE: x [C][T][H][W], com T = 1 ----------
def conv3(W, name, x):
    w, b = W[name + ".weight"].astype(f64), W[name + ".bias"].astype(f64)
    kt, kh, kw = w.shape[2:]; C, T, H, WW = x.shape
    p = np.zeros((C, T + kt - 1, H + kh - 1, WW + kw - 1)); p[:, kt - 1:, kh // 2:kh // 2 + H, kw // 2:kw // 2 + WW] = x      # tempo: zeros so antes
    y = np.zeros((w.shape[0], T, H, WW))
    for a in range(kt):
        for i in range(kh):
            for j in range(kw): y += np.tensordot(w[:, :, a, i, j], p[:, a:a + T, i:i + H, j:j + WW], 1)
    return y + b[:, None, None, None]
def conv2(W, name, x):
    return conv3({"c.weight": W[name + ".weight"][:, :, None], "c.bias": W[name + ".bias"]}, "c", x)
def vnorm(W, name, x):
    return x / np.maximum(np.sqrt((x * x).sum(0, keepdims=True)), 1e-12) * np.sqrt(x.shape[0]) * W[name + ".gamma"].astype(f64).reshape(-1, 1, 1, 1)
def vsilu(x): return x / (1 + np.exp(-x))
def vres(W, p, x):
    h = conv3(W, p + ".conv1", vsilu(vnorm(W, p + ".norm1", x))); h = conv3(W, p + ".conv2", vsilu(vnorm(W, p + ".norm2", h)))
    return h + (conv3(W, p + ".conv_shortcut", x) if p + ".conv_shortcut.weight" in W else x)
def vattn(W, p, x):
    C, T, H, WW = x.shape
    q, k, v = np.split(conv2(W, p + ".to_qkv", vnorm(W, p + ".norm", x)).reshape(3 * C, -1).T, 3, axis=1)
    s = q @ k.T / np.sqrt(C); s = np.exp(s - s.max(-1, keepdims=True)); s /= s.sum(-1, keepdims=True)
    return x + conv2(W, p + ".proj", (s @ v).T.reshape(C, T, H, WW))
def vae_decode(W, z):
    """z [h][w][16] sem a normalizacao -> [H][W][3]"""
    x = conv3(W, "decoder.conv_in", conv3(W, "post_quant_conv", z.astype(f64).transpose(2, 0, 1)[:, None]))
    x = vres(W, "decoder.mid_block.resnets.0", x); x = vattn(W, "decoder.mid_block.attentions.0", x); x = vres(W, "decoder.mid_block.resnets.1", x)
    b = 0
    while "decoder.up_blocks.%d.resnets.0.conv1.weight" % b in W:
        r = 0
        while "decoder.up_blocks.%d.resnets.%d.conv1.weight" % (b, r) in W: x = vres(W, "decoder.up_blocks.%d.resnets.%d" % (b, r), x); r += 1
        u = "decoder.up_blocks.%d.upsamplers.0.resample.1" % b
        if u + ".weight" in W: x = conv2(W, u, x.repeat(2, 2).repeat(2, 3))      # um quadro: a time_conv nao atua
        b += 1
    x = conv3(W, "decoder.conv_out", vsilu(vnorm(W, "decoder.norm_out", x)))[:, 0].transpose(1, 2, 0)
    print("VAE de referencia: |saida| max %.3f, %.1f%% fora de [-1, 1]" % (np.abs(x).max(), 100 * np.mean(np.abs(x) > 1)))
    return np.clip(x, -1, 1)

# ---------- modelos minusculos ----------
def tiny_text(rng, D):
    c = {"hidden_size": D, "intermediate_size": 48, "num_attention_heads": 4, "num_key_value_heads": 2, "head_dim": 8, "num_hidden_layers": 5, "vocab_size": 300,
         "rms_norm_eps": 1e-6, "rope_parameters": {"mrope_interleaved": True, "mrope_section": [2, 1, 1], "rope_theta": 5000000, "rope_type": "default"}}
    W = {}
    def m(n, a, b): W[n + ".weight"] = bf16_exact(rng.standard_normal((a, b)) / np.sqrt(b))
    def v(n, a): W[n + ".weight"] = bf16_exact(1 + 0.2 * rng.standard_normal(a))
    m("language_model.embed_tokens", 300, D)
    for l in range(5):
        p = "language_model.layers.%d." % l
        m(p + "self_attn.q_proj", 32, D); m(p + "self_attn.k_proj", 16, D); m(p + "self_attn.v_proj", 16, D); m(p + "self_attn.o_proj", D, 32)
        m(p + "mlp.gate_proj", 48, D); m(p + "mlp.up_proj", 48, D); m(p + "mlp.down_proj", D, 48)
        v(p + "self_attn.q_norm", 8); v(p + "self_attn.k_norm", 8); v(p + "input_layernorm", D); v(p + "post_attention_layernorm", D)
    v("language_model.norm", D); m("visual.merger.linear_fc1", 8, 8)                 # estes o conversor tem de deixar de fora
    return c, W
def tiny_tokenizer():
    vocab = {ch: i for i, ch in enumerate(byte_map().values())}; merges = []
    for a, b in (("t", "h"), ("th", "e"), ("\u0120", "s"), ("\u0120s", "n"), ("o", "w"), ("i", "n"), ("in", "g"), ("\u0120", "the")):
        merges.append(a + " " + b); vocab[a + b] = len(vocab)
    return {"model": {"type": "BPE", "vocab": vocab, "merges": merges},
            "added_tokens": [{"id": len(vocab) + i, "content": t, "special": True} for i, t in enumerate(("<|endoftext|>", "<|im_start|>", "<|im_end|>"))]}
def tiny_vae(rng):
    W, B, Z = {}, 8, 16
    def conv(n, o, i, k, g=1.0): W[n + ".weight"] = (rng.standard_normal((o, i) + k) * g / np.sqrt(i * np.prod(k))).astype(f32); W[n + ".bias"] = (rng.standard_normal(o) * 0.05).astype(f32)
    def gam(n, c, nd=3): W[n + ".gamma"] = (1 + 0.2 * rng.standard_normal((c,) + (1,) * nd)).astype(f32)
    def res(p, i, o):
        gam(p + ".norm1", i); conv(p + ".conv1", o, i, (3, 3, 3)); gam(p + ".norm2", o); conv(p + ".conv2", o, o, (3, 3, 3))
        if i != o: conv(p + ".conv_shortcut", o, i, (1, 1, 1))
    conv("post_quant_conv", Z, Z, (1, 1, 1)); conv("quant_conv", 2 * Z, 2 * Z, (1, 1, 1)); conv("encoder.conv_in", B, 3, (3, 3, 3))
    top = 4 * B; conv("decoder.conv_in", top, Z, (3, 3, 3))
    res("decoder.mid_block.resnets.0", top, top); res("decoder.mid_block.resnets.1", top, top)
    a = "decoder.mid_block.attentions.0"; gam(a + ".norm", top, 2); conv(a + ".to_qkv", 3 * top, top, (1, 1)); conv(a + ".proj", top, top, (1, 1))
    cin = top
    for b, cout in enumerate((4 * B, 4 * B, 2 * B, B)):
        for r in range(3): res("decoder.up_blocks.%d.resnets.%d" % (b, r), cin if r == 0 else cout, cout)
        if b < 3: conv("decoder.up_blocks.%d.upsamplers.0.resample.1" % b, cout // 2, cout, (3, 3))
        if b < 2: conv("decoder.up_blocks.%d.upsamplers.0.time_conv" % b, 2 * cout, cout, (3, 1, 1))
        cin = cout // 2
    gam("decoder.norm_out", B); conv("decoder.conv_out", 3, B, (3, 3, 3), 0.4)
    return W

def vae_ref(W, d, z):
    np.array(z.shape[:2], f32).tofile(os.path.join(d, "meta_vae.bin")); z.astype(f32).tofile(os.path.join(d, "vae_z.bin"))
    vae_decode(W, z.astype(f32)).astype(f32).tofile(os.path.join(d, "ref_vae_rgb.bin"))

def main():
    a = sys.argv[1:]
    if a and a[0] == "--ids":
        tj = json.load(open(a[1], encoding="utf-8")); s = bpe_ids(tj, SYS + a[2] + END)
        print(len(bpe_ids(tj, SYS)), "da instrucao,", len(bpe_ids(tj, END)), "do fim,", len(s), "no total:", s); return
    if a and a[0] == "--vae":
        os.makedirs(a[2], exist_ok=True); c = json.load(open(os.path.join(a[1], "config.json")))
        W = st_read(os.path.join(a[1], "diffusion_pytorch_model.safetensors"), lambda k: k.startswith(("decoder.", "post_quant_conv.")))
        z = np.random.default_rng(5).standard_normal((int(a[3]), int(a[4]), c["z_dim"])) * c["latents_std"] + c["latents_mean"]
        vae_ref(W, a[2], z); return
    import tiny_ref as K                                                            # o transformador minusculo, de pesos fixos
    d = a[0]; m = os.path.join(d, "model"); rng = np.random.default_rng(99)
    for s in ("text_encoder", "tokenizer", "vae"): os.makedirs(os.path.join(m, s), exist_ok=True)
    def dump(name, x): np.asarray(x, dtype=f32).tofile(os.path.join(d, name))
    def js(name, o): json.dump(o, open(os.path.join(m, name), "w", encoding="utf-8"))
    taps = [1, 3, 4]; assert len(taps) == K.TLAYERS and K.INCH == 64
    tc, TW = tiny_text(rng, K.TDIM); tok = tiny_tokenizer(); VW = tiny_vae(rng)
    mean, std = rng.standard_normal(16) * 0.5, 1 + rng.random(16)
    js("model_index.json", {"text_encoder_select_layers": taps}); js("text_encoder/config.json", {"text_config": tc}); js("tokenizer/tokenizer.json", tok)
    js("vae/config.json", {"z_dim": 16, "latents_mean": mean.tolist(), "latents_std": std.tolist()})
    st_write(os.path.join(m, "text_encoder/model.safetensors"), TW, "BF16"); st_write(os.path.join(m, "vae/diffusion_pytorch_model.safetensors"), VW, "F32")
    K.write_gguf(os.path.join(d, "tiny.gguf"))
    # texto
    prompt = "the snowing fox's 12 snow owls, in the snow.\n\nLast line"
    open(os.path.join(d, "prompt.txt"), "w").write(prompt)
    ids = bpe_ids(tok, SYS + prompt + END); drop = len(bpe_ids(tok, SYS))
    txt = text_states(TW, tc, ids, taps)[drop:].astype(f32)
    dump("ref_ids.bin", [drop] + ids); dump("ref_text.bin", txt)
    # VAE sozinho
    vae_ref(VW, d, rng.standard_normal((4, 6, 16)))
    # o laco: Euler com sigmas deslocados por mu = 1,15
    W, H, steps, mu = 64, 48, 3, 1.15; th, tw = H // 16, W // 16
    x = rng.standard_normal((th * tw, 64)).astype(f32); dump("noise.bin", x); dump("meta_gen.bin", [W, H, steps]); x = x.astype(f64)
    s = np.linspace(1, 1 / steps, steps); s = np.append(np.exp(mu) / (np.exp(mu) + (1 / s - 1)), 0)
    for i in range(steps):
        x = x + (s[i + 1] - s[i]) * K.forward(x, txt, th, tw, f32(s[i]))["out"]; dump("ref_lat_step%d.bin" % (i + 1), x)
    z = x.reshape(th, tw, 16, 2, 2).transpose(0, 3, 1, 4, 2).reshape(2 * th, 2 * tw, 16) * std.astype(f32) + mean.astype(f32)
    dump("ref_rgb.bin", vae_decode(VW, z))
    print("escrito em %s: model/, tiny.gguf, %d fichas de texto (%d descartadas), %d passos" % (d, len(ids), drop, steps))

if __name__ == "__main__":
    main()
