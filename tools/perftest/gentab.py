#!/usr/bin/env python3
"""Gera src/perf/x86tab.inc: latencia, vazao, uops e portas por instrucao x86, medidas publicadas em https://uops.info.
Uso: python3 -I tools/perftest/gentab.py instructions.xml mnemonicos.txt > src/perf/x86tab.inc
  instructions.xml   https://uops.info/instructions.xml (143 MB, fora do git)
  mnemonicos.txt     um mnemonico por linha: so estes entram na tabela
So entram as linhas <measurement> (medida em processador real), nunca as do IACA. Formas com mascara de AVX-512 ficam de fora:
o estimador usa a forma sem mascara e diz isso."""
import re, sys
import xml.etree.ElementTree as ET

ARCH = ["HSW", "SKL", "SKX", "ICL", "TGL", "ADL-P", "ADL-E", "ARL-P", "ARL-E", "EMR", "ZEN2", "ZEN3", "ZEN4", "ZEN5"]
EXT = set("BASE LONGMODE SSE SSE2 SSE3 SSSE3 SSE4 SSE4a AVX AVX2 FMA F16C BMI1 BMI2 LZCNT MOVBE AES AVXAES VAES PCLMULQDQ VPCLMULQDQ "
          "AVX2GATHER AVX_VNNI AVX512VEX AVX512EVEX PAUSE ADOX_ADCX GFNI SHA".split())
OP = {"XMM": "x", "YMM": "y", "ZMM": "z", "K": "k", "R8l": "r8", "R16": "r16", "R32": "r32", "R64": "r64", "CL": "cl",
      "I8": "i", "I16": "i", "I32": "i", "I64": "i", "Rel8": "rel", "VSIB_XMM": "vx", "VSIB_YMM": "vy", "VSIB_ZMM": "vz"}


def key(s):
    """'ADD_01 (R64, R64)' -> ('add r64,r64', preferencia); None se a forma nao interessa"""
    m = re.match(r"^(\S+)(?: \((.*)\))?$", s)
    if not m:
        return None
    nm, ops = m.group(1), [o.strip() for o in (m.group(2) or "").split(",") if o.strip()]
    pref, lock = 0, ""
    if nm.endswith("_LOCK"):
        nm, lock = nm[:-5], "lock "
    if nm.endswith("_EVEX"):
        nm, pref = nm[:-5], 5
    nm = re.sub(r"_(NEAR)$", "", nm)
    if nm.startswith("LEA_"):
        nm = re.sub(r"_D(8|32)$", "_D", nm)
        pref += s.count("_D32")
    elif re.search(r"_(0F)?[0-9A-F]{2}$", nm):
        nm = re.sub(r"_(0F)?[0-9A-F]{2}$", "", nm)
    elif "_" in nm:
        return None
    out = []
    for i, o in enumerate(ops):
        b = re.match(r"^M(\d+)(_1to\d+)?$", o)
        if b:
            out.append("m" + b.group(1))
        elif o in OP:
            out.append(OP[o])
        else:
            return None                 # AL, R8h, 0, 1, segmento, MMX, x87: ha forma geral
        if o in ("I16", "I32", "I64"):
            pref += 1
    if len(out) > 1 and out[1] == "k" and len(ops) > 2 and not nm.startswith("K") and "VSIB" not in s:
        return None                     # mascara
    return lock + nm.lower() + (" " + ",".join(out) if out else ""), pref


def num(x):
    return int(round(float(x)))


def values(ops, meas):
    """(acumulador, registrador->destino, endereco->destino, dado->memoria, vazao*100, uops de emissao, funde com desvio, portas)"""
    kind = {o.get("idx"): o for o in ops}
    dst = [o.get("idx") for o in ops if o.get("w") == "1" and o.get("type") == "reg"] or [o.get("idx") for o in ops if o.get("w") == "1" and o.get("type") == "flags"]
    acc = reg = mem = st = -1
    for l in meas.findall("latency"):
        a, b = l.get("start_op"), l.get("target_op")
        c = l.get("cycles") or l.get("min_cycles")
        if kind[b].get("type") == "mem":
            if c and kind[a].get("type") == "reg":
                st = max(st, num(c))
            continue
        if b not in dst:
            continue
        if kind[a].get("type") in ("mem", "agen"):
            ca = l.get("cycles_addr") or l.get("min_cycles_addr")
            if ca:
                mem = max(mem, num(ca))
        elif c:
            if a == b and a == dst[0]:
                acc = max(acc, num(c))
            reg = max(reg, num(c))
    tp = min(float(meas.get("TP_loop") or 1e9), float(meas.get("TP_unrolled") or 1e9))
    slots = max(1, int(meas.get("uops_retire_slots") or meas.get("uops") or 1))
    fus = 1 if "JZ" in (meas.get("macro_fusible") or "") else 0
    return acc, reg, mem, st, int(round(tp * 100)), slots, fus, meas.get("ports") or ""


def main():
    want = set(open(sys.argv[2]).read().split())
    rows, best, width, date = {}, {}, {}, ""
    for ev, e in ET.iterparse(sys.argv[1], events=("start", "end")):
        if ev == "start":
            if e.tag == "root":
                date = e.get("date")
            continue
        if e.tag != "instruction":
            continue
        k = key(e.get("string")) if e.get("extension") in EXT else None
        if k and (k[0].split(" ")[1] if k[0].startswith("lock ") else k[0].split(" ")[0]).split("_")[0] in want:
            ops = e.findall("operand")
            for a in e.findall("architecture"):
                m = a.find("measurement")
                if m is None or a.get("name") not in ARCH:
                    continue
                i = ARCH.index(a.get("name"))
                v = values(ops, m)
                if k[0] == "mov r64,r64" and v[4]:
                    width[i] = max(width.get(i, 0), round(100 / v[4]))
                if k[0] == "nop" and i < 10 and v[4]:            # nos Zen o NOP funde em pares: la vale o MOV
                    width[i] = max(width.get(i, 0), round(100 / v[4]))
                if (k[0], i) in best and best[k[0], i] <= k[1]:
                    continue
                best[k[0], i] = k[1]
                rows.setdefault(k[0], {})[i] = v
        e.clear()
    pool, idx = [], {}
    w = sys.stdout.write
    w("/* GERADO por tools/perftest/gentab.py: nao editar. Medidas publicadas em https://uops.info/instructions.xml, versao de %s\n" % date)
    w(" * (A. Abel e J. Reineke, \"uops.info: Characterizing Latency, Throughput, and Port Usage of Instructions on Intel Microarchitectures\",\n * ASPLOS 2019). Medidas de terceiros em processador real, uma instrucao por vez; so as formas que os compiladores mais emitem. */\n")
    w("static const char *const PF_XARCH[PF_NX] = {%s};\n" % ", ".join('"%s"' % a for a in ARCH))
    w("/* instrucoes por ciclo que a frente sustenta: a maior vazao medida de NOP ou de MOV entre registradores */\n")
    w("static const unsigned char PF_XWIDTH[PF_NX] = {%s};\n" % ", ".join(str(width.get(i, 0)) for i in range(len(ARCH))))
    body = []
    for k in sorted(rows):
        cols = []
        for i in range(len(ARCH)):
            v = rows[k].get(i)
            if v is None:
                cols.append(0)
                continue
            if v not in idx:
                pool.append(v)
                idx[v] = len(pool)
            cols.append(idx[v])
        body.append('{"%s",{%s}}' % (k, ",".join(map(str, cols))))
    w("/* {acumulador, registrador->destino, endereco->destino, dado->memoria, vazao em centesimos de ciclo, vagas de emissao, funde com desvio, portas}; -1 = nao se aplica */\n")
    w("static const PfVal PF_XVAL[] = {{-1,-1,-1,-1,0,0,0,\"\"},\n")
    for v in pool:
        w('{%d,%d,%d,%d,%d,%d,%d,"%s"},\n' % v)
    w("};\n/* em ordem alfabetica (busca binaria); 0 = sem medida nesse processador */\nstatic const PfRow PF_XROW[] = {\n")
    w(",\n".join(body))
    w("\n};\n#define PF_NXROW ((int)(sizeof PF_XROW / sizeof PF_XROW[0]))\n")
    print("linhas %d, valores %d, larguras %s" % (len(rows), len(pool), width), file=sys.stderr)


main()
