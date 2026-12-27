#!/usr/bin/env python3
"""make_tiny_gguf: writes a tiny llama-architecture GGUF with random weights (about 1 MB).

It produces nonsense text, on purpose: it exists to test everything around the model (the HTTP server and its
APIs, streaming, stop sequences, queues, sessions, tokenizer plumbing) on any machine in a second, without
downloading a real model. Byte-level BPE vocabulary (every byte has a token), ChatML special tokens and a ChatML
chat template, so katana treats it like a Qwen-style chat model.

  python3 tools/tinymodel/make_tiny_gguf.py /tmp/tiny.gguf [--seed 1] [--no-eos]

--no-eos makes the end-of-turn token unlikely, so answers run until max_tokens (for testing length limits).
--arch qwen2 --kv 2 gives the other attention layout (RoPE in halves, q/k/v bias, grouped-query attention).
--arch qwen3 adds per-head q/k norm; --arch qwen3moe / olmoe give mixture-of-experts layers (--experts, --used,
--shared, --dense). --arch qwen35moe (Qwen3.6 layout) / qwen35 (dense): Gated DeltaNet layers alternating with gated
attention (partial RoPE, per-head q/k norm, sigmoid output gate); qwen35moe uses MoE with a gated shared expert.
--arch gemma4 (Gemma 4 26B-A4B layout): a sliding-window layer and a global layer with different head widths and
kv heads, the global one without attn_v, extra norms, GELU, a dense FFN in parallel with the experts (fused gate/up),
per-expert scales, embedding scale and a final logit softcap. --dense 2 drops the experts.
"""
import argparse, random, struct, sys


def bytes_to_unicode():
    bs = list(range(ord("!"), ord("~") + 1)) + list(range(ord("¡"), ord("¬") + 1)) + list(range(ord("®"), ord("ÿ") + 1))
    cs = bs[:]
    n = 0
    for b in range(256):
        if b not in bs:
            bs.append(b)
            cs.append(256 + n)
            n += 1
    return {b: chr(c) for b, c in zip(bs, cs)}


def s(x):
    b = x.encode("utf-8")
    return struct.pack("<Q", len(b)) + b


def kv_str(k, v): return s(k) + struct.pack("<I", 8) + s(v)
def kv_u32(k, v): return s(k) + struct.pack("<I", 4) + struct.pack("<I", v)
def kv_f32(k, v): return s(k) + struct.pack("<I", 6) + struct.pack("<f", v)
def kv_bool(k, v): return s(k) + struct.pack("<I", 7) + struct.pack("<B", 1 if v else 0)


def kv_arr_str(k, vals):
    return s(k) + struct.pack("<I", 9) + struct.pack("<IQ", 8, len(vals)) + b"".join(s(v) for v in vals)


def kv_arr_bool(k, vals):
    return s(k) + struct.pack("<I", 9) + struct.pack("<IQ", 7, len(vals)) + b"".join(struct.pack("<B", 1 if v else 0) for v in vals)


def kv_arr_i32(k, vals):
    return s(k) + struct.pack("<I", 9) + struct.pack("<IQ", 5, len(vals)) + b"".join(struct.pack("<i", v) for v in vals)


def make_parser():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--no-eos", action="store_true")
    ap.add_argument("--arch", default="llama", choices=["llama", "qwen2", "qwen3", "qwen3moe", "olmoe", "qwen35moe", "qwen35", "gemma4"],
                    help="qwen2: RoPE in halves and q/k/v bias; qwen3: per-head q/k norm; qwen3moe, olmoe: mixture of experts")
    ap.add_argument("--experts", type=int, default=8, help="MoE: experts per layer")
    ap.add_argument("--used", type=int, default=2, help="MoE: experts per token")
    ap.add_argument("--shared", action="store_true", help="MoE: add a shared expert with a sigmoid gate")
    ap.add_argument("--dense", type=int, default=0, help="MoE: leading dense layers")
    ap.add_argument("--template", default="chatml", choices=["chatml", "chatml-xml", "qwen4", "gemma4", "glm"],
                    help="chat template written to the file (decides the chat and tool-call format katana uses)")
    ap.add_argument("--kv", type=int, default=4, help="key/value heads (fewer than 4 = grouped-query attention)")
    ap.add_argument("--vision", action="store_true", help="adds the image start and end tokens at the end of the vocabulary")
    ap.add_argument("--gpu", action="store_true", help="qwen35moe with the dimensions the Vulkan graph needs")
    ap.add_argument("--dim", type=int, default=0, help="embedding width (default 64; a multiple of 256 lets the K-quant types apply)")
    ap.add_argument("--pre", default="default", help="tokenizer.ggml.pre written to the file (katana convert writes qwen35)")
    ap.add_argument("--round", default="none", choices=["none", "bf16", "f16"],
                    help="round every weight to this precision, so a checkpoint stored in it holds exactly the same values (used by tools/convert)")
    return ap


def round_values(vals, kind):
    if kind == "none":
        return vals
    if kind == "f16":
        return list(struct.unpack("<%de" % len(vals), struct.pack("<%de" % len(vals), *vals)))
    out = []
    for v in vals:                    # bf16: the top 16 bits of the float32, rounded to nearest even
        x = struct.unpack("<I", struct.pack("<f", v))[0]
        x = (x + 0x7FFF + ((x >> 16) & 1)) & 0xFFFF0000
        out.append(struct.unpack("<f", struct.pack("<I", x))[0])
    return out


def build(a):
    """Returns (kvs, tensors, info): the GGUF key-values, the tensors [(name, dims, values)] and the facts a Hugging Face
    checkpoint writer needs (tokens, merges, token types, template, special ids, dimensions)."""
    rnd = random.Random(a.seed)

    b2u = bytes_to_unicode()
    tokens = [b2u[b] for b in range(256)]
    merges = []
    for pair in ["h e", "l l", "o Ġ", "Ġ t", "t h", "e r", "i n", "a n", "Ġ a", "o u"]:
        x, y = pair.split()
        merges.append(pair)
        tokens.append(x + y)
    types = [1] * len(tokens)
    specials = ["<|endoftext|>", "<|im_start|>", "<|im_end|>"]
    if a.template == "gemma4":       # o agente para a geracao do Gemma 4 em <|tool_response> (precisa existir no vocabulario)
        specials.append("<|tool_response>")
    if a.template == "glm":          # marcas de turno do GLM (o fim da resposta e a abertura do proximo turno)
        specials += ["[gMASK]", "<sop>", "<|system|>", "<|user|>", "<|assistant|>", "<|observation|>"]
    if a.vision: specials += ["<|vision_start|>", "<|vision_end|>"]
    for sp in specials:
        tokens.append(sp)
        types.append(3)
    eos = tokens.index("<|im_end|>")
    if a.template == "gemma4":
        # marcas do Gemma 4 com os tipos do modelo de verdade: 3 (controle) para turno, declaracao e <|think|>; 4 (definido
        # pelo usuario, nao para a geracao) para chamada, resposta, aspas e canal. O fim de turno <turn|> e o eos
        for sp, ty in [("<|turn>", 3), ("<turn|>", 3), ("<|tool>", 3), ("<tool|>", 3), ("<|think|>", 3), ("<|tool_call>", 4),
                       ("<tool_call|>", 4), ("<|tool_response>", 4), ("<tool_response|>", 4), ('<|"|>', 4), ("<|channel>", 4), ("<channel|>", 4)]:
            tokens.append(sp)
            types.append(ty)
        eos = tokens.index("<turn|>")
    V = len(tokens)

    dim, heads, hidden, layers, ctx = 64, 4, 128, 2, 512
    if a.gpu: dim = 128
    if a.dim: dim = a.dim
    A, kvh = a.arch, a.kv
    kvd = dim // heads * kvh
    hd = dim // heads
    moe = A in ("qwen3moe", "olmoe", "qwen35moe")
    g4 = A == "gemma4"
    g4_swa, g4_kv, g4_hd, g4_hds, g4_win = [1, 0], [2, 1], 16, 8, 4    # camada 0 local (janela 4, cabeca 8), camada 1 global
    hyb = A in ("qwen35moe", "qwen35")
    if A == "qwen35moe": a.shared = True
    dk, ng, nv, dv, CK = 16, 2, 4, 16, 4            # DeltaNet: largura de q/k, grupos, cabecas v, largura v, janela da convolucao
    if a.gpu: dk, ng, nv, dv = 128, 16, 32, 128
    inner, CH = nv * dv, 2 * ng * dk + nv * dv
    E, He, Hs = a.experts, 64 if a.gpu else 32, 64
    tmpl = TEMPLATES[a.template]
    # raciocinio <think> no prompt de geracao so nas arquiteturas do Qwen3.6/3.8, nos dois templates ChatML (como o modelo real)
    if a.template == "chatml-xml" and A not in ("qwen35moe", "qwen35"):
        tmpl = tmpl.replace(_THINK_GEN, "")
    if a.template == "chatml" and A in ("qwen35moe", "qwen35"):
        gen = "{% if add_generation_prompt %}<|im_start|>assistant\n{% endif %}"
        assert tmpl.count(gen) == 1
        tmpl = tmpl.replace(gen, "{% if add_generation_prompt %}<|im_start|>assistant\n" + _THINK_GEN + "{% endif %}")
        asst = "{% elif m.role == 'assistant' %}<|im_start|>assistant\n{{ m.content }}"     # resposta com raciocinio, como no real
        assert tmpl.count(asst) == 1
        tmpl = tmpl.replace(asst, "{% elif m.role == 'assistant' %}<|im_start|>assistant\n"
                            "{% if m.reasoning_content %}<think>\n{{ m.reasoning_content }}\n</think>\n\n{% endif %}{{ m.content }}")
    kvs = [
        kv_str("general.architecture", A),
        kv_str("general.name", "katana-tiny-test"),
        kv_u32("general.alignment", 32),
        kv_u32(A + ".context_length", ctx),
        kv_u32(A + ".embedding_length", dim),
        kv_u32(A + ".block_count", layers),
        kv_u32(A + ".feed_forward_length", hidden),
        kv_u32(A + ".attention.head_count", heads),
        *([kv_u32(A + ".attention.head_count_kv", kvh)] if not g4 else []),
        kv_f32(A + ".rope.freq_base", 10000.0),
        kv_f32(A + ".attention.layer_norm_rms_epsilon", 1e-5),
        *([kv_u32(A + ".expert_count", E), kv_u32(A + ".expert_used_count", a.used), kv_u32(A + ".expert_feed_forward_length", He)] if moe or (g4 and a.dense < layers) else []),
        *([kv_arr_bool(A + ".attention.sliding_window_pattern", g4_swa), kv_arr_i32(A + ".attention.head_count_kv", g4_kv),
           kv_u32(A + ".attention.sliding_window", g4_win), kv_u32(A + ".attention.key_length", g4_hd),
           kv_u32(A + ".attention.value_length", g4_hd), kv_u32(A + ".attention.key_length_swa", g4_hds),
           kv_f32(A + ".rope.freq_base_swa", 10000.0), kv_f32(A + ".final_logit_softcapping", 30.0)] if g4 else []),
        *([kv_u32(A + ".expert_shared_feed_forward_length", Hs)] if moe and a.shared else []),
        *([kv_u32(A + ".leading_dense_block_count", a.dense)] if moe and a.dense else []),
        *([kv_u32(A + ".ssm.conv_kernel", CK), kv_u32(A + ".ssm.state_size", dk), kv_u32(A + ".ssm.group_count", ng),
           kv_u32(A + ".ssm.time_step_rank", nv), kv_u32(A + ".ssm.inner_size", inner), kv_u32(A + ".full_attention_interval", 2),
           kv_u32(A + ".rope.dimension_count", hd // 2), kv_u32(A + ".attention.key_length", hd)] if hyb else []),
        kv_str("tokenizer.ggml.model", "gpt2"),
        kv_str("tokenizer.ggml.pre", a.pre),
        kv_arr_str("tokenizer.ggml.tokens", tokens),
        kv_arr_i32("tokenizer.ggml.token_type", types),
        kv_arr_str("tokenizer.ggml.merges", merges),
        kv_u32("tokenizer.ggml.bos_token_id", tokens.index("<|endoftext|>")),
        kv_u32("tokenizer.ggml.eos_token_id", eos),
        kv_bool("tokenizer.ggml.add_bos_token", False),
        kv_str("tokenizer.chat_template", tmpl),
    ]

    def rand(n, scale):
        return [rnd.gauss(0.0, scale) for _ in range(n)]

    tensors = [("token_embd.weight", [dim, V], rand(V * dim, 0.5)),
               ("output_norm.weight", [dim], [1.0] * dim)]
    out = rand(V * dim, 0.5)
    if a.no_eos:
        for i in range(dim):
            out[eos * dim + i] = 0.0
    if not g4:                       # gemma4: saida amarrada ao embedding
        tensors.append(("output.weight", [dim, V], out))
    else:
        emb = rand(V * dim, 0.05)
        if a.no_eos:                 # gemma4 (saida amarrada): nenhuma marca especial sai na geracao, o texto e sempre longo
            for t in range(V):
                if types[t] != 1:
                    for i in range(dim):
                        emb[t * dim + i] = 0.0
        tensors[0] = ("token_embd.weight", [dim, V], emb)
    for l in range(layers):
        if g4:
            p = "blk.%d." % l
            hdl = g4_hds if g4_swa[l] else g4_hd
            ql, kl = heads * hdl, g4_kv[l] * hdl
            nrm = lambda n: [1.0 + rnd.gauss(0, 0.1) for _ in range(n)]
            tensors += [(p + "attn_norm.weight", [dim], nrm(dim)),
                        (p + "attn_q.weight", [dim, ql], rand(dim * ql, 0.1)),
                        (p + "attn_k.weight", [dim, kl], rand(dim * kl, 0.1)),
                        (p + "attn_output.weight", [ql, dim], rand(dim * ql, 0.1)),
                        (p + "attn_q_norm.weight", [hdl], nrm(hdl)),
                        (p + "attn_k_norm.weight", [hdl], nrm(hdl)),
                        (p + "post_attention_norm.weight", [dim], nrm(dim)),
                        (p + "ffn_norm.weight", [dim], nrm(dim)),
                        (p + "ffn_gate.weight", [dim, hidden], rand(dim * hidden, 0.1)),
                        (p + "ffn_up.weight", [dim, hidden], rand(dim * hidden, 0.1)),
                        (p + "ffn_down.weight", [hidden, dim], rand(dim * hidden, 0.1)),
                        (p + "post_ffw_norm.weight", [dim], nrm(dim)),
                        (p + "layer_output_scale.weight", [1], [0.8 + 0.1 * l])]
            if g4_swa[l]:            # a global fica sem attn_v (v sai de k)
                tensors += [(p + "attn_v.weight", [dim, kl], rand(dim * kl, 0.1))]
            if l >= a.dense:
                tensors += [(p + "ffn_gate_inp.weight", [dim, E], rand(dim * E, 0.3)),
                            (p + "ffn_gate_inp.scale", [dim], nrm(dim)),
                            (p + "pre_ffw_norm_2.weight", [dim], nrm(dim)),
                            (p + "post_ffw_norm_1.weight", [dim], nrm(dim)),
                            (p + "post_ffw_norm_2.weight", [dim], nrm(dim)),
                            (p + "ffn_gate_up_exps.weight", [dim, 2 * He, E], rand(dim * 2 * He * E, 0.1)),
                            (p + "ffn_down_exps.weight", [He, dim, E], rand(dim * He * E, 0.1)),
                            (p + "ffn_down_exps.scale", [E], [1.0 + rnd.gauss(0, 0.2) for _ in range(E)])]
            continue
        p = "blk.%d." % l
        tensors += [(p + "attn_norm.weight", [dim], [1.0] * dim)]
        lin = hyb and (l + 1) % 2 != 0
        if lin:
            tensors += [(p + "attn_qkv.weight", [dim, CH], rand(dim * CH, 0.1)),
                        (p + "attn_gate.weight", [dim, inner], rand(dim * inner, 0.1)),
                        (p + "ssm_alpha.weight", [dim, nv], rand(dim * nv, 0.1)),
                        (p + "ssm_beta.weight", [dim, nv], rand(dim * nv, 0.1)),
                        (p + "ssm_out.weight", [inner, dim], rand(dim * inner, 0.1)),
                        (p + "ssm_conv1d.weight", [CK, CH], rand(CK * CH, 0.4)),
                        (p + "ssm_a", [nv], [-0.5 - rnd.random() for _ in range(nv)]),
                        (p + "ssm_dt.bias", [nv], rand(nv, 0.5)),
                        (p + "ssm_norm.weight", [dv], [1.0 + rnd.gauss(0, 0.1) for _ in range(dv)])]
        else:
            qrows = 2 * dim if hyb else dim
            tensors += [(p + "attn_q.weight", [dim, qrows], rand(dim * qrows, 0.1)),
                        (p + "attn_k.weight", [dim, kvd], rand(dim * kvd, 0.1)),
                        (p + "attn_v.weight", [dim, kvd], rand(dim * kvd, 0.1)),
                        (p + "attn_output.weight", [dim, dim], rand(dim * dim, 0.1))]
        tensors += [(p + ("post_attention_norm.weight" if hyb else "ffn_norm.weight"), [dim], [1.0] * dim)]
        if moe and l >= a.dense:
            tensors += [(p + "ffn_gate_inp.weight", [dim, E], rand(dim * E, 0.3)),
                        (p + "ffn_gate_exps.weight", [dim, He, E], rand(dim * He * E, 0.1)),
                        (p + "ffn_up_exps.weight", [dim, He, E], rand(dim * He * E, 0.1)),
                        (p + "ffn_down_exps.weight", [He, dim, E], rand(dim * He * E, 0.1))]
            if a.shared:
                tensors += [(p + "ffn_gate_shexp.weight", [dim, Hs], rand(dim * Hs, 0.1)),
                            (p + "ffn_up_shexp.weight", [dim, Hs], rand(dim * Hs, 0.1)),
                            (p + "ffn_down_shexp.weight", [Hs, dim], rand(dim * Hs, 0.1)),
                            (p + "ffn_gate_inp_shexp.weight", [dim], rand(dim, 0.3))]
        else:
            tensors += [(p + "ffn_gate.weight", [dim, hidden], rand(dim * hidden, 0.1)),
                        (p + "ffn_up.weight", [dim, hidden], rand(dim * hidden, 0.1)),
                        (p + "ffn_down.weight", [hidden, dim], rand(dim * hidden, 0.1))]
        if A in ("qwen3", "qwen3moe") or (hyb and not lin):
            tensors += [(p + "attn_q_norm.weight", [hd], [1.0 + rnd.gauss(0, 0.1) for _ in range(hd)]),
                        (p + "attn_k_norm.weight", [hd], [1.0 + rnd.gauss(0, 0.1) for _ in range(hd)])]
        if A == "olmoe":
            tensors += [(p + "attn_q_norm.weight", [dim], [1.0 + rnd.gauss(0, 0.1) for _ in range(dim)]),
                        (p + "attn_k_norm.weight", [kvd], [1.0 + rnd.gauss(0, 0.1) for _ in range(kvd)])]
        if A == "qwen2":
            tensors += [(p + "attn_q.bias", [dim], rand(dim, 0.1)), (p + "attn_k.bias", [kvd], rand(kvd, 0.1)),
                        (p + "attn_v.bias", [kvd], rand(kvd, 0.1))]

    if a.round != "none":
        tensors = [(n, d, round_values(v, a.round)) for n, d, v in tensors]
    info = dict(tokens=tokens, types=types, merges=merges, tmpl=tmpl, eos=eos, bos=tokens.index("<|endoftext|>"), V=V, dim=dim,
                heads=heads, kvh=kvh, hd=hd, hidden=hidden, layers=layers, ctx=ctx, E=E, used=a.used, He=He, Hs=Hs, dk=dk, ng=ng, nv=nv,
                dv=dv, CK=CK, inner=inner, CH=CH, arch=A, hyb=hyb, moe=moe, dense=a.dense)
    return kvs, tensors, info



# Templates de conversa minimos, escritos para os testes (o katana deriva deles o formato de conversa e de chamada,
# como faz com o template de um modelo de verdade: src/engine/dialect_parts.c). Mesma forma dos modelos de trabalho,
# inclusive nos detalhes que o dialeto precisa achar: |trim no texto do sistema e do usuario (Qwen3.6, Gemma 4; o GLM
# nao apara) e o canal de pensamento que o Gemma 4 abre depois de resultados com o raciocinio ligado.
_CHATML_HEAD = (
    "{% if tools %}<|im_start|>system\n{% if messages[0].role == 'system' %}{{ messages[0].content | trim }}\n\n{% endif %}"
    "# Tools\n\n<tools>{% for t in tools %}\n{{ t | tojson }}{% endfor %}\n</tools><|im_end|>\n"
    "{% elif messages[0].role == 'system' %}<|im_start|>system\n{{ messages[0].content | trim }}<|im_end|>\n{% endif %}")
_CHATML_TOOL = (
    "{% elif m.role == 'tool' %}{% if loop.first or messages[loop.index0 - 1].role != 'tool' %}<|im_start|>user{% endif %}{{ '\\n' }}"
    "<tool_response>\n{{ m.content }}\n</tool_response>"
    "{% if loop.last or messages[loop.index0 + 1].role != 'tool' %}<|im_end|>\n{% endif %}")
_THINK_GEN = "{% if enable_thinking is defined and not enable_thinking %}<think>\n\n</think>\n\n{% else %}<think>\n{% endif %}"
TEMPLATES = {
    # chamadas em JSON
    "chatml": _CHATML_HEAD + (
        "{% for m in messages %}{% if m.role == 'user' %}<|im_start|>user\n{{ m.content | trim }}<|im_end|>\n"
        "{% elif m.role == 'assistant' %}<|im_start|>assistant\n{{ m.content }}"
        "{% if m.tool_calls %}{% for tc in m.tool_calls %}{% if m.content or not loop.first %}\n{% endif %}<tool_call>\n"
        "{\"name\": \"{{ tc.function.name }}\", \"arguments\": {{ tc.function.arguments | tojson }}}\n</tool_call>{% endfor %}{% endif %}<|im_end|>\n"
        + _CHATML_TOOL + "{% endif %}{% endfor %}"
        "{% if add_generation_prompt %}<|im_start|>assistant\n{% endif %}"),
    # chamadas em XML e raciocinio <think>, como o Qwen3.6
    "chatml-xml": _CHATML_HEAD + (
        "{% for m in messages %}{% if m.role == 'user' %}<|im_start|>user\n{{ m.content | trim }}<|im_end|>\n"
        "{% elif m.role == 'assistant' %}<|im_start|>assistant\n"
        "{% if m.reasoning_content %}<think>\n{{ m.reasoning_content }}\n</think>\n\n{% endif %}{{ m.content }}"
        "{% if m.tool_calls %}{% for tc in m.tool_calls %}{% if m.content or not loop.first %}\n{% endif %}<tool_call>\n<function={{ tc.function.name }}>\n"
        "{% for k, v in tc.function.arguments | items %}<parameter={{ k }}>\n{{ v }}\n</parameter>\n{% endfor %}</function>\n</tool_call>{% endfor %}{% endif %}<|im_end|>\n"
        + _CHATML_TOOL + "{% endif %}{% endfor %}"
        "{% if add_generation_prompt %}<|im_start|>assistant\n"
        + _THINK_GEN + "{% endif %}"),
    # formato do Qwen4: raciocinio e ferramentas num turno de sistema proprio, chamadas em XML sem separador e cada
    # resultado num turno <|im_start|>tool, sem <tool_response>
    "qwen4": (
        "<|im_start|>system\nReasoning effort is set to "
        "{% if enable_thinking is defined and not enable_thinking %}off{% else %}high{% endif %}."
        "{% if tools %}\n\n# Tools\n\n<tools>{% for t in tools %}\n{{ t | tojson }}{% endfor %}\n</tools>\n\n"
        "<tool_call>\n<function={function-name}>\n<parameter={parameter-name}>\n{parameter-value}\n</parameter>\n</function>\n</tool_call>"
        "{% endif %}<|im_end|>\n"
        "{% for m in messages %}{% if m.role == 'system' %}<|im_start|>system\n{{ m.content }}<|im_end|>\n"
        "{% elif m.role == 'user' %}<|im_start|>user\n{{ m.content }}<|im_end|>\n"
        "{% elif m.role == 'assistant' %}<|im_start|>assistant\n<think>{% if m.reasoning_content %}{{ m.reasoning_content }}{% endif %}</think>{{ m.content }}"
        "{% if m.tool_calls %}{% for tc in m.tool_calls %}<tool_call>\n<function={{ tc.function.name }}>\n"
        "{% for k, v in tc.function.arguments | items %}<parameter={{ k }}>\n{% if v is string %}{{ v }}{% else %}{{ v | tojson }}{% endif %}{{ '\\n' }}</parameter>\n"
        "{% endfor %}</function>\n</tool_call>{% endfor %}{% endif %}<|im_end|>\n"
        "{% elif m.role == 'tool' %}<|im_start|>tool\n{{ m.content }}\n<|im_end|>\n{% endif %}{% endfor %}"
        "{% if add_generation_prompt %}<|im_start|>assistant\n"
        "{% if enable_thinking is defined and not enable_thinking %}<think></think>{% else %}<think>\n{% endif %}{% endif %}"),
    # Gemma 4: chamadas <|tool_call>call:nome{..}<tool_call|>, resultados dentro do turno do modelo, canal de raciocinio
    "gemma4": (
        "{% if messages[0].role == 'system' or tools or enable_thinking %}<|turn>system\n"
        "{% if enable_thinking %}<|think|>\n{% endif %}{% if messages[0].role == 'system' %}{{ messages[0].content | trim }}{% endif %}"
        "{% for t in tools %}<|tool>declaration:{{ t.function.name }}{}<tool|>{% endfor %}<turn|>\n{% endif %}"
        "{% for m in messages %}{% if m.role == 'user' %}{% if not loop.first and messages[loop.index0 - 1].role == 'tool' %}<turn|>\n{% endif %}"
        "<|turn>user\n{{ m.content | trim }}<turn|>\n"
        "{% elif m.role == 'assistant' %}{% if loop.first or messages[loop.index0 - 1].role != 'tool' %}<|turn>model\n{% endif %}"
        "{% if m.reasoning_content %}<|channel>thought\n{{ m.reasoning_content }}<channel|>{% endif %}{{ m.content }}"
        "{% if m.tool_calls %}{% for tc in m.tool_calls %}<|tool_call>call:{{ tc.function.name }}{{ '{' }}"
        "{% for k, v in tc.function.arguments | items %}{% if not loop.first %},{% endif %}{{ k }}:<|\"|>{{ v }}<|\"|>{% endfor %}{{ '}' }}<tool_call|>{% endfor %}"
        "{% else %}<turn|>\n{% endif %}"
        "{% elif m.role == 'tool' %}<|tool_response>response:{{ m.name }}{value:<|\"|>{{ m.content }}<|\"|>}<tool_response|>{% endif %}{% endfor %}"
        "{% if add_generation_prompt and messages[-1].role != 'tool' %}<|turn>model\n"
        "{% if not enable_thinking %}<|channel>thought\n<channel|>{% endif %}"
        "{% elif add_generation_prompt and enable_thinking %}<|channel>thought\n{% endif %}"),
    # GLM 4.5 em diante: marcas sem quebra de linha, chamada nome<arg_key>k</arg_key><arg_value>v</arg_value>
    "glm": (
        "[gMASK]<sop>{% if tools %}<|system|>\n# Tools\n\n<tools>{% for t in tools %}\n{{ t | tojson }}{% endfor %}\n</tools>{% endif %}"
        "{% for m in messages %}{% if m.role == 'user' %}<|user|>{{ m.content }}"
        "{% elif m.role == 'assistant' %}<|assistant|>{% if m.reasoning_content %}<think>{{ m.reasoning_content }}</think>{% else %}</think>{% endif %}{{ m.content }}"
        "{% if m.tool_calls %}{% for tc in m.tool_calls %}<tool_call>{{ tc.function.name }}"
        "{% for k, v in tc.function.arguments | items %}<arg_key>{{ k }}</arg_key><arg_value>{{ v }}</arg_value>{% endfor %}</tool_call>{% endfor %}{% endif %}"
        "{% elif m.role == 'tool' %}{% if loop.first or messages[loop.index0 - 1].role != 'tool' %}<|observation|>{% endif %}<tool_response>{{ m.content }}</tool_response>"
        "{% elif m.role == 'system' %}<|system|>{{ m.content }}{% endif %}{% endfor %}"
        "{% if add_generation_prompt %}<|assistant|>{% if enable_thinking is defined and not enable_thinking %}</think>{% else %}<think>{% endif %}{% endif %}"),
}


def main():
    a = make_parser().parse_args()
    kvs, tensors, info = build(a)
    V = info["V"]
    head = b"GGUF" + struct.pack("<IQQ", 3, len(tensors), len(kvs)) + b"".join(kvs)
    info, data, off = b"", b"", 0
    for name, dims, vals in tensors:
        info += s(name) + struct.pack("<I", len(dims)) + b"".join(struct.pack("<Q", d) for d in dims)
        info += struct.pack("<IQ", 0, off)
        blob = struct.pack("<%df" % len(vals), *vals)
        blob += b"\0" * ((-len(blob)) % 32)
        data += blob
        off += len(blob)
    meta = head + info
    meta += b"\0" * ((-len(meta)) % 32)
    with open(a.out, "wb") as f:
        f.write(meta + data)
    print("%s: %d tokens, %d tensors, %d bytes" % (a.out, V, len(tensors), len(meta) + len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
