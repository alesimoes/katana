"""Referencia em float32 (numpy) da ida do transformador do Krea 2, num modelo minusculo de pesos aleatorios.

Escreve numa pasta: tiny.gguf (pesos F32 com os nomes do modelo), as entradas (img.bin, txt.bin, meta.bin) e os estados de
referencia (ref_*.bin). `katana render krea-dit selftest <pasta>` roda o mesmo modelo em C e compara.
Nao usa peso de verdade nem codigo do katana: a ida esta escrita aqui de novo, a partir da descricao da arquitetura.

uso: python3 tools/krea/tiny_ref.py <pasta>
"""
import os, struct, sys
import numpy as np

HD, HEADS, KVH, NBLK, INCH = 16, 4, 2, 3, 64         # fluxo principal: dim 64; entrada = 16 canais de latente em blocos 2x2
TD_HEADS, TD_KVH, TLAYERS, TEDIM = 2, 1, 3, 32       # texto: dim 32
TH, TW, NT, T = 3, 4, 5, 0.37
DIM, TDIM = HD * HEADS, HD * TD_HEADS
EPS = 1e-5
f32 = np.float32

def mlp_dim(d):
    return ((2 * d // 3) * 4 + 127) // 128 * 128

rng = np.random.default_rng(1234)
W = {}
def lin(name, out, inp, bias=False, gain=1.0):
    W[name + ".weight"] = (rng.standard_normal((out, inp)) * gain / np.sqrt(inp)).astype(f32)
    if bias: W[name + ".bias"] = (rng.standard_normal(out) * 0.1).astype(f32)
def vec(name, n, s=0.2):
    W[name] = (rng.standard_normal(n) * s).astype(f32)
def block(pre, d, nh, nkv, mod):
    m = mlp_dim(d)
    vec(pre + ".prenorm.scale", d); vec(pre + ".postnorm.scale", d)
    lin(pre + ".attn.wq", nh * HD, d); lin(pre + ".attn.wk", nkv * HD, d); lin(pre + ".attn.wv", nkv * HD, d)
    lin(pre + ".attn.gate", d, d); lin(pre + ".attn.wo", d, d)
    vec(pre + ".attn.qknorm.qnorm.scale", HD); vec(pre + ".attn.qknorm.knorm.scale", HD)
    lin(pre + ".mlp.gate", m, d); lin(pre + ".mlp.up", m, d); lin(pre + ".mlp.down", d, m)
    if mod: vec(pre + ".mod.lin", 6 * d)

lin("first", DIM, INCH, True)
lin("tmlp.0", DIM, TEDIM, True); lin("tmlp.2", DIM, DIM, True); lin("tproj.1", 6 * DIM, DIM, True)
for i in range(2):
    block("txtfusion.layerwise_blocks.%d" % i, TDIM, TD_HEADS, TD_KVH, False)
    block("txtfusion.refiner_blocks.%d" % i, TDIM, TD_HEADS, TD_KVH, False)
W["txtfusion.projector.weight"] = (rng.standard_normal((1, TLAYERS)) * 0.5).astype(f32)
vec("txtmlp.0.scale", TDIM); lin("txtmlp.1", DIM, TDIM, True); lin("txtmlp.3", DIM, DIM, True)
for i in range(NBLK): block("blocks.%d" % i, DIM, HEADS, KVH, True)
vec("last.norm.scale", DIM); W["last.modulation.lin"] = (rng.standard_normal((2, DIM)) * 0.2).astype(f32)
lin("last.linear", INCH, DIM, True)

# ---------- a ida ----------
def rms(x, scale):
    return x / np.sqrt(np.mean(x.astype(np.float64) ** 2, axis=-1, keepdims=True) + EPS) * (1.0 + scale)
def gelu(x):
    return 0.5 * x * (1.0 + np.tanh(0.7978845608 * (x + 0.044715 * x ** 3)))
def silu(x):
    return x / (1.0 + np.exp(-x))
def sigmoid(x):
    return 1.0 / (1.0 + np.exp(-x))
def L(name, x, bias=False):
    y = x @ W[name + ".weight"].astype(np.float64).T
    return y + W[name + ".bias"] if bias else y

def rope_angles(ids):
    unit = HD // 16
    axes = [HD - 12 * unit, 6 * unit, 6 * unit]
    out = []
    for a, d in enumerate(axes):
        fr = 1.0 / (1000.0 ** (np.arange(0, d, 2, dtype=np.float64) / d))
        out.append(ids[:, a:a + 1].astype(np.float64) * fr[None, :])
    return np.concatenate(out, axis=1)                       # [n][HD/2]
def rope(x, ang):                                            # x [n][heads][HD]
    c, s = np.cos(ang)[:, None, :], np.sin(ang)[:, None, :]
    a, b = x[..., 0::2], x[..., 1::2]
    y = np.empty_like(x)
    y[..., 0::2] = a * c - b * s
    y[..., 1::2] = a * s + b * c
    return y

def attn(pre, x, nh, nkv, ang):
    n = x.shape[0]
    q = L(pre + ".attn.wq", x).reshape(n, nh, HD); k = L(pre + ".attn.wk", x).reshape(n, nkv, HD); v = L(pre + ".attn.wv", x).reshape(n, nkv, HD)
    q = rms(q, W[pre + ".attn.qknorm.qnorm.scale"]); k = rms(k, W[pre + ".attn.qknorm.knorm.scale"])
    if ang is not None: q = rope(q, ang); k = rope(k, ang)
    k = np.repeat(k, nh // nkv, axis=1); v = np.repeat(v, nh // nkv, axis=1)      # cada cabeca de chave/valor serve nh/nkv de consulta
    sc = np.einsum("qhd,khd->hqk", q, k) / np.sqrt(HD)
    sc = np.exp(sc - sc.max(axis=-1, keepdims=True)); sc /= sc.sum(axis=-1, keepdims=True)
    o = np.einsum("hqk,khd->qhd", sc, v).reshape(n, nh * HD)
    return L(pre + ".attn.wo", o * sigmoid(L(pre + ".attn.gate", x)))
def mlp(pre, x):
    return L(pre + ".mlp.down", silu(L(pre + ".mlp.gate", x)) * L(pre + ".mlp.up", x))
def blk(pre, x, nh, nkv, mods=None, ang=None):
    a = rms(x, W[pre + ".prenorm.scale"])
    if mods is not None: a = a * (1.0 + mods[0]) + mods[1]
    y = attn(pre, a, nh, nkv, ang)
    x = x + (y * mods[2] if mods is not None else y)
    b = rms(x, W[pre + ".postnorm.scale"])
    if mods is not None: b = b * (1.0 + mods[3]) + mods[4]
    y = mlp(pre, b)
    return x + (y * mods[5] if mods is not None else y)

def forward(img, txt, th, tw, t):
    """img [th*tw][INCH], txt [nt][TLAYERS][TDIM], t = sigma -> dicionario com os estados e a saida"""
    nt = txt.shape[0]; s = {}
    half = TEDIM // 2
    arg = f32(t) * f32(1000.0) * np.exp(-np.log(10000.0) * np.arange(half) / half)
    te = np.concatenate([np.cos(arg), np.sin(arg)])
    s["temb"] = temb = L("tmlp.2", gelu(L("tmlp.0", te, True)), True)
    s["tvec"] = tvec = L("tproj.1", gelu(temb), True)
    c = txt.astype(np.float64)
    for i in range(2):
        c = np.stack([blk("txtfusion.layerwise_blocks.%d" % i, c[k], TD_HEADS, TD_KVH) for k in range(nt)])
    fused = np.einsum("tld,l->td", c, W["txtfusion.projector.weight"][0].astype(np.float64))
    for i in range(2):
        fused = blk("txtfusion.refiner_blocks.%d" % i, fused, TD_HEADS, TD_KVH)
    s["txt_fused"] = fused
    s["txt_emb"] = L("txtmlp.3", gelu(L("txtmlp.1", rms(fused, W["txtmlp.0.scale"]), True)), True)
    s["x_emb"] = L("first", img.astype(np.float64), True)
    x = np.concatenate([s["txt_emb"], s["x_emb"]])
    ids = np.zeros((nt + th * tw, 3))
    for i in range(th):
        for j in range(tw): ids[nt + i * tw + j] = (0, i, j)
    ang = rope_angles(ids)
    for i in range(NBLK):
        mods = (tvec + W["blocks.%d.mod.lin" % i]).reshape(6, DIM)
        x = blk("blocks.%d" % i, x, HEADS, KVH, mods, ang)
        if i == 0: s["blk0"] = x.copy()
    s["blk_last"] = x
    lm = W["last.modulation.lin"].astype(np.float64) + temb[None, :]
    s["out"] = L("last.linear", rms(x[nt:], W["last.norm.scale"]) * (1.0 + lm[0]) + lm[1], True)
    return s

# ---------- arquivos ----------
def gstr(s):
    b = s.encode(); return struct.pack("<Q", len(b)) + b
def write_gguf(path):
    names = list(W)
    head = b"GGUF" + struct.pack("<IQQ", 3, len(names), 1) + gstr("general.architecture") + struct.pack("<I", 8) + gstr("krea2-tiny")
    off = 0; infos = b""; blobs = []
    for n in names:
        a = W[n]; dims = a.shape[::-1]
        infos += gstr(n) + struct.pack("<I", len(dims)) + b"".join(struct.pack("<Q", d) for d in dims) + struct.pack("<IQ", 0, off)
        raw = a.tobytes(); pad = (-len(raw)) % 32
        blobs.append(raw + b"\0" * pad); off += len(raw) + pad
    head += infos
    head += b"\0" * ((-len(head)) % 32)
    with open(path, "wb") as f:
        f.write(head)
        for b in blobs: f.write(b)

def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(d, exist_ok=True)
    img = rng.standard_normal((TH * TW, INCH)).astype(f32)
    txt = rng.standard_normal((NT, TLAYERS, TDIM)).astype(f32)
    s = forward(img, txt, TH, TW, T)
    write_gguf(os.path.join(d, "tiny.gguf"))
    def dump(name, a): np.asarray(a, dtype=f32).tofile(os.path.join(d, name))
    dump("meta.bin", [TH, TW, NT, T]); dump("img.bin", img); dump("txt.bin", txt)
    for k, v in s.items(): dump("ref_%s.bin" % k, v)
    print("escrito em %s: tiny.gguf (%d tensores), entradas e %d estados de referencia" % (d, len(W), len(s)))

if __name__ == "__main__":
    main()
