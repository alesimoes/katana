#!/usr/bin/env python3
# Converte os vetores oficiais (arquivos internalProjection.json do servidor ACVP do NIST) para o formato de linhas que
# tools/tooltest/pqc_kat.c le: um caso por linha, "tipo chave=valor ...", bytes em hexadecimal ("-" = vazio).
# Uso: python3 -I pqc_vectors.py <pasta com os .json> > vetores.txt
import json, os, sys

def hx(v):
    return v if v else "-"

def emit(kind, **kw):
    print(kind + " " + " ".join("%s=%s" % (k, v) for k, v in kw.items()))

def load(d, name):
    p = os.path.join(d, name + ".json")
    return json.load(open(p))["testGroups"] if os.path.exists(p) else []

def main(d):
    for g in load(d, "ML-KEM-keyGen-FIPS203"):
        lv = g["parameterSet"].split("-")[-1]
        for t in g["tests"]:
            emit("kem-keygen", set=lv, tc=t["tcId"], d=t["d"], z=t["z"], ek=t["ek"], dk=t["dk"])
    for g in load(d, "ML-KEM-encapDecap-FIPS203"):
        lv = g["parameterSet"].split("-")[-1]
        fn = g["function"]
        for t in g["tests"]:
            if fn == "encapsulation":
                emit("kem-encap", set=lv, tc=t["tcId"], ek=t["ek"], m=t["m"], c=t["c"], k=t["k"])
            elif fn == "decapsulation":
                emit("kem-decap", set=lv, tc=t["tcId"], dk=t["dk"], c=t["c"], k=t["k"])
            elif fn == "encapsulationKeyCheck":
                emit("kem-ekcheck", set=lv, tc=t["tcId"], ek=t["ek"], ok=int(t["testPassed"]))
            elif fn == "decapsulationKeyCheck":
                emit("kem-dkcheck", set=lv, tc=t["tcId"], dk=t["dk"], ok=int(t["testPassed"]))
    for g in load(d, "ML-DSA-keyGen-FIPS204"):
        lv = g["parameterSet"].split("-")[-1]
        for t in g["tests"]:
            emit("dsa-keygen", set=lv, tc=t["tcId"], seed=t["seed"], pk=t["pk"], sk=t["sk"])
    for name, kind in (("ML-DSA-sigGen-FIPS204", "dsa-siggen"), ("ML-DSA-sigVer-FIPS204", "dsa-sigver"), ("SLH-DSA-sigGen-FIPS205", "slh-siggen"), ("SLH-DSA-sigVer-FIPS205", "slh-sigver")):
        for g in load(d, name):
            lv = g["parameterSet"].split("-", 2)[-1]
            for t in g["tests"]:
                kw = dict(set=lv, tc=t["tcId"], iface=g["signatureInterface"], ph=t.get("hashAlg", "none"), pk=t["pk"], sk=t["sk"],
                          msg=hx(t.get("message", "")), mu=hx(t.get("mu", "")), ctx=hx(t.get("context", "")), sig=hx(t["signature"]))
                if kind.endswith("siggen"):
                    kw["rnd"] = hx(t.get("rnd", t.get("additionalRandomness", "")) if not g["deterministic"] else "")
                else:
                    kw["ok"] = int(t["testPassed"])
                emit(kind, **kw)
    for g in load(d, "SLH-DSA-keyGen-FIPS205"):
        lv = g["parameterSet"].split("-", 2)[-1]
        for t in g["tests"]:
            emit("slh-keygen", set=lv, tc=t["tcId"], skseed=t["skSeed"], skprf=t["skPrf"], pkseed=t["pkSeed"], sk=t["sk"], pk=t["pk"])

main(sys.argv[1])
