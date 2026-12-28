"""Referencia em float64 (numpy) das pecas do gerador de objetos 3D (docs/trellis.md), em modelos minusculos de pesos aleatorios.

Escreve em <pasta>/src os checkpoints minusculos no formato de origem (safetensors + json, com os nomes de tensores do modelo
de verdade) e em <pasta> as entradas e os estados de referencia (*.bin, float32). Depois:
    katana trellis convert <pasta>/src/<x>.safetensors <pasta>/<x>.gguf     (para cada um; tools/trellis/selftest.sh faz tudo)
    katana trellis selftest <pasta>
Nao usa peso de verdade nem codigo do katana: cada ida esta escrita aqui de novo, a partir da descricao da arquitetura.

uso: python3 tools/trellis/tiny_ref.py <pasta>
"""
import json, os, struct, sys
import numpy as np

f32, f64 = np.float32, np.float64
rng = np.random.default_rng(20261228)

def h16(a):                      # os pesos sao guardados em F16: a referencia usa o valor ja arredondado
    return np.asarray(a, dtype=np.float16)

def b16(a):                      # float32 ja arredondado para BF16 (8 bits de mantissa): e assim que os pesos do fluxo vem
    u = np.asarray(a, dtype=np.float32).view(np.uint32).astype(np.uint64)
    u = (u + 0x7fff + ((u >> 16) & 1)) >> 16 << 16
    return u.astype(np.uint32).view(np.float32)

def write_st(path, W, bf16=False):   # float32 vira BF16 (bf16=True) ou F32; float16 vira F16
    head, off, blobs = {}, 0, []
    for n, a in W.items():
        if a.dtype == np.float32 and bf16: raw, dt = (a.view(np.uint32) >> 16).astype(np.uint16).tobytes(), "BF16"
        else: raw, dt = a.tobytes(), {"float16": "F16", "float32": "F32"}[a.dtype.name]
        head[n] = {"dtype": dt, "shape": list(a.shape), "data_offsets": [off, off + len(raw)]}
        off += len(raw); blobs.append(raw)
    hj = json.dumps(head).encode()
    hj += b" " * ((-len(hj)) % 8)
    with open(path, "wb") as f:
        f.write(struct.pack("<Q", len(hj))); f.write(hj)
        for b in blobs: f.write(b)

def silu(x): return x / (1.0 + np.exp(-x))
def gelu_tanh(x): return 0.5 * x * (1.0 + np.tanh(np.sqrt(2.0 / np.pi) * (x + 0.044715 * x ** 3)))
def erf(x):                      # Abramowitz-Stegun 7.1.26 nao basta (1e-7); serie/fracao via math.erf elemento a elemento
    import math
    return np.vectorize(math.erf)(x)
def gelu(x): return 0.5 * x * (1.0 + erf(x / np.sqrt(2.0)))
def ln(x, eps, w=None, b=None):
    m = x.mean(-1, keepdims=True); v = ((x - m) ** 2).mean(-1, keepdims=True)
    y = (x - m) / np.sqrt(v + eps)
    return y if w is None else y * w + b
def softmax(s):
    s = s - s.max(-1, keepdims=True); e = np.exp(s)
    return e / e.sum(-1, keepdims=True)
def attend(q, k, v):             # q [n][h][d], k/v [m][h][d] -> [n][h*d]
    s = np.einsum("nhd,mhd->hnm", q, k) / np.sqrt(q.shape[-1])
    return np.einsum("hnm,mhd->nhd", softmax(s), v).reshape(q.shape[0], -1)

# ================= transformador de fluxo (SparseStructureFlowModel e SLatFlowModel: os mesmos blocos) =================
class Flow:
    def __init__(self, name, inc, outc, dim, heads, cond, nblk, ratio, res):
        self.cfg = {"name": name, "args": {"resolution": res, "in_channels": inc, "out_channels": outc, "model_channels": dim,
                    "cond_channels": cond, "num_blocks": nblk, "num_heads": heads, "mlp_ratio": ratio, "pe_mode": "rope",
                    "share_mod": True, "initialization": "scaled", "qk_rms_norm": True, "qk_rms_norm_cross": True, "dtype": "bfloat16"}}
        self.inc, self.outc, self.dim, self.heads, self.cond, self.nblk = inc, outc, dim, heads, cond, nblk
        self.hd = dim // heads; m = int(dim * ratio)
        W = self.W = {}
        def lin(n, o, i, g=1.0):
            W[n + ".weight"] = h16(rng.standard_normal((o, i)) * g / np.sqrt(i)); W[n + ".bias"] = h16(rng.standard_normal(o) * 0.1)
        lin("t_embedder.mlp.0", dim, 256); lin("t_embedder.mlp.2", dim, dim); lin("adaLN_modulation.1", 6 * dim, dim, 0.5)
        lin("input_layer", dim, inc); lin("out_layer", outc, dim)
        for b in range(nblk):
            p = "blocks.%d." % b
            W[p + "modulation"] = h16(rng.standard_normal(6 * dim) * 0.3)
            W[p + "norm2.weight"] = h16(1.0 + rng.standard_normal(dim) * 0.2); W[p + "norm2.bias"] = h16(rng.standard_normal(dim) * 0.1)
            lin(p + "self_attn.to_qkv", 3 * dim, dim); lin(p + "self_attn.to_out", dim, dim)
            lin(p + "cross_attn.to_q", dim, dim); lin(p + "cross_attn.to_kv", 2 * dim, cond); lin(p + "cross_attn.to_out", dim, dim)
            for a in ("self_attn", "cross_attn"):
                for qk in ("q", "k"): W[p + a + "." + qk + "_rms_norm.gamma"] = h16(1.0 + rng.standard_normal((heads, self.hd)) * 0.3)
            lin(p + "mlp.mlp.0", m, dim); lin(p + "mlp.mlp.2", dim, m)
        for n in W: W[n] = b16(W[n])
    def L(self, n, x): return x @ self.W[n + ".weight"].astype(f64).T + self.W[n + ".bias"].astype(f64)
    def rms(self, n, x):         # x [n][h][d]: F.normalize(x) * gamma * sqrt(d)
        nrm = np.maximum(np.sqrt((x ** 2).sum(-1, keepdims=True)), 1e-12)
        return x / nrm * self.W[n + ".gamma"].astype(f64)[None] * np.sqrt(x.shape[-1])
    def rope(self, x, coords):   # x [n][h][d]; pares (2k, 2k+1) giram por coords[eixo] * freq; os pares que sobram nao giram
        fd = self.hd // 2 // 3
        fr = 1.0 / (10000.0 ** (np.arange(fd, dtype=f64) / fd))
        ang = np.zeros((x.shape[0], self.hd // 2))
        for a in range(3): ang[:, a * fd:(a + 1) * fd] = coords[:, a:a + 1].astype(f64) * fr[None]
        c, s = np.cos(ang)[:, None, :], np.sin(ang)[:, None, :]
        y = np.empty_like(x); a, b = x[..., 0::2], x[..., 1::2]
        y[..., 0::2] = a * c - b * s; y[..., 1::2] = a * s + b * c
        return y
    def mod(self, t):
        half = 128
        fr = np.exp(-np.log(10000.0) * np.arange(half, dtype=f64) / half)
        emb = np.concatenate([np.cos(t * fr), np.sin(t * fr)])
        temb = self.L("t_embedder.mlp.2", silu(self.L("t_embedder.mlp.0", emb)))
        return self.L("adaLN_modulation.1", silu(temb))
    def forward(self, x, coords, t, cond, probe=None):
        D, H, hd = self.dim, self.heads, self.hd; n = x.shape[0]
        h = self.L("input_layer", x.astype(f64))
        mod = self.mod(t)
        if probe is not None: probe["mod"] = mod; probe["emb"] = h
        for b in range(self.nblk):
            p = "blocks.%d." % b
            sh_a, sc_a, g_a, sh_m, sc_m, g_m = np.split(self.W[p + "modulation"].astype(f64) + mod, 6)
            y = ln(h, 1e-6) * (1 + sc_a) + sh_a
            qkv = self.L(p + "self_attn.to_qkv", y).reshape(n, 3, H, hd)
            q = self.rope(self.rms(p + "self_attn.q_rms_norm", qkv[:, 0]), coords)
            k = self.rope(self.rms(p + "self_attn.k_rms_norm", qkv[:, 1]), coords)
            h = h + g_a * self.L(p + "self_attn.to_out", attend(q, k, qkv[:, 2]))
            y = ln(h, 1e-6, self.W[p + "norm2.weight"].astype(f64), self.W[p + "norm2.bias"].astype(f64))
            q = self.rms(p + "cross_attn.q_rms_norm", self.L(p + "cross_attn.to_q", y).reshape(n, H, hd))
            kv = self.L(p + "cross_attn.to_kv", cond.astype(f64)).reshape(cond.shape[0], 2, H, hd)
            k = self.rms(p + "cross_attn.k_rms_norm", kv[:, 0])
            h = h + self.L(p + "cross_attn.to_out", attend(q, k, kv[:, 1]))
            y = ln(h, 1e-6) * (1 + sc_m) + sh_m
            h = h + g_m * self.L(p + "mlp.mlp.2", gelu_tanh(self.L(p + "mlp.mlp.0", y)))
            if probe is not None and b == 0: probe["blk0"] = h
        return self.L("out_layer", ln(h, 1e-5))

def sample(model, noise, cond, steps, gs, resc, interval, rescale_t, smin=1e-5):
    """Euler com guia sem classificador so dentro do intervalo de t, e reescala do desvio do x0 guiado (o amostrador do pipeline)."""
    x = noise.astype(f64)
    ts = np.linspace(1, 0, steps + 1); ts = rescale_t * ts / (1 + (rescale_t - 1) * ts)
    neg = np.zeros_like(cond)
    for t, tp in zip(ts[:-1], ts[1:]):
        pos = model(x, 1000 * t, cond)
        pred = pos
        if interval[0] <= t <= interval[1] and gs != 1:
            pn = model(x, 1000 * t, neg)
            pred = gs * pos + (1 - gs) * pn
            if resc > 0:
                k = smin + (1 - smin) * t
                x0p = (1 - smin) * x - k * pos; x0c = (1 - smin) * x - k * pred
                x0 = resc * x0c * (x0p.std(ddof=1) / x0c.std(ddof=1)) + (1 - resc) * x0c
                pred = ((1 - smin) * x - x0) / k
        x = x - (t - tp) * pred
    return x

# ================= codificador de imagem (DINOv3 ViT) =================
class Dino:
    def __init__(self, dim, heads, layers, mlp, reg, patch):
        self.cfg = {"model_type": "dinov3_vit", "hidden_size": dim, "num_attention_heads": heads, "num_hidden_layers": layers,
                    "intermediate_size": mlp, "num_register_tokens": reg, "patch_size": patch, "rope_theta": 100.0,
                    "layer_norm_eps": 1e-5, "hidden_act": "gelu", "use_gated_mlp": False, "key_bias": False}
        self.dim, self.heads, self.layers, self.reg, self.patch = dim, heads, layers, reg, patch
        W = self.W = {}
        def lin(n, o, i, bias=True):
            W[n + ".weight"] = h16(rng.standard_normal((o, i)) / np.sqrt(i))
            if bias: W[n + ".bias"] = h16(rng.standard_normal(o) * 0.1)
        W["embeddings.cls_token"] = h16(rng.standard_normal((1, 1, dim)) * 0.5)
        W["embeddings.mask_token"] = h16(np.zeros((1, 1, dim)))
        W["embeddings.register_tokens"] = h16(rng.standard_normal((1, reg, dim)) * 0.5)
        W["embeddings.patch_embeddings.weight"] = h16(rng.standard_normal((dim, 3, patch, patch)) / np.sqrt(3 * patch * patch))
        W["embeddings.patch_embeddings.bias"] = h16(rng.standard_normal(dim) * 0.1)
        for l in range(layers):
            p = "layer.%d." % l
            for nn in ("norm1", "norm2"):
                W[p + nn + ".weight"] = h16(1.0 + rng.standard_normal(dim) * 0.2); W[p + nn + ".bias"] = h16(rng.standard_normal(dim) * 0.1)
            lin(p + "attention.q_proj", dim, dim); lin(p + "attention.k_proj", dim, dim, False); lin(p + "attention.v_proj", dim, dim); lin(p + "attention.o_proj", dim, dim)
            W[p + "layer_scale1.lambda1"] = h16(rng.standard_normal(dim) * 0.5); W[p + "layer_scale2.lambda1"] = h16(rng.standard_normal(dim) * 0.5)
            lin(p + "mlp.up_proj", mlp, dim); lin(p + "mlp.down_proj", dim, mlp)
        W["norm.weight"] = h16(np.ones(dim)); W["norm.bias"] = h16(np.zeros(dim))      # existe no modelo, o pipeline nao usa
    def L(self, n, x, bias=True):
        y = x @ self.W[n + ".weight"].astype(f64).T
        return y + self.W[n + ".bias"].astype(f64) if bias else y
    def forward(self, img):      # img [3][H][W] ja normalizada
        D, H, P = self.dim, self.heads, self.patch; hd = D // H
        hp, wp = img.shape[1] // P, img.shape[2] // P
        w = self.W["embeddings.patch_embeddings.weight"].astype(f64)
        pt = np.zeros((hp * wp, D))
        for i in range(hp):
            for j in range(wp):
                pt[i * wp + j] = np.einsum("ocyx,cyx->o", w, img[:, i * P:(i + 1) * P, j * P:(j + 1) * P].astype(f64)) + self.W["embeddings.patch_embeddings.bias"].astype(f64)
        x = np.concatenate([self.W["embeddings.cls_token"].astype(f64)[0], self.W["embeddings.register_tokens"].astype(f64)[0], pt])
        npre = 1 + self.reg
        inv = 1.0 / 100.0 ** np.arange(0, 1, 4 / hd, dtype=f64)                       # hd/4 frequencias
        ch = (np.arange(hp) + 0.5) / hp * 2 - 1; cw = (np.arange(wp) + 0.5) / wp * 2 - 1
        co = np.stack(np.meshgrid(ch, cw, indexing="ij"), -1).reshape(-1, 2)         # [patches][2]: (linha, coluna)
        ang = (2 * np.pi * co[:, :, None] * inv[None, None, :]).reshape(co.shape[0], -1)
        ang = np.tile(ang, 2)                                                        # [patches][hd]
        cs, sn = np.cos(ang)[:, None, :], np.sin(ang)[:, None, :]
        def rot(q):              # q [n][h][hd]: so os patches giram; metades (i, i + hd/2)
            y = q.copy(); a = q[npre:]
            y[npre:] = a * cs + np.concatenate([-a[..., hd // 2:], a[..., :hd // 2]], -1) * sn
            return y
        n = x.shape[0]
        for l in range(self.layers):
            p = "layer.%d." % l
            y = ln(x, 1e-5, self.W[p + "norm1.weight"].astype(f64), self.W[p + "norm1.bias"].astype(f64))
            q = rot(self.L(p + "attention.q_proj", y).reshape(n, H, hd)); k = rot(self.L(p + "attention.k_proj", y, False).reshape(n, H, hd))
            v = self.L(p + "attention.v_proj", y).reshape(n, H, hd)
            x = x + self.L(p + "attention.o_proj", attend(q, k, v)) * self.W[p + "layer_scale1.lambda1"].astype(f64)
            y = ln(x, 1e-5, self.W[p + "norm2.weight"].astype(f64), self.W[p + "norm2.bias"].astype(f64))
            x = x + self.L(p + "mlp.down_proj", gelu(self.L(p + "mlp.up_proj", y))) * self.W[p + "layer_scale2.lambda1"].astype(f64)
        return ln(x, 1e-5)       # sem ganho nem vies: o pipeline normaliza todas as fichas (classe, registros e patches)

# ================= decodificador da estrutura (convolucoes 3D densas) =================
class SsDec:
    def __init__(self, lat, chans, nres, nmid, outc):
        self.cfg = {"name": "SparseStructureDecoder", "args": {"out_channels": outc, "latent_channels": lat, "num_res_blocks": nres,
                    "num_res_blocks_middle": nmid, "channels": chans, "use_fp16": True}}
        self.chans, self.nres, self.nmid = chans, nres, nmid
        W = self.W = {}
        def conv(n, o, i):
            W[n + ".weight"] = h16(rng.standard_normal((o, i, 3, 3, 3)) / np.sqrt(27 * i)); W[n + ".bias"] = h16(rng.standard_normal(o) * 0.1)
        def norm(n, c):
            W[n + ".weight"] = h16(1.0 + rng.standard_normal(c) * 0.2); W[n + ".bias"] = h16(rng.standard_normal(c) * 0.1)
        def res(n, c): norm(n + ".norm1", c); norm(n + ".norm2", c); conv(n + ".conv1", c, c); conv(n + ".conv2", c, c)
        conv("input_layer", chans[0], lat)
        for i in range(nmid): res("middle_block.%d" % i, chans[0])
        self.seq = []; b = 0
        for i, ch in enumerate(chans):
            for _ in range(nres): res("blocks.%d" % b, ch); self.seq.append(("res", b)); b += 1
            if i < len(chans) - 1: conv("blocks.%d.conv" % b, chans[i + 1] * 8, ch); self.seq.append(("up", b)); b += 1
        norm("out_layer.0", chans[-1]); conv("out_layer.2", outc, chans[-1])
    def conv(self, n, x):        # x [D][H][W][C] -> [D][H][W][Co]; peso [Co][Ci][kd][kh][kw], preenchimento 1
        w = self.W[n + ".weight"].astype(f64); D, H, Wd, _ = x.shape
        xp = np.pad(x, ((1, 1), (1, 1), (1, 1), (0, 0)))
        y = np.zeros((D, H, Wd, w.shape[0]))
        for a in range(3):
            for b in range(3):
                for c in range(3): y += xp[a:a + D, b:b + H, c:c + Wd] @ w[:, :, a, b, c].T
        return y + self.W[n + ".bias"].astype(f64)
    def norm(self, n, x): return ln(x, 1e-5, self.W[n + ".weight"].astype(f64), self.W[n + ".bias"].astype(f64))
    def res(self, n, x):
        h = self.conv(n + ".conv1", silu(self.norm(n + ".norm1", x)))
        return self.conv(n + ".conv2", silu(self.norm(n + ".norm2", h))) + x
    def forward(self, x):        # x [D][H][W][lat]
        h = self.conv("input_layer", x.astype(f64))
        for i in range(self.nmid): h = self.res("middle_block.%d" % i, h)
        for kind, b in self.seq:
            if kind == "res": h = self.res("blocks.%d" % b, h)
            else:
                y = self.conv("blocks.%d.conv" % b, h); D, H, Wd, C = y.shape; c8 = C // 8
                # pixel_shuffle_3d: saida[c][2d+a][2h+b][2w+e] = entrada[c*8 + a*4 + b*2 + e][d][h][w]
                y = y.reshape(D, H, Wd, c8, 2, 2, 2).transpose(0, 4, 1, 5, 2, 6, 3).reshape(2 * D, 2 * H, 2 * Wd, c8)
                h = y
        return self.conv("out_layer.2", silu(self.norm("out_layer.0", h)))

# ================= decodificador esparso (forma e material) e a malha =================
class SpDec:
    def __init__(self, name, latent, chans, nblocks, outc, pred):
        self.cfg = {"name": name, "args": {"model_channels": chans, "latent_channels": latent, "num_blocks": nblocks,
                    "block_type": ["SparseConvNeXtBlock3d"] * len(chans), "up_block_type": ["SparseResBlockC2S3d"] * (len(chans) - 1),
                    "block_args": [{}] * len(chans), "use_fp16": True}}
        if name == "FlexiDualGridVaeDecoder": self.cfg["args"]["resolution"] = 256
        else: self.cfg["args"]["out_channels"] = outc; self.cfg["args"]["pred_subdiv"] = False
        self.chans, self.nblocks, self.pred = chans, nblocks, pred
        W = self.W = {}
        def lin(n, o, i): W[n + ".weight"] = h16(rng.standard_normal((o, i)) / np.sqrt(i)); W[n + ".bias"] = h16(rng.standard_normal(o) * 0.2)
        def conv(n, o, i): W[n + ".weight"] = h16(rng.standard_normal((o, 3, 3, 3, i)) / np.sqrt(9 * i)); W[n + ".bias"] = h16(rng.standard_normal(o) * 0.1)
        def norm(n, c): W[n + ".weight"] = h16(1 + 0.2 * rng.standard_normal(c)); W[n + ".bias"] = h16(0.1 * rng.standard_normal(c))
        lin("from_latent", chans[0], latent); lin("output_layer", outc, chans[-1])
        for i, (c, nb) in enumerate(zip(chans, nblocks)):
            for j in range(nb):
                b = "blocks.%d.%d" % (i, j); conv(b + ".conv", c, c); norm(b + ".norm", c); lin(b + ".mlp.0", 4 * c, c); lin(b + ".mlp.2", c, 4 * c)
            if i < len(chans) - 1:
                b = "blocks.%d.%d" % (i, nb); co = chans[i + 1]
                norm(b + ".norm1", c); conv(b + ".conv1", 8 * co, c); conv(b + ".conv2", co, co)
                if pred: lin(b + ".to_subdiv", 8, c)
    def w(self, n): return self.W[n].astype(f64)
    def lin(self, n, x): return x @ self.w(n + ".weight").T + self.w(n + ".bias")
    def conv(self, n, coords, x):            # submanifold: so nos voxels ocupados; vizinho ausente = zero
        idx = {tuple(c): i for i, c in enumerate(coords.tolist())}
        Wt = self.w(n + ".weight"); out = np.tile(self.w(n + ".bias"), (len(coords), 1))
        for i, c in enumerate(coords.tolist()):
            for a in range(3):
                for b in range(3):
                    for e in range(3):
                        j = idx.get((c[0] + a - 1, c[1] + b - 1, c[2] + e - 1))
                        if j is not None: out[i] += Wt[:, a, b, e, :] @ x[j]
        return out
    def forward(self, z, coords, guide=None, stop=None):
        h = self.lin("from_latent", z); subs = []
        for i, (c, nb) in enumerate(zip(self.chans, self.nblocks)):
            if stop is not None and i == stop: return coords, None, subs
            for j in range(nb):
                b = "blocks.%d.%d" % (i, j)
                t = ln(self.conv(b + ".conv", coords, h), 1e-6, self.w(b + ".norm.weight"), self.w(b + ".norm.bias"))
                h = h + self.lin(b + ".mlp.2", silu(self.lin(b + ".mlp.0", t)))
            if i == len(self.chans) - 1: break
            b = "blocks.%d.%d" % (i, nb); co = self.chans[i + 1]
            sub = (self.lin(b + ".to_subdiv", h) > 0) if guide is None else guide[i]
            subs.append(sub)
            y = self.conv(b + ".conv1", coords, silu(ln(h, 1e-6, self.w(b + ".norm1.weight"), self.w(b + ".norm1.bias"))))
            xr = np.repeat(h, co // (c // 8), axis=1)                     # repeat_interleave nos canais
            par, s = np.nonzero(sub)                                      # por voxel, filhos em ordem crescente
            newc = coords[par] * 2 + np.stack([s % 2, s // 2 % 2, s // 4 % 2], -1)
            hc = y.reshape(len(coords) * 8, co)[par * 8 + s]; xc = xr.reshape(len(coords) * 8, co)[par * 8 + s]
            coords = newc
            h = self.conv(b + ".conv2", coords, silu(ln(hc, 1e-6))) + xc
        return coords, self.lin("output_layer", ln(h, 1e-5)), subs

def dual_mesh(coords, f, res):
    """grade dual flexivel: vertices (so os usados, na ordem em que aparecem nos triangulos) e triangulos"""
    off = [[[0, 0, 0], [0, 0, 1], [0, 1, 1], [0, 1, 0]], [[0, 0, 0], [1, 0, 0], [1, 0, 1], [0, 0, 1]], [[0, 0, 0], [0, 1, 0], [1, 1, 0], [1, 0, 0]]]
    idx = {tuple(c): i for i, c in enumerate(coords.tolist())}
    pos = (coords + (1 + 2 * 0.5) / (1 + np.exp(-f[:, 0:3])) - 0.5) / res - 0.5      # margem do voxel 0.5
    wgt = np.log1p(np.exp(f[:, 6])); tris = []
    for i, c in enumerate(coords.tolist()):
        for a in range(3):
            if not f[i, 3 + a] > 0: continue
            q = [idx.get((c[0] + o[0], c[1] + o[1], c[2] + o[2])) for o in off[a]]
            if any(v is None for v in q): continue
            sp = [0, 1, 2, 0, 2, 3] if wgt[q[0]] * wgt[q[2]] > wgt[q[1]] * wgt[q[3]] else [0, 1, 3, 3, 1, 2]
            tris += [q[k] for k in sp]
    new = {}
    for v in tris:
        if v not in new: new[v] = len(new)
    return np.array([pos[v] for v in new]).reshape(-1, 3), np.array([new[v] for v in tris])

def main():
    d = sys.argv[1]; src = os.path.join(d, "src"); os.makedirs(src, exist_ok=True)
    def dump(name, a): np.asarray(a, dtype=f32).tofile(os.path.join(d, name))
    def save(name, m):
        write_st(os.path.join(src, name + ".safetensors"), m.W, isinstance(m, Flow))
        with open(os.path.join(src, name + ".json"), "w") as f: json.dump(m.cfg, f)

    # --- fluxo denso (estrutura): grade 4^3, ficha = x*16 + y*4 + z
    R = 4
    fd = Flow("SparseStructureFlowModel", 8, 8, 128, 4, 40, 2, 5.3334, R); save("ss_flow", fd)
    gc = np.stack(np.meshgrid(np.arange(R), np.arange(R), np.arange(R), indexing="ij"), -1).reshape(-1, 3)
    x = rng.standard_normal((R ** 3, 8)); cond = rng.standard_normal((11, 40)); t = 371.5
    pr = {}; out = fd.forward(x, gc, t, cond, pr)
    dump("d_x.bin", x); dump("d_cond.bin", cond); dump("d_meta.bin", [R, 11, t])
    dump("d_ref_mod.bin", pr["mod"]); dump("d_ref_emb.bin", pr["emb"]); dump("d_ref_blk0.bin", pr["blk0"]); dump("d_ref_out.bin", out)
    # 12 passos com rescale_t 3 (os do pipeline): t cai exatamente em 0.9 e em 0.6, os dois limites do intervalo
    sp = dict(steps=12, gs=3.0, resc=0.7, interval=(0.6, 0.9), rescale_t=3.0)
    dump("d_samp_meta.bin", [sp["steps"], sp["gs"], sp["resc"], sp["interval"][0], sp["interval"][1], sp["rescale_t"]])
    dump("d_ref_sample.bin", sample(lambda xx, tt, cc: fd.forward(xx, gc, tt, cc), x, cond, **sp))

    # --- fluxo esparso (latente de material: ruido de 6 canais + 6 canais de forma colados), 37 voxels de uma grade 16^3
    fs = Flow("SLatFlowModel", 12, 6, 128, 4, 40, 2, 5.3334, 16); save("slat_flow", fs)
    ids = rng.choice(16 ** 3, 37, replace=False); sc = np.stack([ids // 256, ids // 16 % 16, ids % 16], -1)
    xs = rng.standard_normal((37, 6)); cc = rng.standard_normal((37, 6)); t2 = 820.25
    outs = fs.forward(np.concatenate([xs, cc], 1), sc, t2, cond)
    dump("s_x.bin", xs); dump("s_concat.bin", cc); dump("s_coords.bin", sc); dump("s_meta.bin", [37, 11, t2]); dump("s_ref_out.bin", outs)

    # --- codificador de imagem: 12 x 8 pixels, patch 4 (3 x 2 patches), 2 registros
    dn = Dino(128, 2, 2, 512, 2, 4)
    write_st(os.path.join(src, "dino.safetensors"), dn.W)
    with open(os.path.join(src, "config.json"), "w") as f: json.dump(dn.cfg, f)
    img = rng.standard_normal((3, 12, 8))
    dump("i_img.bin", img.transpose(1, 2, 0)); dump("i_meta.bin", [12, 8]); dump("i_ref_out.bin", dn.forward(img))

    # --- decodificador da estrutura: latente 3^3 x 4 -> ocupacao 6^3
    sd = SsDec(4, [56, 8], 1, 1, 1); save("ss_dec", sd)
    z = rng.standard_normal((3, 3, 3, 4))
    dump("v_z.bin", z); dump("v_meta.bin", [3]); dump("v_ref_out.bin", sd.forward(z))
    # --- decodificador esparso: 23 voxels de uma grade 6^3, latente de 4 canais, canais 16 -> 8 -> 4 (duas ampliacoes)
    pd = SpDec("FlexiDualGridVaeDecoder", 4, [16, 8, 4], [2, 1, 0], 7, True); save("shape_dec", pd)
    pt = SpDec("SparseUnetVaeDecoder", 4, [16, 8, 4], [2, 1, 0], 6, False); save("tex_dec", pt)
    ids = np.sort(rng.choice(6 ** 3, 23, replace=False)); pc = np.stack([ids // 36, ids // 6 % 6, ids % 6], -1)
    pz = rng.standard_normal((23, 4)); tz = rng.standard_normal((23, 4))
    oc, of, subs = pd.forward(pz, pc)
    of[:, 3:6] += 1.0                                                     # mais arestas marcadas, para a malha ter o que conferir
    mv, mt = dual_mesh(oc, of, 24)
    c1, _, _ = pd.forward(pz, pc, stop=1)
    _, tf, _ = pt.forward(tz, pc, guide=subs)
    dump("p_meta.bin", [23, 6, len(oc), len(c1), len(mv), len(mt) // 3]); dump("p_coords.bin", pc); dump("p_z.bin", pz); dump("p_tz.bin", tz)
    dump("p_ref_coords.bin", oc); dump("p_ref_out.bin", of); dump("p_ref_up1.bin", c1); dump("p_ref_verts.bin", mv); dump("p_ref_tris.bin", mt)
    dump("p_ref_tex.bin", tf)
    print("escrito em %s: 6 checkpoints minusculos em src/ e as referencias" % d)

if __name__ == "__main__":
    main()
