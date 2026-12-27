#!/usr/bin/env python3
"""Gera src/tools/targets_tpl.inc a partir de data/targets/ (modelos minimos de projeto do `katana targets new`).
Uso: python3 tools/targets/embed.py [--check]. O .inc fica no git: o build nao depende do Python."""
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SRC = os.path.join(ROOT, "data", "targets")
OUT = os.path.join(ROOT, "src", "tools", "targets_tpl.inc")
KIND = {"c": "TGF_C", "rust": "TGF_RUST", "common": "TGF_C | TGF_RUST", "ci": "TGF_CI"}
DEST = {"gitignore": ".gitignore", "build.yml": ".github/workflows/build.yml"}


def lit(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t").replace("?", "\\?") + '\\n"'


def main():
    o = ["/* gerado por tools/targets/embed.py a partir de data/targets/: nao edite aqui */",
         "static const TgFile g_tg_files[] = {"]
    for kind in ("c", "rust", "common", "ci"):
        top = os.path.join(SRC, kind)
        for d, ds, fs in os.walk(top):
            ds.sort()
            for f in sorted(fs):
                p = os.path.join(d, f)
                rel = os.path.relpath(p, top).replace(os.sep, "/")
                with open(p, encoding="ascii") as h:
                    t = h.read()
                assert t.endswith("\n") and "\r" not in t, p
                o.append('    {"%s", %s,' % (DEST.get(rel, rel), KIND[kind]))
                o += ["     " + lit(x) for x in t[:-1].split("\n")]
                o[-1] += "},"
    o.append("};\n")
    new = "\n".join(o)
    old = open(OUT, encoding="ascii").read() if os.path.exists(OUT) else ""
    if "--check" in sys.argv:
        print("targets_tpl.inc: " + ("ok" if new == old else "OUT OF DATE, run python3 tools/targets/embed.py"))
        return new != old
    if new != old:
        with open(OUT, "w", encoding="ascii", newline="\n") as h:
            h.write(new)
    return 0


if __name__ == "__main__":
    sys.exit(main())
