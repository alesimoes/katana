#!/usr/bin/env python3
"""Compila e executa cada exemplo ("```<linguagem> run") dos guias de data/coder/lang, um por vez.
Uso: langguide_examples.py PASTA_DOS_GUIAS PASTA_TEMPORARIA [guia ...]. Sem a ferramenta da linguagem: "skip" (nunca "ok").
KATANA_TSC=caminho aponta um tsc fora do PATH. Sai com 1 se algum exemplo falhou."""
import os
import re
import shutil
import subprocess
import sys

have = shutil.which
SAN = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]


def plan(lang, d):
    """arquivo e comandos do exemplo; None quando falta a ferramenta"""
    x = os.path.join(d, "x")
    if lang == "c":
        cc = have("gcc") or have("clang")
        w = ["-std=gnu17", "-Wall", "-Wextra", "-Wshadow", "-Wconversion", "-Werror"]
        return ("x.c", [[cc, *w, *SAN, "x.c", "-o", x, "-lm", "-pthread"], [x]]) if cc else None
    if lang == "cpp":
        cc = have("g++") or have("clang++")
        return ("x.cpp", [[cc, "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-Werror", *SAN, "x.cpp", "-o", x, "-pthread"], [x]]) if cc else None
    if lang == "rust":
        return ("x.rs", [["rustc", "--edition", "2021", "-D", "warnings", "x.rs", "-o", x], [x]]) if have("rustc") else None
    if lang == "python":
        return "x.py", [[sys.executable, "-W", "error", "x.py"]]
    if lang == "javascript":
        return ("x.mjs", [["node", "x.mjs"]]) if have("node") else None
    if lang == "typescript":
        tsc = os.environ.get("KATANA_TSC") or have("tsc")
        return ("x.ts", [[tsc, "--strict", "--noUncheckedIndexedAccess", "--target", "es2022", "--module", "es2022", "x.ts", "--outDir", "out"],
                         ["node", "--input-type=module", "-e", "await import('./out/x.js')"]]) if tsc else None
    if lang == "java":
        return ("Main.java", [["javac", "-Xlint:all", "-Werror", "-d", "out", "Main.java"], ["java", "-ea", "-cp", "out", "Main"]]) if have("javac") else None
    if lang == "go":
        run = ["go", "run", *(["-race"] if have("gcc") else []), "x.go"]
        return ("x.go", [["gofmt", "-l", "-e", "x.go"], ["go", "vet", "x.go"], run]) if have("go") else None
    if lang == "csharp":
        return ("x.cs", [["dotnet", "run", "--file", "x.cs"]]) if have("dotnet") else None
    if lang == "kotlin":
        return ("x.kt", [["kotlinc", "-Werror", "x.kt", "-include-runtime", "-d", "x.jar"], ["java", "-jar", "x.jar"]]) if have("kotlinc") else None
    if lang == "swift":
        return ("x.swift", [["swiftc", "-parse-as-library", "-swift-version", "6", "-warnings-as-errors", "x.swift", "-o", x], [x]]) if have("swiftc") else None
    if lang == "sql":
        return "x.sql", [[sys.executable, "-c", "import sqlite3; c = sqlite3.connect(':memory:'); c.executescript(open('x.sql').read()); "
                          "assert c.execute('select count(*) from expect').fetchone()[0] > 0"]]
    if lang == "bash":
        return "x.sh", [["bash", "-n", "x.sh"], *([["shellcheck", "x.sh"]] if have("shellcheck") else []), ["bash", "x.sh"]]
    if lang == "php":
        return ("x.php", [["php", "-l", "x.php"], ["php", "-d", "error_reporting=-1", "x.php"]]) if have("php") else None
    raise SystemExit("linguagem sem receita: " + lang)


def main():
    src, tmp, only = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    bad = 0
    env = dict(os.environ, GOFLAGS="-mod=mod", GOTOOLCHAIN="local", GOPROXY="off", TMPDIR=tmp)
    for name in sorted(os.listdir(src)):
        if not name.endswith(".md") or (only and name[:-3] not in only):
            continue
        text = open(os.path.join(src, name), encoding="utf-8").read()
        blocks = re.findall(r"^```(\w+) run\n(.*?)^```$", text, re.S | re.M)
        if not blocks:
            bad += 1
            print("FAIL %s: no runnable example" % name)
        for i, (lang, code) in enumerate(blocks, 1):
            d = os.path.join(tmp, "%s%d" % (name[:-3], i))
            os.makedirs(d, exist_ok=True)
            p = plan(lang, d)
            if not p:
                print("skip %s example %d (no toolchain here)" % (name, i))
                continue
            open(os.path.join(d, p[0]), "w", encoding="utf-8").write(code)
            for cmd in p[1]:
                r = subprocess.run(cmd, cwd=d, env=env, capture_output=True, text=True, timeout=600)
                if r.returncode or (cmd[0] == "gofmt" and r.stdout):
                    bad += 1
                    print("FAIL %s example %d: %s\n%s" % (name, i, " ".join(cmd), (r.stdout + r.stderr)[-2500:]))
                    break
            else:
                print("ok   %s example %d" % (name, i))
            sys.stdout.flush()
            shutil.rmtree(d, ignore_errors=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
