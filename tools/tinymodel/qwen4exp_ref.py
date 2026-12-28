#!/usr/bin/env python3
"""qwen4exp_ref: a tiny random qwen4exp model in GGUF (two parts) and its reference states and logits.

The forward pass is written in plain Python (no numpy, no torch) from the published definition of the architecture, with
the published conventions: RMS weights stored as w with 1 + w applied, log of the decay, value heads of one query/key
group next to each other, whole sequence at once, recurrences in float64. The GGUF is then written with the file
conventions (1 + w, -exp(A_log), value heads interleaved across the groups, split indexer projection, split gate/up).
So the test covers the tensor mapping as well as the arithmetic, and the incremental decode of katana is compared
with a reference that has no incremental state.

  python3 tools/tinymodel/qwen4exp_ref.py DIR [--seed 1] [--n 72] [--mutate NAME] [--fused [swap]] [--gpu | --mm | --lowexp]
  ./katana q4check DIR/q4-00001-of-00002.gguf DIR/ref.bin

--mutate changes one rule of the reference (the file stays the same); q4check must then fail:
  nosparse (every position visible), rowpos (block keys rotated with the last position of the block), noeos (n-grams do
  not stop at end of text), silu (SiLU gate after the linear attention), nodilation (n-gram convolution without
  dilation), meaninject (no write gate), notile (value heads taken in file order), norelu (block scores without ReLU).

--image puts two images in the sequence: random vectors in place of the embeddings, three-axis rotary positions (start,
row, column; the text goes on from start + the larger side), one image token id for every vector in the n-grams. The rule
of the mutation noimgpos (images take the plain positions) and imgid (n-grams see the internal ids) must then fail.

--fused writes the pairs of projections that read the same input as one tensor each, as the Qwen4 files do: rows of the
first, then rows of the second (hc_*_down_inject, attn_qkv_gate, ssm_beta_alpha). --fused swap writes each pair in the
wrong order (second, then first): q4check must then fail.

--mm is --gpu in the shape the batched products of the card accept, with the tensor types of the Qwen4 files: width 64,
mixer rank 64, heads of 32, dense projections and attention-side mixers in Q8_0, FFN-side mixers in BF16, expert
down in F32. With KATANA_Q4_MVROWS=64 (the tiny matrices have fewer than 512 rows) q4check then runs the prompt batches
with the dense products and the experts on the card.

--lowexp is --mm with the expert types of the Qwen3.8-Flash-Next file: width 256 (IQ3_XXS rows are blocks of 256), expert
gate/up in IQ3_XXS and expert down in Q2_0. The IQ3_XXS grid is read from src/qtabs.h (256 packed constants that cannot
be derived). On the card these experts go up in the exact 8-bit layout. Slow to build: use a small --n.
"""
import argparse, math, os, random, struct

from make_tiny_gguf import TEMPLATES, bytes_to_unicode, s, kv_str, kv_u32, kv_f32, kv_bool, kv_arr_str, kv_arr_i32


def kv_arr_u64(k, v): return s(k) + struct.pack("<I", 9) + struct.pack("<IQ", 10, len(v)) + struct.pack("<%dQ" % len(v), *v)


ap = argparse.ArgumentParser()
ap.add_argument("dir")
ap.add_argument("--seed", type=int, default=1)
ap.add_argument("--n", type=int, default=72)
ap.add_argument("--mutate", default="")
ap.add_argument("--fused", nargs="?", const="ab", default="", choices=["ab", "swap"], help="pairs of projections fused in one tensor (swap: wrong order)")
ap.add_argument("--big", type=float, default=1.0, help="scale of the weights before every sigmoid/SiLU (saturated activations)")
ap.add_argument("--gpu", action="store_true", help="DeltaNet heads of 128 and BF16 projections: the shape the Vulkan path accepts (slower to build; use a small --n)")
ap.add_argument("--chat", action="store_true", help="chat template in the shape of the Qwen4 one (tools, reasoning), for the training tests")
ap.add_argument("--image", action="store_true", help="two images in the sequence (three-axis positions)")
ap.add_argument("--dim", type=int, default=0, help="width of the model (default 64 with --mm, else 16); 128 with --mm and KATANA_Q4_MVROWS=128 sends the attention output to the batched product with the mixers still in the small-matrix one")
ap.add_argument("--ihd", type=int, default=0, help="width of an indexer head (default 8); with --dim 128 and KATANA_Q4_MVROWS=128, 64 sends only the indexer q to the batched product (as on Qwen4) and 128 the q and the k")
ap.add_argument("--mm", action="store_true", help="--gpu with width 64 and Q8_0 projections: the shape the batched products of the card accept (slower still)")
ap.add_argument("--lowexp", action="store_true", help="--mm with width 256 and the expert types of Qwen3.8-Flash-Next: gate/up IQ3_XXS, down Q2_0 (slowest; use a small --n)")
a = ap.parse_args()
a.mm = a.mm or a.lowexp
a.gpu = a.gpu or a.mm
rnd = random.Random(a.seed)

d, R, RANK, NL, EVERY = (256, 4, 64, 8, 4) if a.lowexp else (64, 4, 64, 8, 4) if a.mm else (16, 4, 8, 8, 4)
if a.dim > 0: d = a.dim
D = d * R
HEADS, KV, HD, ROPE = 4, 2, 32 if a.mm else 16, 8
IN, IHD, BUDGET, RATIO = 2, a.ihd or 8, 8, 4
DK, NG, NV, DV, CK = (128, 2, 6, 128, 4) if a.gpu else (8, 2, 6, 8, 4)
PT = 8 if a.mm else 30 if a.gpu else 0        # projections: Q8_0, BF16 or F32
INNER, C = NV * DV, 2 * NG * DK + NV * DV
E, USED, H = 8, 3, 64
NGRAM, HPN, PK, PD, PLE_L = 3, 2, 4, 32, 1
PE = (NGRAM - 1) * HPN * PD
BASE, EPS = 10000.0, 1e-6
VOC = [101, 103, 107, 109]
OFF = [sum(VOC[:i]) for i in range(4)]
ROWS = (sum(VOC) + 127) // 128 * 128
MULT = [2 * rnd.randrange(1 << 43) + 1 for _ in range(NGRAM)]

b2u = bytes_to_unicode()
tokens = [b2u[b] for b in range(256)] + ["<|endoftext|>", "<|im_start|>", "<|im_end|>"]
types = [1] * 256 + [3] * 3
if a.chat: tokens.append("he"); types.append(1)      # the result of the only merge: without it a text with "he" does not round-trip
V, EOS = len(tokens), 256
IMG_ID, VIS_BASE = 251, 1 << 30     # id the n-grams see for every image vector; internal ids of katana


# ---------- values exactly as each type stores them
def f32(x): return struct.unpack("<f", struct.pack("<f", x))[0]
def f16(x): return struct.unpack("<e", struct.pack("<e", x))[0]


def bf16(x):
    return struct.unpack("<f", b"\0\0" + struct.pack("<f", x)[2:])[0]


B = a.big


def q8(x): raise ValueError("q8 is a whole-row type: use mat()")


def q8_row(cols, scale):
    """Q8_0: blocks of 32 values = fp16 scale * int8; one value of each block is +-127, so the scale can be read back"""
    row = []
    for _ in range(cols // 32):
        sc = f16(scale * rnd.uniform(0.5, 1.5) * 3 / 127)
        q = [max(-127, min(127, round(rnd.gauss(0, 127 / 3)))) for _ in range(32)]
        q[rnd.randrange(32)] = rnd.choice((-127, 127))
        row += [sc * x for x in q]
    return row


def mat(rows, cols, scale, conv=f32):
    if conv is q8: return [q8_row(cols, scale) for _ in range(rows)]
    return [[conv(rnd.gauss(0, scale)) for _ in range(cols)] for _ in range(rows)]
def vec(n, scale, mean=0.0, conv=f32): return [conv(mean + rnd.gauss(0, scale)) for _ in range(n)]


IQ4NL = (-127, -104, -83, -65, -49, -35, -22, -10, 1, 13, 25, 38, 53, 69, 89, 113)


def rand_iq4nl(rows, cols):
    """32 values: fp16 scale, 16 bytes (low nibbles 0..15, high nibbles 16..31), value = d * table[code]"""
    blob, out = bytearray(), []
    for _ in range(rows):
        row = []
        for _ in range(cols // 32):
            sc = f16(rnd.uniform(0.002, 0.01) * rnd.choice((-1, 1)))
            q = [rnd.randrange(16) for _ in range(32)]
            blob += struct.pack("<e", sc) + bytes(q[i] | q[i + 16] << 4 for i in range(16))
            row += [sc * IQ4NL[x] for x in q]
        out.append(row)
    return out, bytes(blob)


def rand_q2_0(rows, cols):
    """64 values: fp16 scale, 16 bytes with 4 codes each (first value in the low bits), value = d * (code - 1)"""
    blob, out = bytearray(), []
    for _ in range(rows):
        row = []
        for _ in range(cols // 64):
            sc = f16(rnd.uniform(0.02, 0.2) * rnd.choice((-1, 1)))
            q = [rnd.randrange(4) for _ in range(64)]
            blob += struct.pack("<e", sc) + bytes(q[4 * i] | q[4 * i + 1] << 2 | q[4 * i + 2] << 4 | q[4 * i + 3] << 6 for i in range(16))
            row += [sc * (x - 1) for x in q]
        out.append(row)
    return out, bytes(blob)


def iq3xxs_grid():
    src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "src", "qtabs.h")).read()
    body = src[src.index("q_iq3xxs_grid[256]"):]
    g = [int(x, 16) for x in body[body.index("{") + 1:body.index("}")].replace("\n", " ").split(",") if x.strip()]
    assert len(g) == 256
    return g


def rand_iq3xxs(rows, cols, lo, hi):
    """256 values: fp16 scale d, 64 grid indices (4 values each, low byte first), 8 words with 4 x 7 sign bits (the 8th
    sign of each group makes the number of minus signs even) and a 4-bit scale ls in the top bits; a block of 32 has
    scale d * (0.5 + ls) * 0.5 in float32 and value = scale * grid byte * sign"""
    grid = iq3xxs_grid()
    blob, out = bytearray(), []
    for _ in range(rows):
        row = []
        for _ in range(cols // 256):
            sc = f16(rnd.uniform(lo, hi))
            idx = [rnd.randrange(256) for _ in range(64)]
            ws = [rnd.getrandbits(32) for _ in range(8)]
            blob += struct.pack("<e", sc) + bytes(idx) + struct.pack("<8I", *ws)
            for ib in range(8):
                db = f32(f32(sc * (0.5 + (ws[ib] >> 28))) * 0.5)
                for l in range(4):
                    sg = (ws[ib] >> 7 * l) & 127
                    sg |= (bin(sg).count("1") & 1) << 7
                    for j in range(8):
                        g = (grid[idx[8 * ib + 2 * l + j // 4]] >> 8 * (j % 4)) & 255
                        row.append(f32(db * g) * (-1.0 if sg >> j & 1 else 1.0))
        out.append(row)
    return out, bytes(blob)


pf = q8 if a.mm else bf16 if a.gpu else f32
def hc_weights(inject, conv=bf16):
    h = {"norm": vec(D, 0.3), "down": mat(RANK, D, 0.3 * B, conv), "up": mat(D, RANK, 0.6 * B, conv), "t": 8 if conv is q8 else 30}
    if inject: h["inj"] = mat(R, D, 0.3 * B, conv)
    return h


# ---------- weights, in the convention of the reference
W = {"emb": mat(V, d, 0.5), "head": mat(V, d, 0.5), "hc": hc_weights(False), "l": []}
for l in range(NL):
    p = {"hc_attn": hc_weights(True, q8 if a.mm else bf16), "hc_ffn": hc_weights(True), "lin": (l + 1) % EVERY != 0}
    if p["lin"]:
        p.update(qkv=mat(C, d, 0.4, pf), z=mat(INNER, d, 0.4 * B, pf), al=mat(NV, d, 0.3, bf16), be=mat(NV, d, 0.3 * B, bf16), conv=mat(C, CK, 0.4 * B),
                 a_log=[math.log(rnd.uniform(0.05, 4)) for _ in range(NV)], dt=vec(NV, 1.0, -1.0), norm=vec(DV, 0.2, 1.0), out=mat(d, INNER, 0.4, pf))
    else:
        p.update(q=mat(2 * HEADS * HD, d, 0.4 * B, pf), k=mat(KV * HD, d, 0.4, pf), v=mat(KV * HD, d, 0.4, pf), o=mat(d, HEADS * HD, 0.3, pf),
                 qn=vec(HD, 0.3), kn=vec(HD, 0.3), iqk=mat((IN + 1) * IHD, d, 0.5, bf16), iqn=vec(IHD, 0.3), ikn=vec(IHD, 0.3))
    p.update(router=mat(E, d, 0.6, bf16), gate=[mat(H, d, 0.3 * B) for _ in range(E)], up=[mat(H, d, 0.3) for _ in range(E)],
             sg=mat(H, d, 0.3 * B, pf), su=mat(H, d, 0.3, pf), sd=mat(d, H, 0.1, pf), sgate=vec(d, 0.5 * B, 0, bf16))
    if a.lowexp:        # gate/up as the file stores them: one tensor, the rows of expert 0, then expert 1, ...
        for k, sc in (("gate", B), ("up", 1.0)):
            m, p[k + "_blob"] = rand_iq3xxs(E * H, d, 0.0004 * sc, 0.0012 * sc)
            p[k] = [m[e * H:(e + 1) * H] for e in range(E)]
    if a.mm and not a.lowexp: dn = mat(E * d, H, 0.1); p["down_blob"] = struct.pack("<%df" % (E * d * H), *[x for r in dn for x in r])
    else: dn, p["down_blob"] = rand_q2_0(E * d, H)
    p["down"] = [dn[e * d:(e + 1) * d] for e in range(E)]
    if l == PLE_L:
        p.update(pkey=mat(D, PE, 0.3, bf16), pval=mat(d, PE, 0.3, bf16), pconv=mat(D, PK, 0.4 * B, f16), nk=vec(D, 0.2), nq=vec(D, 0.2), nc=vec(D, 0.2))
    W["l"].append(p)
TABLE, TABLE_BLOB = rand_iq4nl(ROWS, PD)
IDS = [rnd.randrange(256) for _ in range(a.n)]
for i in range(0, a.n, 5): IDS[i] = IDS[max(0, i - 3)]
for i in (4, 5, 11, 30, 61):
    if i < a.n: IDS[i] = EOS
FILE_IDS, POS, IMGS = list(IDS), [(t, t, t) for t in range(a.n)], []
if a.image:
    at, sizes = (6, a.n // 2 + 1), ((3, 5), (4, 2))      # start, (rows, columns)
    for k, (st, (gh, gw)) in enumerate(zip(at, sizes)):
        assert st + gh * gw < a.n and (k == 0 or st > at[0] + sizes[0][0] * sizes[0][1]), "--n too small for --image"
        IMGS.append((gh, gw, mat(gh * gw, d, 0.5)))
        for i in range(gh * gw): FILE_IDS[st + i], IDS[st + i] = VIS_BASE | k << 16 | i, IMG_ID
    nxt, t = 0, 0
    while t < a.n:
        k = at.index(t) if t in at else -1
        if k < 0: POS[t] = (nxt,) * 3; nxt += 1; t += 1; continue
        gh, gw = sizes[k]
        for i in range(gh * gw): POS[t + i] = (nxt, nxt + i // gw, nxt + i % gw)
        nxt += max(gh, gw); t += gh * gw
    if a.mutate == "noimgpos": POS = [(t, t, t) for t in range(a.n)]
    if a.mutate == "imgid": IDS = list(FILE_IDS)


# ---------- GGUF
def tile(rows, width):
    """value heads: from group by group to interleaved across the groups"""
    rep, out = NV // NG, []
    for r in range(rep):
        for g in range(NG):
            h = g * rep + r
            out += rows[h * width:(h + 1) * width]
    return out


def flat(m): return [x for r in m for x in r]
def pack(t, v):
    if t == 0: return struct.pack("<%df" % len(v), *v)
    if t == 1: return struct.pack("<%de" % len(v), *v)
    if t == 8:      # Q8_0: the scale is the largest value of the block over 127 (q8_row guarantees a +-127)
        out = bytearray()
        for i in range(0, len(v), 32):
            blk = v[i:i + 32]
            sc = max(abs(x) for x in blk) / 127
            q = [round(x / sc) if sc else 0 for x in blk]
            assert all(sc * y == x for x, y in zip(blk, q)), "Q8_0 block is not scale * int8"
            out += struct.pack("<e32b", sc, *q)
        return bytes(out)
    return b"".join(struct.pack("<f", x)[2:] for x in v)


T = [("token_embd.weight", [d, V], 0, pack(0, flat(W["emb"]))), ("output.weight", [d, V], 0, pack(0, flat(W["head"])))]


def add(name, dims, t, v): T.append((name, dims, t, v if isinstance(v, bytes) else pack(t, v)))
def add_pair(pre, fused, na, nb, cols, t, ra, rb):
    """two projections of the same input: two tensors, or one with the rows of a then the rows of b (--fused)"""
    if not a.fused:
        add(pre + na, [cols, len(ra) // cols], t, ra); add(pre + nb, [cols, len(rb) // cols], t, rb)
    else:
        add(pre + fused, [cols, (len(ra) + len(rb)) // cols], t, ra + rb if a.fused == "ab" else rb + ra)
def add_hc(pre, h):
    add(pre + "_norm.weight", [D], 0, [1 + x for x in h["norm"]])
    add(pre + "_up.weight", [RANK, D], h["t"], flat(h["up"]))
    if "inj" in h: add_pair(pre, "_down_inject.weight", "_down.weight", "_inject.weight", D, h["t"], flat(h["down"]), flat(h["inj"]))
    else: add(pre + "_down.weight", [D, RANK], h["t"], flat(h["down"]))


add_hc("output_hc", W["hc"])
for l, p in enumerate(W["l"]):
    b = "blk.%d." % l
    add_hc(b + "hc_attn", p["hc_attn"]); add_hc(b + "hc_ffn", p["hc_ffn"])
    if p["lin"]:
        kd = 2 * NG * DK
        add_pair(b, "attn_qkv_gate.weight", "attn_qkv.weight", "attn_gate.weight", d, PT, flat(p["qkv"][:kd] + tile(p["qkv"][kd:], DV)), flat(tile(p["z"], DV)))
        add_pair(b, "ssm_beta_alpha.weight", "ssm_beta.weight", "ssm_alpha.weight", d, 30, flat(tile(p["be"], 1)), flat(tile(p["al"], 1)))
        add(b + "ssm_conv1d.weight", [CK, C], 0, flat(p["conv"][:kd] + tile(p["conv"][kd:], DV)))
        add(b + "ssm_a", [NV], 0, [-math.exp(x) for x in tile(p["a_log"], 1)])
        add(b + "ssm_dt.bias", [NV], 0, tile(p["dt"], 1))
        add(b + "ssm_norm.weight", [DV], 0, p["norm"])
        add(b + "ssm_out.weight", [INNER, d], PT, flat([tile(r, DV) for r in p["out"]]))
    else:
        add(b + "attn_q.weight", [d, 2 * HEADS * HD], PT, flat(p["q"]))
        add(b + "attn_k.weight", [d, KV * HD], PT, flat(p["k"]))
        add(b + "attn_v.weight", [d, KV * HD], PT, flat(p["v"]))
        add(b + "attn_output.weight", [HEADS * HD, d], PT, flat(p["o"]))
        add(b + "attn_q_norm.weight", [HD], 0, [1 + x for x in p["qn"]])
        add(b + "attn_k_norm.weight", [HD], 0, [1 + x for x in p["kn"]])
        add(b + "indexer.q_proj.weight", [d, IN * IHD], 30, flat(p["iqk"][:IN * IHD]))
        add(b + "indexer.k_proj.weight", [d, IHD], 30, flat(p["iqk"][IN * IHD:]))
        add(b + "indexer.q_norm.weight", [IHD], 0, [1 + x for x in p["iqn"]])
        add(b + "indexer.k_norm.weight", [IHD], 0, [1 + x for x in p["ikn"]])
    add(b + "ffn_gate_inp.weight", [d, E], 30, flat(p["router"]))
    if a.lowexp:
        add(b + "ffn_gate_exps.weight", [d, H, E], 18, p["gate_blob"])
        add(b + "ffn_up_exps.weight", [d, H, E], 18, p["up_blob"])
    else:
        add(b + "ffn_gate_exps.weight", [d, H, E], 0, flat(flat(p["gate"])))
        add(b + "ffn_up_exps.weight", [d, H, E], 0, flat(flat(p["up"])))
    add(b + "ffn_down_exps.weight", [H, d, E], 0 if a.mm and not a.lowexp else 42, p["down_blob"])
    add(b + "ffn_gate_shexp.weight", [d, H], PT, flat(p["sg"]))
    add(b + "ffn_up_shexp.weight", [d, H], PT, flat(p["su"]))
    add(b + "ffn_down_shexp.weight", [H, d], PT, flat(p["sd"]))
    add(b + "ffn_gate_inp_shexp.weight", [d], 30, p["sgate"])
    if l == PLE_L:
        add(b + "ple_key.weight", [PE, D], 30, flat(p["pkey"]))
        add(b + "ple_value.weight", [PE, d], 30, flat(p["pval"]))
        add(b + "ple_conv1d.weight", [PK, D], 1, flat(p["pconv"]))
        for k, n in (("nk", "key"), ("nq", "query"), ("nc", "conv")): add(b + "ple_norm_%s.weight" % n, [D], 0, [1 + x for x in p[k]])

A = "qwen4exp"
tmpl = ("{% for message in messages %}{{'<|im_start|>' + message['role'] + '\\n' + message['content'] + '<|im_end|>' + '\\n'}}"
        "{% endfor %}{% if add_generation_prompt %}{{ '<|im_start|>assistant\\n<think>\\n' }}{% endif %}")
if a.chat: tmpl = TEMPLATES["qwen4"]
kvs = [kv_str("general.architecture", A), kv_u32(A + ".block_count", NL), kv_u32(A + ".context_length", 512), kv_u32(A + ".embedding_length", d),
       kv_u32(A + ".attention.head_count", HEADS), kv_u32(A + ".attention.head_count_kv", KV), kv_f32(A + ".rope.freq_base", BASE),
       kv_f32(A + ".attention.layer_norm_rms_epsilon", EPS), kv_u32(A + ".expert_count", E), kv_u32(A + ".expert_used_count", USED),
       kv_u32(A + ".attention.key_length", HD), kv_u32(A + ".attention.value_length", HD), kv_u32(A + ".expert_feed_forward_length", H),
       kv_u32(A + ".expert_shared_feed_forward_length", H), kv_u32(A + ".ssm.conv_kernel", CK), kv_u32(A + ".ssm.state_size", DK),
       kv_u32(A + ".ssm.group_count", NG), kv_u32(A + ".ssm.time_step_rank", NV), kv_u32(A + ".ssm.inner_size", INNER),
       kv_u32(A + ".full_attention_interval", EVERY), kv_u32(A + ".rope.dimension_count", ROPE), kv_u32(A + ".hyper_connection.count", R),
       kv_u32(A + ".hyper_connection.low_rank", RANK), kv_u32(A + ".attention.indexer.head_count", IN), kv_u32(A + ".attention.indexer.key_length", IHD),
       kv_u32(A + ".attention.indexer.top_k", BUDGET), kv_arr_i32(A + ".attention.compress_ratios", [0 if p["lin"] else RATIO for p in W["l"]]),
       kv_arr_i32(A + ".ple.layers", [PLE_L]), kv_u32(A + ".ple.ngram_size", NGRAM), kv_u32(A + ".ple.heads_per_ngram", HPN),
       kv_u32(A + ".ple.conv_kernel", PK), kv_u32(A + ".ple.eos_token_id", EOS), kv_u32(A + ".ple.image_token_id", IMG_ID), kv_u32(A + ".embedding_length_per_layer_input", PD),
       kv_arr_u64(A + ".ple.layer_multipliers", MULT), kv_arr_u64(A + ".ple.head_offsets", OFF), kv_arr_u64(A + ".ple.head_vocab_sizes", VOC),
       kv_str("tokenizer.ggml.model", "gpt2"), kv_str("tokenizer.ggml.pre", "qwen35"), kv_arr_str("tokenizer.ggml.tokens", tokens),
       kv_arr_i32("tokenizer.ggml.token_type", types), kv_arr_str("tokenizer.ggml.merges", ["h e"]), kv_u32("tokenizer.ggml.bos_token_id", EOS),
       kv_u32("tokenizer.ggml.eos_token_id", 258), kv_bool("tokenizer.ggml.add_bos_token", False), kv_str("tokenizer.chat_template", tmpl)]


def write(path, kvs, tensors):
    info, data, off = b"", [], 0
    for name, dims, t, blob in tensors:
        info += s(name) + struct.pack("<I", len(dims)) + b"".join(struct.pack("<Q", x) for x in dims) + struct.pack("<IQ", t, off)
        blob += b"\0" * ((-len(blob)) % 32)
        data.append(blob); off += len(blob)
    meta = b"GGUF" + struct.pack("<IQQ", 3, len(tensors), len(kvs)) + b"".join(kvs) + info
    with open(path, "wb") as f:
        f.write(meta + b"\0" * ((-len(meta)) % 32) + b"".join(data))


os.makedirs(a.dir, exist_ok=True)
sp = lambda i: [kv_u32("split.no", i), kv_u32("split.count", 2), kv_u32("split.tensors.count", len(T) + 1)]
write(os.path.join(a.dir, "q4-00001-of-00002.gguf"), kvs + sp(0), T)
write(os.path.join(a.dir, "q4-00002-of-00002.gguf"), sp(1), [("per_layer_token_embd.weight", [PD, ROWS], 20, TABLE_BLOB)])


# ---------- reference forward
def sig(x): return 1 / (1 + math.exp(-x)) if x > -700 else 0.0
def silu(x): return x * sig(x)
def mv(M, x): return [sum(map(float.__mul__, r, x)) for r in M]
def rms(x, w1):
    inv = 1 / math.sqrt(sum(v * v for v in x) / len(x) + EPS)
    return [v * inv * w for v, w in zip(x, w1)]
def p1(w): return [1 + v for v in w]
def rms_g(x, w):
    o = []
    for r in range(R): o += rms(x[r * d:(r + 1) * d], p1(w[r * d:(r + 1) * d]))
    return o


def rope(v, pos):
    o, h = list(v), ROPE // 2
    for i in range(h):
        ang = POS[pos][i % 3] * BASE ** (-2 * i / ROPE)
        c, sn = math.cos(ang), math.sin(ang)
        o[i], o[h + i] = v[i] * c - v[h + i] * sn, v[h + i] * c + v[i] * sn
    return o


def hc_read(h, x):
    n = rms_g(x, h["norm"])
    m = [sig(v) for v in mv(h["up"], [silu(v / R) for v in mv(h["down"], n)])]
    mixed = [sum(m[r * d + i] * n[r * d + i] for r in range(R)) / R for i in range(d)]
    inj = [2 * sig(v / R) for v in mv(h["inj"], n)] if "inj" in h else None
    if a.mutate == "meaninject" and inj: inj = [1.0] * R
    return mixed, inj


def hc_write(x, y, inj): return [x[r * d + i] + inj[r] * y[i] for r in range(R) for i in range(d)]


def linear_attn(p, xs):
    n = len(xs)
    raw = [mv(p["qkv"], x) for x in xs]
    S = [[[0.0] * DV for _ in range(DK)] for _ in range(NV)]
    outs = []
    for t in range(n):
        y = []
        for ch in range(C):
            y.append(silu(sum(p["conv"][ch][CK - 1 - k] * raw[t - k][ch] for k in range(CK) if t - k >= 0)))
        l2 = lambda v: [x / math.sqrt(sum(u * u for u in v) + 1e-6) for x in v]
        q = [[x / math.sqrt(DK) for x in l2(y[g * DK:(g + 1) * DK])] for g in range(NG)]
        k = [l2(y[(NG + g) * DK:(NG + g + 1) * DK]) for g in range(NG)]
        v = [y[2 * NG * DK + h * DV:2 * NG * DK + (h + 1) * DV] for h in range(NV)]
        al, be, z = mv(p["al"], xs[t]), mv(p["be"], xs[t]), mv(p["z"], xs[t])
        o = []
        for h in range(NV):
            g = h % NG if a.mutate == "notile" else h // (NV // NG)
            dec = math.exp(-math.exp(p["a_log"][h]) * math.log1p(math.exp(al[h] + p["dt"][h])))
            Sh = S[h]
            for i in range(DK): Sh[i] = [u * dec for u in Sh[i]]
            kv = [sum(Sh[i][j] * k[g][i] for i in range(DK)) for j in range(DV)]
            dl = [(v[h][j] - kv[j]) * sig(be[h]) for j in range(DV)]
            for i in range(DK):
                for j in range(DV): Sh[i][j] += k[g][i] * dl[j]
            oh = rms([sum(Sh[i][j] * q[g][i] for i in range(DK)) for j in range(DV)], p["norm"])
            gate = silu if a.mutate == "silu" else sig
            o += [oh[j] * gate(z[h * DV + j]) for j in range(DV)]
        outs.append(mv(p["out"], o))
    return outs


SEEN = [0, 0]


def attention(p, xs):
    n = len(xs)
    qg, K, VV, iqk = [mv(p["q"], x) for x in xs], [mv(p["k"], x) for x in xs], [mv(p["v"], x) for x in xs], [mv(p["iqk"], x) for x in xs]
    K = [[rope(rms(K[t][h * HD:(h + 1) * HD], p1(p["kn"])), t) for h in range(KV)] for t in range(n)]
    outs = []
    for t in range(n):
        nb = (t + 1) // RATIO
        scores = []
        for b in range(nb):
            idx = range(b * RATIO, (b + 1) * RATIO)
            pooled = [sum(iqk[i][IN * IHD + j] for i in idx) / RATIO for j in range(IHD)]
            key = rope(rms(pooled, p1(p["ikn"])), idx[-1] if a.mutate == "rowpos" else idx[0])
            sc = 0.0
            for h in range(IN):
                q = rope(rms(iqk[t][h * IHD:(h + 1) * IHD], p1(p["iqn"])), t)
                u = sum(x * y for x, y in zip(q, key))
                sc += u if a.mutate == "norelu" else max(0.0, u)
            scores.append(sc / math.sqrt(IHD))
        top = sorted(range(nb), key=lambda b: (-scores[b], b))[:BUDGET // RATIO]
        vis = set(range(nb * RATIO, t + 1))
        for b in top: vis |= set(range(b * RATIO, (b + 1) * RATIO))
        if a.mutate == "nosparse": vis = set(range(t + 1))
        SEEN[0] += len(vis); SEEN[1] += t + 1
        o = []
        for h in range(HEADS):
            q = rope(rms(qg[t][2 * h * HD:(2 * h + 1) * HD], p1(p["qn"])), t)
            g = qg[t][(2 * h + 1) * HD:(2 * h + 2) * HD]
            kh = h // (HEADS // KV)
            vs = sorted(vis)
            e = [sum(x * y for x, y in zip(q, K[i][kh])) / math.sqrt(HD) for i in vs]
            mx = max(e)
            e = [math.exp(x - mx) for x in e]
            sm = sum(e)
            o += [sum(w / sm * VV[i][kh * HD + j] for w, i in zip(e, vs)) * sig(g[j]) for j in range(HD)]
        outs.append(mv(p["o"], o))
    return outs


def moe(p, x):
    lg = mv(p["router"], x)
    mx = max(lg)
    pr = [math.exp(v - mx) for v in lg]
    sm = sum(pr)
    pr = [v / sm for v in pr]
    top = sorted(range(E), key=lambda e: -pr[e])[:USED]
    tot = sum(pr[e] for e in top)
    o = [0.0] * d
    for e in top:
        y = mv(p["down"][e], [silu(g) * u for g, u in zip(mv(p["gate"][e], x), mv(p["up"][e], x))])
        o = [s0 + pr[e] / tot * v for s0, v in zip(o, y)]
    y = mv(p["sd"], [silu(g) * u for g, u in zip(mv(p["sg"], x), mv(p["su"], x))])
    w = sig(sum(u * v for u, v in zip(p["sgate"], x)))
    return [s0 + w * v for s0, v in zip(o, y)]


def ngram_rows(t):
    """hash rows of the n-grams that end at t; a token further back than the last end of text counts as end of text"""
    seg = 0
    for i in range(t - 1, -1, -1):
        if IDS[i] == EOS and a.mutate != "noeos":
            seg = i + 1
            break
    sh = [IDS[t - k] if t - k >= seg and (k == 0 or t - seg >= k) else EOS for k in range(NGRAM)]
    ids = []
    for g in range(2, NGRAM + 1):
        mix = sh[0] * MULT[0]
        for k in range(1, g): mix ^= sh[k] * MULT[k]
        for i in range(HPN):
            h = (g - 2) * HPN + i
            ids.append(mix % VOC[h] + OFF[h])
    return ids


def ple(p, X):
    gv, nm = [], []
    for t, x in enumerate(X):
        e = [v for r in ngram_rows(t) for v in TABLE[r]]
        k, v, q = rms_g(mv(p["pkey"], e), p["nk"]), mv(p["pval"], e), rms_g(x, p["nq"])
        o = []
        for r in range(R):
            g = sum(x1 * y1 for x1, y1 in zip(k[r * d:(r + 1) * d], q[r * d:(r + 1) * d])) / math.sqrt(d)
            g = math.copysign(math.sqrt(max(abs(g), 1e-6)), g) if g else 0.0
            o += [sig(g) * u for u in v]
        gv.append(o); nm.append(rms_g(o, p["nc"]))
    dil = 1 if a.mutate == "nodilation" else NGRAM
    out = []
    for t, x in enumerate(X):
        y = [silu(sum(p["pconv"][i][PK - 1 - k] * nm[t - k * dil][i] for k in range(PK) if t - k * dil >= 0)) for i in range(D)]
        out.append([x[i] + gv[t][i] + y[i] for i in range(D)])
    return out


EMB = [W["emb"][i] if i < V else None for i in IDS]
for t, i in enumerate(FILE_IDS):
    if i >= VIS_BASE: EMB[t] = IMGS[i - VIS_BASE >> 16][2][i & 0xFFFF]
X = [e * R for e in EMB]
states = []
for l, p in enumerate(W["l"]):
    if l == PLE_L: X = ple(p, X)
    rd = [hc_read(p["hc_attn"], x) for x in X]
    ys = (linear_attn if p["lin"] else attention)(p, [r[0] for r in rd])
    X = [hc_write(x, y, r[1]) for x, y, r in zip(X, ys, rd)]
    nx = []
    for x in X:
        m, inj = hc_read(p["hc_ffn"], x)
        nx.append(hc_write(x, moe(p, m), inj))
    X = nx
    states.append(X)
logits = [mv(W["head"], hc_read(W["hc"], x)[0]) for x in X]
with open(os.path.join(a.dir, "ref.bin"), "wb") as f:
    f.write(b"Q4RF" + struct.pack("<4i", a.n, NL, D, V) + struct.pack("<%di" % a.n, *FILE_IDS))
    for t in range(a.n):
        for l in range(NL): f.write(struct.pack("<%df" % D, *states[l][t]))
    for t in range(a.n): f.write(struct.pack("<%df" % V, *logits[t]))
    if IMGS:
        f.write(b"Q4IM" + struct.pack("<i", len(IMGS)))
        for gh, gw, e in IMGS: f.write(struct.pack("<2i", gh, gw) + struct.pack("<%df" % (gh * gw * d), *flat(e)))
print("%s: %d tokens, %d layers, sparse attention sees %d of %d positions, largest logit %.2f"
      % (a.dir, a.n, NL, SEEN[0], SEEN[1], max(abs(v) for r in logits for v in r)))
